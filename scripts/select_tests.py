"""Chooses which ctest tests to run (owner, 2026-11-13: the whole suite runs once, at the end).

Run with `py -I scripts/select_tests.py`. The tiers and areas are labels that tests/TestTiers.cmake puts on every test; this
script turns a mode into ctest arguments, and reads the area name rules out of that file (one source of truth).

  quick               -L tier-quick                       unit tests and source checks
  pr                  -LE tier-gate (and asan-gate)       a pull request's check (owner, 2026-12-06): everything but the gate tier; under ASan also asan-gate
  full                no filter                           a gate's check: everything (a preset's own label exclusions still apply: no-asan, no-clang, timing)
  area:<a>[,<b>]      quick, plus the data tests of those areas, no gate tests
  changed             the areas that the changed files can reach (git diff against origin/main, plus the working tree)

Usage:
  select_tests.py [--mode M] [--preset P]           print the ctest arguments on stdout, the reason on stderr
  select_tests.py --run --preset P [--mode M] [-- ctest args]   run ctest itself (no shell, so no quoting of "|" to get wrong)
  select_tests.py --selftest
"""
import argparse
import json
import os
import re
import shlex
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TIERS_FILE = os.path.join(REPO, "tests", "TestTiers.cmake")

AREAS = ["assets", "load", "sim", "sound", "ui", "render", "rhi", "host", "tools", "menu"]

# Path prefix -> (the areas the change is in, the areas that depend on them). The first get every data test, the second only
# their smoke tests (KAMATA_SMOKE_RULES of TestTiers.cmake); the layer table of docs/ARCHITECTURE.md gives the dependents
# (sim<-load<-host; assets<-load, render, audio, host; view<-ui, render; rhi<-render). The first match wins. "*" means every
# area in full (still not tier-gate). The game's sound logic lives in src/sim, so sound is an area of src/sim itself.
PATH_RULES = [
    # Everything is built from these or runs through them.
    ("src/core/", "*"),
    ("cmake/", "*"),
    ("CMakeLists.txt", "*"),
    ("CMakePresets.json", "*"),
    ("scripts/build.cmd", "*"),
    ("tests/CMakeLists.txt", "*"),
    ("tests/TestTiers.cmake", "*"),
    ("tests/check.h", "*"),
    ("tests/test_main.cpp", "*"),
    # load uses sim's kernels; the sound tests run the simulation; the host drives all of it.
    ("src/sim/", (["sim", "sound"], ["load", "host"])),
    # load, audio and render read assets; the v1 load tests are area sim.
    ("src/assets/", (["assets"], ["load", "sim", "sound", "render", "host"])),
    ("src/load/", (["load"], ["sim", "host"])),
    ("src/audio/", (["sound"], ["host"])),
    ("src/view/", (["ui", "render"], ["host", "menu"])),
    # The game's menus (K8, docs/K8_PLAN.md 3.6): their own area, with the host's smoke tests.
    ("src/ui/menu/", (["menu"], ["host"])),
    ("src/career/", (["menu"], ["host"])),
    ("src/render/menu/", (["menu"], ["host"])),
    ("tests/menu/", (["menu"], ["host"])),
    ("tests/career/", (["menu"], ["host"])),
    ("tests/render_menu/", (["menu"], ["host"])),
    ("src/ui/", (["ui"], ["host"])),
    ("src/flow/", (["ui"], ["host"])),
    ("src/render/", (["render"], ["host"])),
    ("src/rhi/", (["rhi"], ["render", "host"])),
    ("src/host/", (["host"], [])),
    ("tools/", (["tools"], ["assets"])),
    ("tests/v0/", (["sim"], [])),
    ("tests/v1/", (["sim"], [])),
    ("tests/v4/", (["sim", "sound"], [])),
    ("tests/render/", (["render"], [])),
    # The ledgers are configure-time inputs of the V0 and V1 tests (tests/v0, tests/v4 read them).
    ("docs/ledger/", (["sim"], [])),
    # Nothing a data test reads (a table a unit test compiles in, docs/research/k5-pause-trace.tsv, is covered by the quick tier,
    # which every selection runs).
    ("docs/", ([], [])),
    (".claude/", ([], [])),
    ("local/", ([], [])),
    # Helper scripts do not build anything (build.cmd is above); select_tests.py is its own quick test.
    ("scripts/", ([], [])),
]
# Extensions that reach no test.
NO_TEST_SUFFIXES = (".md",)


