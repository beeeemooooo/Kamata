#!/usr/bin/env python3
"""Makes the Windows release: local/release/Kamata-<version>-win64.zip and Kamata-<version>-source.zip (docs/K10_PLAN.md, pieces P1 and P3).

  py -I scripts/package_release.py --public-repo <url>   build msvc-release (scripts\\build.cmd), check it, pack both zips
  py -I scripts/package_release.py --draft               the same with a marked placeholder for the source link (owner builds, not a release)
  --no-build takes the exe the msvc-release tree already holds; --exe/--build-dir name another tree; --out another folder

The binary zip holds one folder, Kamata-<version>, with kamata.exe, LICENSE (GPL-3.0), THIRD_PARTY_NOTICES.txt and README.txt. Nothing else: no game data, no NVIDIA file,
no debug symbols. The source zip is the export that seeds the separate public repository (no history): the Corresponding Source of exactly the commit the exe was built from.
It writes nothing (a non-zero exit, no zip, no PDB copy: every check below runs first, the files are written to temporary names and renamed when all of them are made) unless all of these hold:
  - --public-repo or --draft is given (a release must say where its source is published);
  - the tracked files are clean (a dirty tree is not the commit the exe came from) and the exe is newer than every tracked build input and the build's CMakeCache;
  - the build tree is a Release build whose C and C++ release flags contain /O2 (an unoptimised exe was once timed by mistake);
  - KAMATA_TRACY, KAMATA_PIX and KAMATA_SANITIZE are OFF;
  - the exe's version resource (parsed) equals src/host/kamata_version.h;
  - scripts/check_release_binary.py passes on the exe (plus its disc fingerprints when KAMATA_DISC_FOLDER is set);
  - every licence text of THIRD_PARTY_NOTICES can be read from the vendored trees and every component version (and the pinned commits of the fetched ones) matches what the
    vendored headers and the CMake pins say. Nothing is downloaded;
  - the source export holds no game data (a data file type, a PS2 ELF header), no personal path and no forbidden name outside the files that name them on purpose;
  - the kept PDB resolves a name in the exe, and the exported source tree configures (cmake --preset msvc-release in a temporary folder; the build of the export stays a separate step, docs/status/k10/package.md).
Both zips are reproducible: sorted entries, fixed time stamps. The SHA-256 of each is printed and written to <zip>.sha256.
"""
import argparse
import hashlib
import io
import os
import re
import shutil
import struct
import subprocess
import sys
import tarfile
import tempfile
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))   # -I leaves the script's folder out of the path
from pe_info import Pe   # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VERSION_HEADER = os.path.join(ROOT, "src", "host", "kamata_version.h")
RELEASE_FILES = os.path.join(ROOT, "scripts", "release")
FIXED_TIME = (2026, 1, 1, 0, 0, 0)   # zip entries carry no build time: the same input gives the same zip
RULE = "=" * 78
PLACEHOLDER = "[PLACEHOLDER: the public repository link is not set. This is a draft build for the owner, not a release]"

# The source export: what a top-level entry of the repository is for. Everything not listed is left out.
SOURCE_TOP_INCLUDE = {"CMakeLists.txt", "CMakePresets.json", "LICENSE", ".gitattributes", ".editorconfig", ".gitignore", "cmake", "src", "tests", "tools", "scripts", "third_party"}
SOURCE_EXCLUDE_PREFIX = ("tools/study/", "tools/replay_check/", "tools/census/draw/", "scripts/hooks/block_shell_source_edits.py", "scripts/hooks/check_worker_status_updated.py", "scripts/merge_pr.sh", "scripts/hud_compare.ps1",
                         "scripts/menu_", "scripts/aa_", "scripts/clean_local.cmd", "scripts/release_check.ps1")   # private workflow and research: nothing the build or a shipped test needs (tests that name a hook are gated on its file)
GAME_DATA_SUFFIXES = (".bin", ".krpl", ".kotr", ".chd", ".elf", ".iso", ".img", ".pkl", ".pak", ".all", ".irx", ".ico_src")
NAMES_ON_PURPOSE = {"cmake/forbidden_names.txt", "cmake/CheckSourceNames.cmake", "third_party/PROVENANCE.md"}
PERSONAL_MARKERS = (b"kag" + b"ig", b"C:" + b"/Users/", b"C:" + b"/dev", b"C:" + bytes([92]) + b"Users" + bytes([92]), b"C:" + bytes([92]) + b"dev")   # written in parts so that this file does not match itself


def read_version():
    text = open(VERSION_HEADER, encoding="utf-8").read()
    parts = [re.search(r"#define KAMATA_VERSION_%s (\d+)" % k, text) for k in ("MAJOR", "MINOR", "PATCH")]
    if not all(parts):
        raise SystemExit("package_release: cannot read the version from " + VERSION_HEADER)
    return tuple(int(m.group(1)) for m in parts)


def git(*args, binary=False):
    out = subprocess.run(["git", "-C", ROOT, *args], capture_output=True)
    if out.returncode != 0:
        raise SystemExit("package_release: git %s failed: %s" % (" ".join(args), out.stderr.decode(errors="replace")))
    return out.stdout if binary else out.stdout.decode().strip()


def cache_values(build_dir):
    path = os.path.join(build_dir, "CMakeCache.txt")
    if not os.path.isfile(path):
        raise SystemExit("package_release: %s has no CMakeCache.txt: configure it first (scripts\\build.cmd msvc-release build)" % build_dir)
    values = {}
    for line in open(path, encoding="utf-8", errors="replace"):
        m = re.match(r"([A-Za-z0-9_]+):[A-Z]+=(.*)$", line.rstrip("\n"))
        if m:
            values[m.group(1)] = m.group(2)
    return values


def check_build_tree(values):
    """Refusals about how the tree was configured. Returns a list of problems."""
    problems = []
    if values.get("CMAKE_BUILD_TYPE") != "Release":
        problems.append("CMAKE_BUILD_TYPE is %r, not Release" % values.get("CMAKE_BUILD_TYPE"))
    for flags in ("CMAKE_CXX_FLAGS_RELEASE", "CMAKE_C_FLAGS_RELEASE"):
        if "/O2" not in values.get(flags, "").split():
            problems.append("%s is %r: it must contain /O2 (an unoptimised build)" % (flags, values.get(flags)))
    for option in ("KAMATA_TRACY", "KAMATA_PIX", "KAMATA_SANITIZE"):
        if values.get(option, "OFF").upper() not in ("OFF", "0", "FALSE", "NO", ""):
            problems.append("%s is %s: it must be OFF in a release" % (option, values.get(option)))
    return problems


def check_fresh(exe, build_dir):
    """The exe must be newer than the cache and every tracked build input: a stale exe is not the HEAD's."""
    problems = []
    if git("status", "--porcelain", "--untracked-files=no"):
        problems.append("tracked files are modified or staged: commit first (the source zip is the commit the exe was built from)")
    untracked = [l for l in git("status", "--porcelain", "--untracked-files=all", "--", "src", "cmake", "tests", "tools", "third_party", "scripts", "CMakeLists.txt", "CMakePresets.json").splitlines() if l.startswith("??")]
    if untracked:
        problems.append("untracked files that the build could compile are not in the commit (%d, the first: %s)" % (len(untracked), untracked[0][3:]))
    stamp = os.path.getmtime(exe)
    newest, name = os.path.getmtime(os.path.join(build_dir, "CMakeCache.txt")), "CMakeCache.txt"
    for rel in git("ls-files", "src", "cmake", "third_party", "CMakeLists.txt", "CMakePresets.json").splitlines():
        t = os.path.getmtime(os.path.join(ROOT, rel))
        if t > newest:
            newest, name = t, rel
    if newest > stamp + 1:
        problems.append("the exe is older than %s: rebuild" % name)
    return problems


def run_build(preset):
    print("building %s ..." % preset, flush=True)
    result = subprocess.run(["cmd.exe", "/c", os.path.join("scripts", "build.cmd") + " " + preset + " build"], cwd=ROOT)
    if result.returncode != 0:
        raise SystemExit("package_release: the build failed (exit %d)" % result.returncode)