def parse_tiers_file(path=TIERS_FILE):
    """The name tables of TestTiers.cmake: {NAME: [string, ...]}. A rule is one quoted string; a plain list is words."""
    text = open(path, encoding="utf-8").read()
    tables = {}
    for m in re.finditer(r"^set\((KAMATA_[A-Z_]+)\n(.*?)^\)", text, re.M | re.S):
        rules = []
        for line in m.group(2).splitlines():
            q = re.match(r'\s*"([^"]*)"', line)
            if q:
                rules.append(q.group(1))
        tables[m.group(1)] = rules
    for m in re.finditer(r"^set\((KAMATA_[A-Z_]+) ([^\n)]*)\)", text, re.M):
        tables[m.group(1)] = m.group(2).split()
    return tables


def match_rule(rules, name):
    """The value of the first rule "<value> <regex>" whose regex finds name, else None."""
    for rule in rules:
        value, regex = rule.split(" ", 1)
        if re.search(regex, name):
            return value
    return None


def areas_of_test_name(tables, name):
    value = match_rule(tables["KAMATA_AREA_RULES"], name)
    return value.split(",") if value else []


def areas_of_path(tables, path):
    """(areas the change is in, areas that depend on them, reason) for one changed path, '/' separated, relative to the repository."""
    if path.endswith(NO_TEST_SUFFIXES):
        return set(), set(), "documentation"
    for prefix, areas in PATH_RULES:
        if path == prefix or (prefix.endswith("/") and path.startswith(prefix)):
            if areas == "*":
                return set(AREAS), set(), "reaches everything"
            return set(areas[0]), set(areas[1]), prefix
    if path.startswith("tests/") and "/" not in path[len("tests/"):]:
        stem = path[len("tests/"):].rsplit(".", 1)[0]
        if path.endswith(".cpp"):
            # A unit test's data tests are the ones named like it; an unmatched name is a quick test, always run.
            test = re.sub(r"_tests?$", "", stem)
            return set(areas_of_test_name(tables, test)), set(), "test " + test
        # A test script or header (test review 2026-11-24: these used to select every area): the areas of the tests that use it.
        users = tests_using_file(path[len("tests/"):])
        if users is None:
            return set(AREAS), set(), "test script or header used by no test found (safe default)"
        found = set()
        for name in users:
            found |= set(areas_of_test_name(tables, name))
        return found, set(), "test script or header of " + ", ".join(sorted(users)[:4]) + (" ..." if len(users) > 4 else "")
    return set(AREAS), set(), "unknown path (safe default)"


# What uses a file of tests/ (a script, a header, a data file): the CMake calls of tests/ and the top directory, each read whole (a call
# spans lines: host_live_smoke's NAME and its -P script are on two). A test is add_test(NAME <name> ...) or kamata_add_test(<name> <target>
# SOURCES ...); a program or library is add_executable / add_library(<target> <sources>); target_link_libraries(<target> ... <library>)
# makes a library's users the users of what links it.
_CALL = re.compile(r"\b(kamata_add_test|add_test|add_executable|add_library|target_link_libraries)\s*\(")


def _cmake_calls(repo=REPO):
    """[(kind, first name, the text of the call)] over every CMakeLists.txt under tests/ and the top one."""
    files = [os.path.join(repo, "CMakeLists.txt")]
    for d, _, names in os.walk(os.path.join(repo, "tests")):
        files += [os.path.join(d, n) for n in names if n == "CMakeLists.txt"]
    out = []
    for f in files:
        try:
            text = open(f, encoding="utf-8").read()
        except OSError:
            continue
        text = re.sub(r"#[^\n]*", "", text)
        for m in _CALL.finditer(text):
            depth, i = 1, m.end()
            while i < len(text) and depth:
                depth += {"(": 1, ")": -1}.get(text[i], 0)
                i += 1
            body = text[m.end():i - 1]
            words = body.split()
            if not words:
                continue
            kind = m.group(1)
            name = words[1] if kind == "add_test" and words[0] == "NAME" and len(words) > 1 else words[0]
            out.append((kind, name, " ".join(words[1:])))
    return out