def text_of(path):
    return open(path, encoding="utf-8", errors="replace").read()


def whole(path):
    return text_of(path).rstrip() + "\n"


def between(path, start, end, include_end=True):
    """The text of a file from the line `start` to the end marker; a refusal when a marker is missing (the vendored file changed)."""
    text = text_of(path)
    a = text.find(start)
    if a < 0:
        raise SystemExit("package_release: %s no longer holds %r (its licence text moved)" % (path, start[:40]))
    b = text.find(end, a)
    if b < 0:
        raise SystemExit("package_release: %s no longer holds %r after the licence start" % (path, end[:40]))
    return text[a:b + (len(end) if include_end else 0)].rstrip() + "\n"


def tail_from(path, marker):
    text = text_of(path)
    at = text.rfind(marker)
    if at < 0:
        raise SystemExit("package_release: %s holds no %r" % (path, marker[:40]))
    return text[at:].rstrip().removesuffix("*/").rstrip() + "\n"


def macro_version(path, names):
    text = text_of(path)
    parts = []
    for n in names:
        m = re.search(r"#define\s+%s\s+\(?(\d+)\)?" % n, text)
        if not m:
            raise SystemExit("package_release: %s defines no %s" % (path, n))
        parts.append(m.group(1))
    return ".".join(parts)


def folder_version(folder, prefix):
    """The version in the name of a vendored folder (miniz-3.1.2, lzma-26.02)."""
    found = [d for d in os.listdir(folder) if d.startswith(prefix + "-")]
    if len(found) != 1:
        raise SystemExit("package_release: %s holds %d folders named %s-*" % (folder, len(found), prefix))
    return found[0][len(prefix) + 1:], os.path.join(folder, found[0])


def expect(what, found, wanted):
    if found != wanted:
        raise SystemExit("package_release: %s is %s in the vendored tree but this script's notice says %s: check the CMake pin and update the notice" % (what, found, wanted))


def expect_pin(what, cmake_file, pin):
    if pin not in text_of(os.path.join(ROOT, cmake_file)):
        raise SystemExit("package_release: %s's pin %s is not in %s any more: update the notice" % (what, pin, cmake_file))