def _test_files_referring_to(base, repo=REPO):
    """The files under tests/ that name `base`: a source or header that #includes it, a script that names it."""
    out = []
    for d, _, names in os.walk(os.path.join(repo, "tests")):
        for n in names:
            if n == base or not n.endswith((".cmake", ".cpp", ".h")):
                continue
            try:
                text = open(os.path.join(d, n), encoding="utf-8", errors="replace").read()
            except OSError:
                continue
            if re.search(r'#\s*include\s*"([\w./]*/)?%s"' % re.escape(base), text) or (n.endswith(".cmake") and _word(base).search(text)):
                out.append(n)
    return out


def _word(token):
    """`token` as a whole word of a CMake call or script: a file name or a target, not a part of a longer one."""
    return re.compile(r"(?<![\w.-])%s(?![\w.-])" % re.escape(token))


def tests_using_file(base, repo=REPO):
    """The names of the tests that use tests/<base>: a test whose call names it, or names a program or library built from it (or from a
    source that includes it, or run by a script that names it). None when no test is found, or when a test's name cannot be read (made of
    a variable): the caller runs every area then."""
    calls = _cmake_calls(repo)
    names, seen, todo = set(), set(), [base]
    while todo:
        token = todo.pop()
        if token in seen:
            continue
        seen.add(token)
        pattern = _word(token)
        for kind, name, rest in calls:
            if not pattern.search(rest):
                continue
            if kind in ("add_test", "kamata_add_test"):
                if name.startswith("$"):
                    return None
                names.add(name)
            else:  # a program or library built from it, or a target that links it
                todo.append(name)
        if "." in token:
            todo += _test_files_referring_to(token, repo)
    return names or None


def git(*args):
    return subprocess.run(["git", "-C", REPO, *args], capture_output=True, text=True)


def changed_paths():
    """Committed on the branch since origin/main, plus staged, unstaged and untracked. None when git cannot say."""
    base = None
    for ref in ("origin/main", "main"):
        r = git("merge-base", ref, "HEAD")
        if r.returncode == 0 and r.stdout.strip():
            base = r.stdout.strip()
            break
    if base is None:
        return None
    paths = set()
    r = git("diff", "--name-only", base)
    if r.returncode != 0:
        return None
    paths.update(p for p in r.stdout.splitlines() if p)
    r = git("status", "--porcelain", "-z", "-uall")
    if r.returncode != 0:
        return None
    entries = r.stdout.split("\0")
    i = 0
    while i < len(entries):
        e = entries[i]
        i += 1
        if len(e) > 3:
            paths.add(e[3:])
            if e[0] in "RC":  # the old name follows as its own entry
                if i < len(entries) and entries[i]:
                    paths.add(entries[i])
                i += 1
    return sorted(p.replace("\\", "/") for p in paths)


def areas_of_changes(tables, paths):
    """(areas run in full, areas run as smoke only, notes): an area a change is in is never only smoke."""
    areas = set()
    dependents = set()
    notes = []
    for p in paths:
        a, d, why = areas_of_path(tables, p)
        areas |= a
        dependents |= d
        if a and why.startswith("unknown"):
            notes.append("  %s: %s" % (p, why))
    return areas, dependents - areas, notes


def preset_excluded_labels(preset):
    """The labels the test preset excludes, so a selection can name them again (the preset's own filter and ours compose)."""
    try:
        presets = json.load(open(os.path.join(REPO, "CMakePresets.json"), encoding="utf-8"))
    except (OSError, ValueError):
        return []
    for p in presets.get("testPresets", []):
        if p.get("name") == preset:
            label = p.get("filter", {}).get("exclude", {}).get("label")
            return [label] if label else []
    return []


def area_args(areas, preset, dependents=frozenset()):
    names = "|".join(sorted(areas))
    smoke = "|".join(sorted(dependents))
    include = ("^(tier-quick|area-any" + ("|area-(%s)" % names if names else "")
               + ("|smoke-(%s)" % smoke if smoke else "") + ")$")
    exclude = "|".join(["tier-gate"] + preset_excluded_labels(preset))
    return ["-L", include, "-LE", "^(%s)$" % exclude]


def select(mode, preset, tables, log):
    """The ctest arguments for a mode; log is called with the explanation lines."""
    if mode == "quick":
        log("mode quick: tier-quick only (unit tests and source checks)")
        return ["-L", "^tier-quick$"] + _preset_exclude(preset)
    if mode == "full":
        log("mode full: every test the preset runs (a gate's check)")
        return _preset_exclude(preset)  # named again: an extra -LE on the command line would replace the preset's own
    if mode == "pr":
        log("mode pr: every test the preset runs except the gate tier%s (a pull request's check)" % (" and asan-gate" if "asan" in preset else ""))
        return ["-LE", "^(%s)$" % "|".join(pr_excluded_labels(preset))]
    if mode.startswith("area:"):
        names = [n for n in re.split(r"[,+]", mode[5:]) if n]  # "+" too: cmd.exe splits an unquoted argument at a comma
        bad = [n for n in names if n not in AREAS]
        if bad or not names:
            raise SystemExit("select_tests: unknown area %s (known: %s)" % (",".join(bad) or "(none)", ",".join(AREAS)))
        log("mode %s: tier-quick, the data tests of %s, no gate tests" % (mode, ",".join(names)))
        return area_args(set(names), preset)
    if mode == "changed":
        paths = changed_paths()
        if paths is None:
            log("mode changed: git cannot say what changed; every area (not the gate tier)")
            return area_args(set(AREAS), preset)
        areas, dependents, notes = areas_of_changes(tables, paths)
        log("mode changed: %d changed path(s)" % len(paths))
        for p in paths[:12]:
            log("  " + p)
        if len(paths) > 12:
            log("  ... and %d more" % (len(paths) - 12))
        for n in notes:
            log(n)
        if not areas and not dependents:
            log("no changed path reaches a data test: the quick tier alone runs")
            return ["--none"]
        log("areas in full: %s; smoke only: %s (plus tier-quick and area-any; no gate tests)"
            % (",".join(sorted(areas)) or "none", ",".join(sorted(dependents)) or "none"))
        return area_args(areas, preset, dependents)
    raise SystemExit("select_tests: unknown mode %r (quick, pr, full, changed, area:<names>)" % mode)


def pr_excluded_labels(preset):
    """A pull request's check (owner, 2026-12-06): the gate tier, and under ASan the whole-race tests host_race_loop stands for, wait for the gate."""
    return ["tier-gate"] + (["asan-gate"] if "asan" in preset else []) + preset_excluded_labels(preset)


def _preset_exclude(preset):
    labels = preset_excluded_labels(preset)
    return ["-LE", "^(%s)$" % "|".join(labels)] if labels else []