def notice_sections(deps):
    """(title, used by, licence, text) per component linked into kamata.exe. Every text is read from a vendored file; versions are read from the vendored headers and
    pinned commits from the CMake files, and a mismatch refuses. An empty text is a refusal too."""
    chdr, sdl = os.path.join(deps, "libchdr-src"), os.path.join(deps, "sdl3-src")
    tp = os.path.join(ROOT, "third_party")
    expect_pin("SDL3", "src/host/CMakeLists.txt", "d9d5536704d585616d4db3c8ba3c4ff6fc2757e1")
    expect_pin("libchdr", "src/assets/CMakeLists.txt", "47d794151b2b64f6aba60304e6480f4f5a2bc24b")
    expect("SDL", macro_version(os.path.join(sdl, "include", "SDL3", "SDL_version.h"), ["SDL_MAJOR_VERSION", "SDL_MINOR_VERSION", "SDL_MICRO_VERSION"]), "3.4.8")
    lzma_v, _ = folder_version(os.path.join(chdr, "deps"), "lzma")
    miniz_v, miniz_dir = folder_version(os.path.join(chdr, "deps"), "miniz")
    zstd_v, zstd_dir = folder_version(os.path.join(chdr, "deps"), "zstd")
    expect("LZMA SDK", lzma_v, "26.02")
    expect("miniz", miniz_v, "3.1.2")
    expect("zstd (folder)", zstd_v, "1.5.7")
    expect("zstd (header)", macro_version(os.path.join(zstd_dir, "zstd.h"), ["ZSTD_VERSION_MAJOR", "ZSTD_VERSION_MINOR", "ZSTD_VERSION_RELEASE"]), "1.5.7")
    flac_h = os.path.join(chdr, "include", "dr_libs", "dr_flac.h")
    m = re.search(r"dr_flac - v(\d+\.\d+\.\d+)", text_of(flac_h))
    expect("dr_flac", m.group(1) if m else None, "0.13.4")
    expect("FSR 2", macro_version(os.path.join(tp, "fsr2", "src", "ffx-fsr2-api", "ffx_fsr2.h"), ["FFX_FSR2_VERSION_MAJOR", "FFX_FSR2_VERSION_MINOR", "FFX_FSR2_VERSION_PATCH"]), "2.2.1")
    expect("Streamline", macro_version(os.path.join(tp, "streamline", "include", "sl_version.h"), ["SL_VERSION_MAJOR", "SL_VERSION_MINOR", "SL_VERSION_PATCH"]), "2.14.16")
    expect_pin("Streamline's download", "src/host/live/dlss_addon.cpp", "v2.14.16/streamline-sdk-v2.14.16.zip")
    s = os.path.join(sdl, "src")
    return [
        ("SDL 3.4.8", "window, input, audio device, timers (statically linked)", "zlib", whole(os.path.join(sdl, "LICENSE.txt"))),
        ("hidapi (inside SDL)", "SDL's game-controller access; used under SDL's BSD option", "BSD-style", whole(os.path.join(s, "hidapi", "LICENSE-bsd.txt"))),
        ("stb_image 2.30 (inside SDL)", "SDL's image loading", "MIT or public domain",
         tail_from(os.path.join(s, "video", "stb_image.h"), "------------------------------------------------------------------------------\nThis software is available under 2 licenses")),
        ("miniz 1.15 (inside SDL; not libchdr's miniz below)", "SDL's PNG writing", "public domain (unlicense)", tail_from(os.path.join(s, "video", "miniz.h"), "  This is free and unencumbered software")),
        ("fdlibm-derived maths (SDL's libm)", "SDL's maths functions", "Sun Microsystems permission notice",
         between(os.path.join(s, "libm", "e_atan2.c"), " * Copyright (C) 1993 by Sun Microsystems", "preserved.")),
        ("dlmalloc (inside SDL)", "SDL's allocator", "public domain (CC0)", between(os.path.join(s, "stdlib", "SDL_malloc.c"), "  This is a version (aka dlmalloc)", "dl@cs.oswego.edu")),
        ("SDL_gfx rotation (inside SDL)", "SDL's surface rotation", "zlib-style", between(os.path.join(s, "video", "SDL_rotate.c"), "Copyright (C) 2001-2011  Andreas Schiffler", "ferzkopp dot net")),
        ("yuv_rgb (inside SDL)", "SDL's YUV conversion", "BSD 3-Clause", whole(os.path.join(s, "video", "yuv2rgb", "LICENSE"))),
        ("libchdr (commit 47d7941)", "reads the player's CHD disc image", "BSD-3-Clause", whole(os.path.join(chdr, "LICENSE.txt"))),
        ("LZMA SDK 26.02 (inside libchdr)", "CHD LZMA decoding", "public domain", whole(os.path.join(chdr, "deps", "lzma-26.02", "LICENSE"))),
        ("miniz 3.1.2 (inside libchdr)", "CHD deflate decoding, and the unpacking of the DLAA download", "MIT", between(os.path.join(miniz_dir, "miniz.c"), "/**", "*/")),
        ("zstd 1.5.7 (inside libchdr)", "CHD zstd decoding", "BSD-3-Clause (the BSD option of BSD and GPLv2)", whole(os.path.join(tp, "notices", "zstd-LICENSE.txt"))),
        ("dr_flac 0.13.4 (inside libchdr)", "CHD FLAC decoding", "public domain or MIT-0", tail_from(flac_h, "=" * 79 + "\nALTERNATIVE 1")),
        ("AMD FidelityFX Super Resolution 2.2.1", "the FSR 2 upscaler option", "MIT", whole(os.path.join(tp, "fsr2", "LICENSE.txt"))),
        ("d3dx12.h (inside FSR 2)", "Direct3D 12 helper code of the FSR 2 backend", "MIT", whole(os.path.join(tp, "fsr2", "src", "ffx-fsr2-api", "dx12", "license.txt"))),
        ("NVIDIA Streamline 2.14.16 headers", "the DLAA option; headers only, no NVIDIA file is in this download", "MIT", whole(os.path.join(tp, "streamline", "LICENSE.txt"))),
    ]