def selftest():
    tables = parse_tiers_file()
    failures = []

    def check(what, got, want):
        if got != want:
            failures.append("%s: got %r, wanted %r" % (what, got, want))

    for key in ("KAMATA_TIER_DATA_LABELS", "KAMATA_TIER_GATE_LABELS", "KAMATA_TIER_GATE_RULES", "KAMATA_TIER_DATA_RULES",
                "KAMATA_AREA_RULES", "KAMATA_SMOKE_RULES", "KAMATA_NO_ASAN_RULES", "KAMATA_ASAN_GATE_RULES", "KAMATA_NO_CLANG_RULES"):
        if not tables.get(key):
            failures.append("TestTiers.cmake: table %s not found or empty" % key)
    if failures:
        print("\n".join(failures))
        return 1
    for rule in tables["KAMATA_AREA_RULES"]:
        value = rule.split(" ", 1)[0]
        for a in value.split(","):
            if a not in AREAS:
                failures.append("area rule %r names unknown area %s" % (rule, a))
        re.compile(rule.split(" ", 1)[1])

    # The name rules as the brief gives them.
    check("name assets_disc", areas_of_test_name(tables, "assets_disc"), ["assets"])
    check("name sound_render_x", areas_of_test_name(tables, "sound_render_x"), ["assets", "sound"])
    check("name host_race_sound", areas_of_test_name(tables, "host_race_sound"), ["sound", "host"])
    check("name host_title_flow", areas_of_test_name(tables, "host_title_flow"), ["ui", "host"])
    check("name host_race_layout", areas_of_test_name(tables, "host_race_layout"), ["host"])
    check("name v1_course", areas_of_test_name(tables, "v1_course"), ["sim"])
    check("name v4_sound_flush_r4", areas_of_test_name(tables, "v4_sound_flush_r4"), ["sound"])
    check("name v7_stream_stable", areas_of_test_name(tables, "v7_stream_stable"), ["render"])
    check("name a_totally_new_test", areas_of_test_name(tables, "a_totally_new_test"), [])

    def areas(paths):
        return areas_of_changes(tables, paths)[0]

    def smoke(paths):
        return areas_of_changes(tables, paths)[1]

    allareas = set(AREAS)
    check("docs only", areas(["docs/PLAN.md", "AGENTS.md", ".claude/skills/x/SKILL.md"]), set())
    check("one sim file", areas(["src/sim/spring_damper.h"]), {"sim", "sound"})
    check("one sim file, smoke", smoke(["src/sim/spring_damper.h"]), {"load", "host"})
    check("one assets file", areas(["src/assets/files/chd.cpp"]), {"assets"})
    check("one assets file, smoke", smoke(["src/assets/files/chd.cpp"]), {"load", "sim", "sound", "render", "host"})
    check("sim and host: host in full", smoke(["src/sim/a.h", "src/host/b.cpp"]), {"load"})
    check("smoke args", area_args({"sim"}, "msvc-release", {"host"})[1], "^(tier-quick|area-any|area-(sim)|smoke-(host))$")
    for rule in tables["KAMATA_SMOKE_RULES"]:
        re.compile(rule.split(" ", 1)[1])
    check("a core header", areas(["src/core/byte_io.h"]), allareas)
    check("cmake", areas(["cmake/KamataCompilerRules.cmake"]), allareas)
    check("test file with area", areas(["tests/host_race_layout_test.cpp"]), {"host"})
    check("test file quick", areas(["tests/car_test.cpp"]), set())
    # A test script or header selects the areas of the tests that use it (test review 2026-11-24), not every area.
    check("test script", areas(["tests/disc_tests.cmake"]), {"assets"})
    check("test script, no smoke", smoke(["tests/disc_tests.cmake"]), set())
    check("host script", areas(["tests/host_live_smoke.cmake"]), {"host"})   # its add_test spans two lines
    check("script a script includes", areas(["tests/menus_flow_presses.cmake"]), {"host", "ui"})   # host_live_smoke and host_fast_boot_determinism (host), host_flow_dlaa (ui, host: `^host_.*flow`, a flow test like the others)
    check("menu script", areas(["tests/menu_art_disc_tests.cmake"]), {"menu"})
    check("tools script", areas(["tests/kamatatool_cli.cmake"]), {"tools"})
    check("header of quick tests only", areas(["tests/suite_runner.h"]), set())
    check("header of host tests", areas(["tests/flow_test_constants.h"]), {"ui", "host"})
    check("a script no test uses", areas(["tests/no_such_script.cmake"]), allareas)
    check("the tier tables", areas(["tests/TestTiers.cmake"]), allareas)
    check("the check macro", areas(["tests/check.h"]), allareas)
    check("users through a target", tests_using_file("trace_reader.cpp") is not None and "v1_pad_menu_trace" in tests_using_file("trace_reader.cpp"), True)
    check("v4 test", areas(["tests/v4/camera_lockstep.cpp"]), {"sim", "sound"})
    check("unknown path", areas(["third_party/x/y.c"]), allareas)
    check("host sound", areas(["src/host/sound_adapter.cpp"]), {"host"})
    check("docs plus sim", areas(["docs/x.md", "src/sim/a.h"]), {"sim", "sound"})
    check("quick args", select("quick", "msvc-release", tables, lambda _: None), ["-L", "^tier-quick$"])
    check("asan keeps its exclusion", select("area:sim", "msvc-asan", tables, lambda _: None)[3], "^(tier-gate|timing|no-asan)$")
    check("clang keeps its exclusion", select("area:sim", "clangcl-release", tables, lambda _: None)[3], "^(tier-gate|no-clang)$")
    check("msvc-release excludes only the gate tier from a selection", select("area:sim", "msvc-release", tables, lambda _: None)[3], "^(tier-gate)$")
    check("extra -LE merges", merge_label_exclude(["-L", "a", "-LE", "^(tier-gate)$"], ["-N", "-LE", "gpu"]),
          (["-L", "a", "-LE", "^(tier-gate)$|gpu"], ["-N"]))
    check("full args", select("full", "msvc-release", tables, lambda _: None), [])
    check("full keeps asan's exclusion", select("full", "msvc-asan", tables, lambda _: None), ["-LE", "^(timing|no-asan)$"])
    check("full keeps clang's exclusion", select("full", "clangcl-release", tables, lambda _: None), ["-LE", "^(no-clang)$"])
    check("pr leaves the gate tier out", select("pr", "msvc-release", tables, lambda _: None), ["-LE", "^(tier-gate)$"])
    check("pr leaves asan-gate out under asan", select("pr", "msvc-asan", tables, lambda _: None), ["-LE", "^(tier-gate|asan-gate|timing|no-asan)$"])
    check("pr keeps clang's exclusion", select("pr", "clangcl-release", tables, lambda _: None), ["-LE", "^(tier-gate|no-clang)$"])
    check("build dir of a preset", build_dir("msvc-asan"), os.path.normpath(os.path.join(REPO, "local", "build", "msvc-asan")))
    check("build dir of an inheriting preset", build_dir("msvc-release-v0"), os.path.normpath(os.path.join(REPO, "local", "build", "msvc-release-v0")))    # The per-preset tables: the pixel and survey tests leave ASan, the float hashes stay in clang, the unit tests stay everywhere.
    def labelled(table, name):
        return match_rule(tables[table], name) is not None
    check("asan drops a menu walk", labelled("KAMATA_NO_ASAN_RULES", "menu_walk_W1"), True)
    check("asan keeps the negative control", labelled("KAMATA_NO_ASAN_RULES", "menu_negative_control"), False)
    check("asan keeps assets_disc", labelled("KAMATA_NO_ASAN_RULES", "assets_disc"), False)
    check("asan keeps a host race test", labelled("KAMATA_NO_ASAN_RULES", "host_race_stage_tail"), False)
    check("asan drops the camera lockstep", labelled("KAMATA_NO_ASAN_RULES", "camera_lockstep_k6_a"), True)
    check("clang drops an equality pass", labelled("KAMATA_NO_CLANG_RULES", "assets_disc_equality"), True)
    check("clang keeps the lockstep hashes", labelled("KAMATA_NO_CLANG_RULES", "camera_lockstep"), False)
    check("clang keeps a unit test", labelled("KAMATA_NO_CLANG_RULES", "car_unit"), False)
    check("asan-gate keeps host_race_loop", labelled("KAMATA_ASAN_GATE_RULES", "host_race_loop"), False)
    check("asan-gate takes host_game_results", labelled("KAMATA_ASAN_GATE_RULES", "host_game_results"), True)
    check("a ledger", areas(["docs/ledger/setup-ledger.tsv"]), {"sim"})
    check("name menu_walk_W1", areas_of_test_name(tables, "menu_walk_W1"), ["menu"])
    check("name menu_negative_control", areas_of_test_name(tables, "menu_negative_control"), ["menu"])
    check("name assets_menu_tables", areas_of_test_name(tables, "assets_menu_tables"), ["menu"])
    check("name career_codec", areas_of_test_name(tables, "career_codec"), ["menu"])
    check("menu code", areas(["src/ui/menu/kit/menu_kit.cpp"]), {"menu"})
    check("menu code, smoke", smoke(["src/ui/menu/kit/menu_kit.cpp"]), {"host"})
    check("career code", areas(["src/career/record.h"]), {"menu"})
    check("render menu code", areas(["src/render/menu/builder.cpp"]), {"menu"})
    check("menu tests", areas(["tests/menu/walk_run.cpp"]), {"menu"})
    check("career tests", areas(["tests/career/codec_test.cpp"]), {"menu"})
    check("render menu tests", areas(["tests/render_menu/layer_test.cpp"]), {"menu"})
    check("a view change smokes the menus", smoke(["src/view/menu_calls.h"]), {"host", "menu"})
    # host_live_smoke is a gate test (owner, 2026-11-28): no `changed`/`area:` selection runs it, not even as a smoke test.
    def matches(rules, name):
        return any(re.search(r.split(" ", 1)[1], name) for r in rules)
    check("host_live_smoke is a gate test", matches(tables["KAMATA_TIER_GATE_RULES"], "host_live_smoke"), True)
    check("host_live_smoke is no smoke test", matches(tables["KAMATA_SMOKE_RULES"], "host_live_smoke"), False)
    if failures:
        print("\n".join(failures))
        return 1
    print("select_tests selftest: ok")
    return 0