def make_notices(deps, version):
    out = ["Kamata %s: licences of the software inside kamata.exe" % version, "",
           "Kamata's own code is under the GNU General Public License version 3, with an additional permission under its section 7 to load NVIDIA's Streamline and DLSS libraries (LICENSE in this folder).",
           "Kamata contains no game data and no code taken from a console emulator. The components below are linked into kamata.exe; each text is the one the component ships with.",
           "SDL's source also holds the Khronos and Direct3D headers and X11-only code (imKStoUCS); headers carry no code into the program and the X11 code is not built for Windows.",
           "Microsoft Windows, Direct3D 12 and DXGI are used from the system and are not part of this download. NVIDIA's DLSS files are not part of it either (README.txt).", ""]
    for title, used, licence, text in notice_sections(deps):
        if not text.strip():
            raise SystemExit("package_release: no licence text could be read for " + title)
        out += [RULE, title, "Used for: " + used, "Licence: " + licence, RULE, "", text.rstrip(), ""]
    return "\n".join(out)


def crlf(text):
    return text.replace("\r\n", "\n").replace("\n", "\r\n").encode("utf-8")


def write_zip(entries, zip_path):
    """Writes the zip under a temporary name; the caller renames it (publish_files) once everything is made."""
    os.makedirs(os.path.dirname(zip_path), exist_ok=True)
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for name in sorted(entries):
            info = zipfile.ZipInfo(name, FIXED_TIME)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            z.writestr(info, entries[name], compresslevel=9)


def verify_zip(zip_path, folder, names):
    with zipfile.ZipFile(zip_path) as z:
        got, bad = sorted(z.namelist()), z.testzip()
    expected = sorted("%s/%s" % (folder, n) for n in names)
    if bad or got != expected:
        raise SystemExit("package_release: the zip holds %s, expected %s (bad entry: %s)" % (got, expected, bad))


def source_entries(folder, version, source_note):
    """The export: `git archive HEAD` filtered per top-level folder, plus the public README, BUILDING.md and SOURCE_COMMIT.txt. Returns (entries, report lines)."""
    commit = git("rev-parse", "HEAD")
    tar = tarfile.open(fileobj=io.BytesIO(git("archive", "--format=tar", "HEAD", binary=True)), mode="r:")
    entries, left_out, problems = {}, {}, []
    for member in tar:
        if not member.isfile():
            continue
        rel = member.name
        top = rel.split("/")[0]
        if top not in SOURCE_TOP_INCLUDE or rel.startswith(SOURCE_EXCLUDE_PREFIX):
            left_out[top if top not in SOURCE_TOP_INCLUDE else rel.rsplit("/", 1)[0] + "/"] = left_out.get(top if top not in SOURCE_TOP_INCLUDE else rel.rsplit("/", 1)[0] + "/", 0) + 1
            continue
        data = tar.extractfile(member).read()
        if rel.lower().endswith(GAME_DATA_SUFFIXES):
            problems.append("a game-data file type: " + rel)
        if b"\x7fELF\x01\x01\x01" in data:
            problems.append("an ELF header in " + rel)
        if any(m in data for m in PERSONAL_MARKERS):
            problems.append("a personal path in " + rel)
        entries["%s/%s" % (folder, rel)] = data
    forbidden = [t.strip().lower() for t in text_of(os.path.join(ROOT, "cmake", "forbidden_names.txt")).splitlines() if t.strip() and not t.startswith("#")]
    for name, data in entries.items():
        rel = name.split("/", 1)[1]
        if rel in NAMES_ON_PURPOSE:
            continue
        lower = data.lower()
        for t in forbidden:
            if t.encode() in lower:
                problems.append("forbidden name %r in %s" % (t, rel))
    if problems:
        raise SystemExit("package_release: the source export is refused:\n  " + "\n  ".join(problems))
    entries[folder + "/.gitattributes"] = open(os.path.join(RELEASE_FILES, "gitattributes.public"), "rb").read()   # the repository's own holds private rules and notes
    entries[folder + "/README.md"] = open(os.path.join(RELEASE_FILES, "SOURCE_README.md"), "rb").read()
    entries[folder + "/BUILDING.md"] = open(os.path.join(RELEASE_FILES, "BUILDING.md"), "rb").read()
    note = "Kamata %s\ncommit %s\n%s\n" % (version, commit, source_note)
    entries[folder + "/SOURCE_COMMIT.txt"] = note.encode()
    lines = ["source export of commit %s: %d files" % (commit[:12], len(entries))]
    lines += ["  left out: %-28s %d files" % (k, v) for k, v in sorted(left_out.items())]
    return entries, lines