def merge_label_exclude(args, extra):
    """ctest keeps only the last -LE: fold an extra "-LE x" into ours, so "-LE gpu" adds to the exclusion and cannot drop tier-gate."""
    extra = list(extra)
    args = list(args)
    while "-LE" in extra:
        i = extra.index("-LE")
        if i + 1 >= len(extra):
            break
        value = extra[i + 1]
        del extra[i:i + 2]
        if "-LE" in args:
            j = args.index("-LE") + 1
            args[j] = args[j] + "|" + value
        else:
            args += ["-LE", value]
    return args, extra


def build_dir(preset, repo=REPO):
    """The configure preset's binary directory (its binaryDir, inherited), with ${sourceDir} and ${presetName} put in."""
    try:
        presets = json.load(open(os.path.join(repo, "CMakePresets.json"), encoding="utf-8"))
    except (OSError, ValueError):
        presets = {}
    by_name = {p.get("name"): p for p in presets.get("configurePresets", [])}
    name, binary, seen = preset, None, set()
    while name in by_name and name not in seen and binary is None:
        seen.add(name)
        binary = by_name[name].get("binaryDir")
        parent = by_name[name].get("inherits")
        name = parent[0] if isinstance(parent, list) and parent else parent
    binary = binary or "${sourceDir}/local/build/${presetName}"
    return os.path.normpath(binary.replace("${sourceDir}", repo).replace("${presetName}", preset))