def symbolize_entry_point(exe, symbol_dir):
    """Loads the exe through dbghelp with only `symbol_dir` as the symbol path and exact matching (a PDB of another build is refused), and names the function at the entry point.
    Returns that name, or None. This is what a crash dump's reader does with the kept PDB."""
    import ctypes
    from ctypes import wintypes
    data = open(exe, "rb").read()
    pe = Pe(data)
    entry_rva, = struct.unpack_from("<I", data, pe.opt + 16)
    image_size, = struct.unpack_from("<I", data, pe.opt + 56)
    dbg = ctypes.WinDLL("dbghelp")
    for name, res, args in (("SymInitializeW", wintypes.BOOL, [wintypes.HANDLE, wintypes.LPCWSTR, wintypes.BOOL]), ("SymSetOptions", wintypes.DWORD, [wintypes.DWORD]),
                            ("SymLoadModuleExW", ctypes.c_uint64, [wintypes.HANDLE, wintypes.HANDLE, wintypes.LPCWSTR, wintypes.LPCWSTR, ctypes.c_uint64, wintypes.DWORD, ctypes.c_void_p, wintypes.DWORD]),
                            ("SymFromAddrW", wintypes.BOOL, [wintypes.HANDLE, ctypes.c_uint64, ctypes.POINTER(ctypes.c_uint64), ctypes.c_void_p]), ("SymCleanup", wintypes.BOOL, [wintypes.HANDLE])):
        fn = getattr(dbg, name)
        fn.restype, fn.argtypes = res, args
    process = wintypes.HANDLE(0x1234)   # any handle value: dbghelp only keys its tables by it
    dbg.SymSetOptions(0x00000400 | 0x00000002)   # SYMOPT_EXACT_SYMBOLS | SYMOPT_UNDNAME
    if not dbg.SymInitializeW(process, symbol_dir, False):
        return None
    try:
        base = 0x140000000
        if not dbg.SymLoadModuleExW(process, None, exe, None, base, image_size, None, 0):
            return None
        buf = ctypes.create_string_buffer(88 + 2 * 512)   # SYMBOL_INFOW: SizeOfStruct 88, NameLen at 76, MaxNameLen at 80, Name at 84
        struct.pack_into("<II", buf, 0, 88, 0)
        struct.pack_into("<I", buf, 80, 512)
        displacement = ctypes.c_uint64(0)
        if not dbg.SymFromAddrW(process, base + entry_rva, ctypes.byref(displacement), buf):
            return None
        length, = struct.unpack_from("<I", buf, 76)
        return buf.raw[84:84 + 2 * length].decode("utf-16-le")
    finally:
        dbg.SymCleanup(process)