def run_ctest(preset, args, extra):
    args, extra = merge_label_exclude(args, extra)
    # Not `ctest --preset`: a test preset's own filter (clangcl-release excludes no-clang, msvc-asan timing|no-asan) wins over a -LE on the command
    # line, so the pr mode's tier-gate|asan-gate exclusion was dropped in those two presets (observed 2026-12-06: ASan ran 325 tests, not 312).
    # Every selection above already names the preset's own labels again, and the presets add nothing else but output on failure.
    # ctest runs in parallel when the caller set CTEST_PARALLEL_LEVEL (scripts\build.cmd does).
    cmd = ["ctest", "--test-dir", build_dir(preset), "--output-on-failure"] + args + extra
    sys.stderr.write("ctest: " + subprocess.list2cmdline(cmd) + "\n")
    sys.stderr.flush()
    return subprocess.call(cmd, cwd=REPO)


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--mode", default="changed")
    ap.add_argument("--preset", default="msvc-release")
    ap.add_argument("--run", action="store_true", help="run ctest with the selection instead of printing it")
    ap.add_argument("--selftest", action="store_true")
    ap.add_argument("extra", nargs="*", help="after --: more ctest arguments (--run only)")
    a = ap.parse_args(argv)
    if a.selftest:
        return selftest()
    tables = parse_tiers_file()
    log = lambda s: sys.stderr.write(s + "\n")
    args = select(a.mode, a.preset, tables, log)
    if args == ["--none"]:
        if not a.run:
            print("--none")
            return 0
        args = ["-L", "^tier-quick$"] + _preset_exclude(a.preset)
    if a.run:
        extra = []
        for e in a.extra:
            extra += shlex.split(e, posix=False)
        code = run_ctest(a.preset, args, extra)
        # After ctest's own summary, so that the last lines of a log cannot be read as a run of the whole suite.
        if a.mode == "full":
            sys.stderr.write("select_tests: mode full, preset %s: every test this preset runs ran (the tests the preset leaves out by label, no-asan or no-clang, "
                             "run in msvc-release).\n" % a.preset)
        elif a.mode == "pr":
            sys.stderr.write("select_tests: mode pr, preset %s: a pull request's check ran: every test but the gate tier%s "
                             "(scripts\\release_check.ps1 -Gate runs those at a gate).\n" % (a.preset, " and asan-gate" if "asan" in a.preset else ""))
        else:
            sys.stderr.write("select_tests: mode %s, preset %s: a SELECTION ran, NOT the whole suite "
                             "(scripts\\release_check.ps1 runs the three presets once per pull request or batch).\n" % (a.mode, a.preset))
        return code
    print(subprocess.list2cmdline(args))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