def check_symbols(exe):
    """Refuses unless kamata.pdb (beside the exe) is there and a lookup through it resolves a name in the exe. Writes nothing outside a temporary folder. Returns the PDB's path."""
    src = os.path.join(os.path.dirname(exe), "kamata.pdb")
    if not os.path.isfile(src):
        raise SystemExit("package_release: refused: %s is missing (the release links with /DEBUG; the PDB is kept for crash dumps)" % src)
    with tempfile.TemporaryDirectory() as lonely:   # the exe and the PDB alone, each in its own folder, so that only the kept PDB can be found (dbghelp also looks beside the exe)
        alone = os.path.join(lonely, "exe", "kamata.exe")
        kept = os.path.join(lonely, "pdb")
        os.makedirs(os.path.dirname(alone))
        os.makedirs(kept)
        shutil.copyfile(exe, alone)
        shutil.copyfile(src, os.path.join(kept, "kamata.pdb"))
        name = symbolize_entry_point(alone, kept)
    if not name:
        raise SystemExit("package_release: refused: the kept PDB %s does not match the exe (no symbol at its entry point)" % src)
    print("symbols: the entry point of kamata.exe is %s through the kept PDB" % name)
    return src


def check_export_configures(src_entries, src_folder):
    """Configures the exported source tree in a temporary folder (cmake --preset msvc-release, no build): a source zip that cannot configure is refused. The two fetched
    sources are linked in from this tree's local/deps (a junction), so nothing is downloaded."""
    deps = os.path.join(ROOT, "local", "deps")
    vcvars = os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"), "Microsoft Visual Studio", "2022", "BuildTools", "VC", "Auxiliary", "Build", "vcvars64.bat")
    with tempfile.TemporaryDirectory() as tmp:
        tree = os.path.join(tmp, "export")
        for name, data in src_entries.items():
            path = os.path.join(tree, name.split("/", 1)[1])
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "wb") as f:
                f.write(data)
        os.makedirs(os.path.join(tree, "local"))
        link = subprocess.run(["cmd.exe", "/c", "mklink", "/J", os.path.join(tree, "local", "deps"), deps], capture_output=True)
        if link.returncode != 0:
            raise SystemExit("package_release: cannot link %s into the export check: %s" % (deps, link.stdout.decode(errors="replace")))
        try:
            print("checking that the source export configures ...", flush=True)
            batch = os.path.join(tmp, "configure.cmd")   # a batch file: cmd's own quoting rules make a one-line "call ... && ..." fragile
            with open(batch, "w", newline="\r\n") as f:
                f.write('@echo off\ncall "%s" >nul || exit /b 1\ncmake --preset msvc-release -B "%s" || exit /b 1\n' % (vcvars, os.path.join(tmp, "build")))
            result = subprocess.run(["cmd.exe", "/c", batch], cwd=tree, capture_output=True)
        finally:
            os.rmdir(os.path.join(tree, "local", "deps"))   # removes the junction only, never the target, before the temporary folder is deleted
        if result.returncode != 0:
            tail = (result.stdout + result.stderr).decode(errors="replace").splitlines()[-25:]
            raise SystemExit("package_release: the source export does not configure (exit %d):\n  %s" % (result.returncode, "\n  ".join(tail)))


def publish_files(pairs):
    """Renames each (temporary, final) pair; called once everything is made and checked."""
    for tmp, final in pairs:
        os.replace(tmp, final)


def sha256_of(path):
    return hashlib.sha256(open(path, "rb").read()).hexdigest()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--public-repo", help="the link of the public repository the source is published in (README.txt names it)")
    ap.add_argument("--draft", action="store_true", help="no link yet: README.txt carries a marked placeholder (an owner build, not a release)")
    ap.add_argument("--no-build", action="store_true", help="take the exe the build tree already holds")
    ap.add_argument("--preset", default="msvc-release")
    ap.add_argument("--build-dir")
    ap.add_argument("--exe")
    ap.add_argument("--out", help="the folder of the zips (default local/release)")
    args = ap.parse_args()
    if not args.public_repo and not args.draft:
        raise SystemExit("package_release: refused: a release names where its source is published: give --public-repo <url> (or --draft for an owner build)")
    source_line = args.public_repo or PLACEHOLDER
    major, minor, patch = read_version()
    version = "%d.%d.%d" % (major, minor, patch)
    build_dir = args.build_dir or os.path.join(ROOT, "local", "build", args.preset)
    exe = args.exe or os.path.join(build_dir, "src", "host", "kamata.exe")
    if not args.no_build and not args.exe:
        run_build(args.preset)
    problems = check_build_tree(cache_values(build_dir))
    if not os.path.isfile(exe):
        raise SystemExit("package_release: no exe at " + exe)
    problems += check_fresh(exe, build_dir)
    data = open(exe, "rb").read()
    found = Pe(data).fixed_version()
    if found != (major, minor, patch, 0):
        problems.append("the exe's version resource says %s, src/host/kamata_version.h says %s (rebuild)" % (found, version))
    if problems:
        raise SystemExit("package_release: refused:\n  " + "\n  ".join(problems))
    check = [sys.executable, "-I", os.path.join(ROOT, "scripts", "check_release_binary.py"), exe]
    if os.environ.get("KAMATA_DISC_FOLDER"):
        check += ["--disc", os.environ["KAMATA_DISC_FOLDER"]]
    if subprocess.run(check).returncode != 0:
        raise SystemExit("package_release: refused: the release binary check failed")
    folder = "Kamata-" + version
    readme = text_of(os.path.join(RELEASE_FILES, "README.txt")).replace("{version}", version).replace("{source_line}", source_line)
    entries = {
        folder + "/kamata.exe": data,
        folder + "/LICENSE": open(os.path.join(ROOT, "LICENSE"), "rb").read(),
        folder + "/THIRD_PARTY_NOTICES.txt": crlf(make_notices(os.path.join(ROOT, "local", "deps"), version)),
        folder + "/README.txt": crlf(readme),   # text files for Notepad
    }
    out = args.out or os.path.join(ROOT, "local", "release")
    zip_path = os.path.join(out, "Kamata-%s-win64.zip" % version)
    src_path = os.path.join(out, "Kamata-%s-source.zip" % version)
    # Every refusal comes before the first file under its final name: the symbols, the export's scan and its configure, then the zips under temporary names.
    pdb_src = check_symbols(exe)
    src_folder = "Kamata-%s-source" % version
    src_entries, lines = source_entries(src_folder, version, "Source link: " + source_line)
    check_export_configures(src_entries, src_folder)
    os.makedirs(out, exist_ok=True)
    tmp_bin, tmp_src = zip_path + ".tmp", src_path + ".tmp"
    pdb = os.path.join(out, "symbols", "Kamata-" + version, "kamata.pdb")
    pairs = [(tmp_bin, zip_path), (tmp_src, src_path), (pdb + ".tmp", pdb), (zip_path + ".sha256.tmp", zip_path + ".sha256"), (src_path + ".sha256.tmp", src_path + ".sha256")]
    try:
        write_zip(entries, tmp_bin)
        verify_zip(tmp_bin, folder, ("kamata.exe", "LICENSE", "THIRD_PARTY_NOTICES.txt", "README.txt"))   # exactly these four: a PDB in the zip is refused here
        write_zip(src_entries, tmp_src)
        os.makedirs(os.path.dirname(pdb), exist_ok=True)
        shutil.copyfile(pdb_src, pdb + ".tmp")
        for z, tmp in ((zip_path, tmp_bin), (src_path, tmp_src)):
            with open(z + ".sha256.tmp", "w", encoding="ascii", newline="\n") as f:
                f.write("%s *%s\n" % (sha256_of(tmp), os.path.basename(z)))
        publish_files(pairs)   # the renames are the only step left after the last check
    except BaseException:
        for tmp, _ in pairs:
            if os.path.exists(tmp):
                os.remove(tmp)
        raise
    print("\n".join(lines))
    print("exe:    %d bytes, version %s" % (len(data), version))
    print("pdb:    %s (%d bytes, kept, not shipped; a symbol lookup in the exe resolved through it)" % (pdb, os.path.getsize(pdb)))
    for z in (zip_path, src_path):
        print("zip:    %s (%d bytes)\nsha256: %s" % (z, os.path.getsize(z), sha256_of(z)))
    if args.draft:
        print("DRAFT: README.txt carries a placeholder for the source link; do not publish this zip as the release.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
