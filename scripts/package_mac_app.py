#!/usr/bin/env python3
"""Makes the Mac release (K13 slice 13, docs/status/k13/phase1.md): local/release/Kamata-<version>-mac/ (Kamata.app, README.txt, LICENSE, THIRD_PARTY_NOTICES.txt) and its zip
local/release/Kamata-<version>-mac-arm64.zip (ditto -c -k --keepParent), with <zip>.sha256. A draft's zip is Kamata-<version>-mac-arm64-draft.zip and its README.txt says it is a draft.

  python3 -I scripts/package_mac_app.py --draft               build mac-release (cmake --build), check it, make the bundle and the zip (an owner build, not a release)
  python3 -I scripts/package_mac_app.py --public-repo <url>   the same for a release: REFUSED until MSC_REDISTRIBUTION_CONFIRMED and GPL_SECTION7_MAC_CONFIRMED are set (below)
  --no-build takes the kamata the mac-release tree already holds; --build-dir names another tree; --out another folder; --disc <folder> (or KAMATA_DISC_FOLDER) adds the disc fingerprints

The bundle:
  Kamata.app/Contents/Info.plist                       bundle id, version (src/host/kamata_version.h), LSMinimumSystemVersion (the exe's own LC_BUILD_VERSION minos), the racing-games category
                                                       and GCSupportsGameMode (Game Mode), NSHighResolutionCapable
  Kamata.app/Contents/MacOS/kamata                     the built program; its only LC_RPATH is @executable_path/../Frameworks (the build's /usr/local/lib is removed)
  Kamata.app/Contents/Frameworks/libmetalirconverter.dylib   Apple's Metal Shader Converter library, byte for byte the installed one (its SHA-256 is third_party/PROVENANCE.md's; its id is
                                                       already @rpath/libmetalirconverter.dylib and Apple's signature is kept: nothing in it is changed)
  Kamata.app/Contents/Resources/kamata.icns            made here from src/host/live/kamata.ico (256 px, the project's own icon) with sips and iconutil; no binary is committed
  Kamata.app/Contents/Resources/LICENSE, THIRD_PARTY_NOTICES.txt
Signed ad hoc (codesign --sign -, no --deep: the library keeps Apple's signature and the bundle is sealed over it), then codesign --verify --strict. No notarisation, no Apple ID.
It writes nothing under its final name unless every check passes: the tracked files are clean and the exe is newer than every tracked build input; the tree is a Release build with -O2 or
-O3, arm64 only, KAMATA_TRACY, KAMATA_PIX and KAMATA_SANITIZE OFF; `kamata --version` says src/host/kamata_version.h's version; the exe links only system libraries and
@rpath/libmetalirconverter.dylib; it holds no forbidden name, no profiler string, no PE image and no MIPS ELF (scripts/check_release_binary.py's checks, plus its disc fingerprints when a
disc folder is given); the library's SHA-256 is the recorded one and its signature verifies; every notice text reads from the vendored trees (scripts/package_release.py's notice_sections).
The zip is not byte-reproducible (ditto writes the files' times); its SHA-256 is printed and written beside it.
"""
import argparse
import os
import plistlib
import re
import shutil
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True   # no __pycache__ in scripts/ (an untracked folder there would make the next run refuse the tree)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))   # -I leaves the script's folder out of the path
import check_release_binary as binary_check   # noqa: E402
import package_release as pc   # noqa: E402

ROOT = pc.ROOT
RELEASE_FILES = pc.RELEASE_FILES
BUNDLE_ID = "io.github.danisandoval.kamata"
CONVERTER = "libmetalirconverter.dylib"
CONVERTER_INCLUDE = "/usr/local/include/metal_irconverter"   # the package's headers, its Apache-2.0 LICENSE.txt and its Acknowledgements.rtf (the third-party notices of the library)
FRAMEWORKS_RPATH = "@executable_path/../Frameworks"
SYSTEM_PREFIXES = ("/System/Library/Frameworks/", "/usr/lib/")

# Apple's Metal Shader Converter library is copied into the bundle. Nothing installed on this Mac states that it may be redistributed: the LICENSE.txt beside its headers is Apache-2.0 for the
# headers, the man page says "All rights reserved", and the installer's licence agreement is not kept on disk (K13 slice 13, docs/status/k13/phase1.md). A release zip is refused until the
# owner has checked Apple's terms for the library and set this to True (and recorded the terms in third_party/PROVENANCE.md).
# Confirmed by the owner on 2026-12-08 ("Yes, confirmed", to "May the release bundle Apple's libmetalirconverter.dylib?"); recorded in docs/status/k13/phase1.md and PROVENANCE.
MSC_REDISTRIBUTION_CONFIRMED = True
# Kamata's GPL-3.0 LICENSE carried a section 7 additional permission for NVIDIA's libraries only. A bundled, non-system, proprietary library (libmetalirconverter.dylib) needs a like
# permission naming it before a GPL-3.0 program that links it is conveyed. A release zip is also refused until the owner has decided this and set this to True (with the LICENSE changed if needed).
# Decided by the owner on 2026-12-08 ("Yes, add it", to "Add a GPL extra permission for Apple's library, like NVIDIA's?"): LICENSE now carries a second section 7 permission, for
# libmetalirconverter.dylib, worded as the NVIDIA one; it ships as LICENSE beside and inside Kamata.app (docs/status/k13/phase1.md).
GPL_SECTION7_MAC_CONFIRMED = True
DRAFT_NOTICE = ("DRAFT BUILD - NOT A RELEASE. This zip is an owner build for checking only: the source link below is a placeholder. Do not publish or share it.\n\n")


def run(*cmd, capture=True):
    result = subprocess.run(list(cmd), capture_output=capture, text=True)
    if result.returncode != 0:
        raise SystemExit("package_mac_app: %s failed (exit %d): %s" % (" ".join(cmd), result.returncode, (result.stderr or result.stdout or "").strip()[-2000:]))
    return result.stdout if capture else ""


def load_commands(binary, name):
    """The values of every load command `name` of a Mach-O (LC_RPATH -> path, LC_BUILD_VERSION -> minos) as otool -l prints them."""
    key = {"LC_RPATH": "path", "LC_BUILD_VERSION": "minos"}[name]
    found, inside = [], False
    for line in run("otool", "-l", binary).splitlines():
        words = line.split()
        if words[:1] == ["cmd"]:
            inside = words[1:2] == [name]
        elif inside and words[:1] == [key]:
            found.append(words[1])
    return found


def linked_libraries(binary):
    return [line.split(" (compatibility")[0].strip() for line in run("otool", "-L", binary).splitlines()[1:] if line.strip()]


def check_build_tree(values):
    problems = []
    if values.get("CMAKE_BUILD_TYPE") != "Release":
        problems.append("CMAKE_BUILD_TYPE is %r, not Release" % values.get("CMAKE_BUILD_TYPE"))
    for flags in ("CMAKE_CXX_FLAGS_RELEASE", "CMAKE_C_FLAGS_RELEASE"):
        if not {"-O2", "-O3"} & set(values.get(flags, "").split()):
            problems.append("%s is %r: it must contain -O2 or -O3 (an unoptimised build)" % (flags, values.get(flags)))
    if values.get("CMAKE_OSX_ARCHITECTURES") != "arm64":
        problems.append("CMAKE_OSX_ARCHITECTURES is %r, not arm64 (the Mac release is for Apple silicon)" % values.get("CMAKE_OSX_ARCHITECTURES"))
    for option in ("KAMATA_TRACY", "KAMATA_PIX", "KAMATA_SANITIZE"):
        if values.get(option, "OFF").upper() not in ("OFF", "0", "FALSE", "NO", ""):
            problems.append("%s is %s: it must be OFF in a release" % (option, values.get(option)))
    return problems


def check_fresh(exe, build_dir):
    """As the Windows packager's: the tracked files clean, no untracked build input (Finder's .DS_Store files aside) and the exe newer than every tracked build input (Markdown notes aside)."""
    problems = []
    if pc.git("status", "--porcelain", "--untracked-files=no"):
        problems.append("tracked files are modified or staged: commit first (the release is the commit it was built from)")
    untracked = [l[3:] for l in pc.git("status", "--porcelain", "--untracked-files=all", "--", "src", "cmake", "tests", "tools", "third_party", "scripts", "CMakeLists.txt", "CMakePresets.json").splitlines()
                 if l.startswith("??") and os.path.basename(l[3:]) != ".DS_Store"]
    if untracked:
        problems.append("untracked files that the build could compile are not in the commit (%d, the first: %s)" % (len(untracked), untracked[0]))
    stamp = os.path.getmtime(exe)
    newest, name = os.path.getmtime(os.path.join(build_dir, "CMakeCache.txt")), "CMakeCache.txt"
    for rel in pc.git("ls-files", "src", "cmake", "third_party", "CMakeLists.txt", "CMakePresets.json").splitlines():
        if rel.endswith(".md"):   # notes (third_party/PROVENANCE.md, READMEs) are no build input: a note written after the build does not make the exe stale
            continue
        t = os.path.getmtime(os.path.join(ROOT, rel))
        if t > newest:
            newest, name = t, rel
    if newest > stamp + 1:
        problems.append("the exe is older than %s: rebuild" % name)
    return problems


def recorded_converter_sha():
    text = pc.text_of(os.path.join(ROOT, "third_party", "PROVENANCE.md"))
    m = re.search(r"`libmetalirconverter\.dylib` `([0-9a-f]{64})`", text)
    if not m:
        raise SystemExit("package_mac_app: third_party/PROVENANCE.md records no SHA-256 for libmetalirconverter.dylib")
    return m.group(1)


def check_exe(exe, version, minimum):
    """Refusals about the program itself. Returns a list of problems."""
    problems = []
    archs = run("lipo", "-archs", exe).split()
    if archs != ["arm64"]:
        problems.append("the exe's architectures are %s, not arm64 alone" % archs)
    said = run(exe, "--version").strip()
    if said != "Kamata " + version:
        problems.append("kamata --version says %r, src/host/kamata_version.h says %s (rebuild)" % (said, version))
    others = [lib for lib in linked_libraries(exe) if not lib.startswith(SYSTEM_PREFIXES) and lib != "@rpath/" + CONVERTER]
    if others:
        problems.append("the exe links libraries that are neither the system's nor the converter: %s" % others)
    if "@rpath/" + CONVERTER not in linked_libraries(exe):
        problems.append("the exe does not link @rpath/%s (a build without Metal Shader Converter cannot draw)" % CONVERTER)
    if not minimum:
        problems.append("the exe has no LC_BUILD_VERSION minos")
    data = open(exe, "rb").read()
    lower = data.lower()
    problems += ["forbidden name in the binary: " + t for t in binary_check._contains_any(lower, binary_check.read_terms())]
    problems += ["Tracy or PIX string in the binary: " + t for t in binary_check._contains_any(lower, binary_check.PROFILER_NAMES)]
    if binary_check.embedded_images(data):
        problems.append("a PE image is embedded in the exe")
    if binary_check.count_mips_elf(data):
        problems.append("a MIPS ELF header is embedded (PS2 program data)")
    return problems, data


def check_converter(library, exe_minimum):
    problems = []
    if pc.sha256_of(library) != recorded_converter_sha():
        problems.append("%s's SHA-256 is %s, third_party/PROVENANCE.md records %s (another version: record it first)" % (library, pc.sha256_of(library), recorded_converter_sha()))
    ident = run("otool", "-D", library).splitlines()[1:]
    if not ident or any(line.strip() != "@rpath/" + CONVERTER for line in ident if not line.endswith(":")):
        problems.append("%s's install name is %s, not @rpath/%s" % (library, ident, CONVERTER))
    if "arm64" not in run("lipo", "-archs", library).split():
        problems.append("%s has no arm64 slice" % library)
    if subprocess.run(["codesign", "--verify", "--strict", library], capture_output=True).returncode != 0:
        problems.append("%s's own signature does not verify (it is copied as it is, with Apple's signature)" % library)
    minimums = load_commands(library, "LC_BUILD_VERSION")
    if any(tuple(int(p) for p in m.split(".")) > tuple(int(p) for p in exe_minimum.split(".")) for m in minimums):
        problems.append("%s needs macOS %s, later than the exe's %s" % (library, minimums, exe_minimum))
    return problems


def info_plist(version, minimum):
    return {
        "CFBundleName": "Kamata",
        "CFBundleDisplayName": "Kamata",
        "CFBundleIdentifier": BUNDLE_ID,
        "CFBundleExecutable": "kamata",
        "CFBundleIconFile": "kamata",
        "CFBundlePackageType": "APPL",
        "CFBundleShortVersionString": version,
        "CFBundleVersion": version,
        "CFBundleInfoDictionaryVersion": "6.0",
        "CFBundleDevelopmentRegion": "en",
        "LSMinimumSystemVersion": minimum,
        "LSArchitecturePriority": ["arm64"],
        "LSRequiresNativeExecution": True,
        "LSApplicationCategoryType": "public.app-category.racing-games",   # Apple's identifier (Fukami's has a hyphen for the last dot); with the key below it turns Game Mode on
        "GCSupportsGameMode": True,
        "NSHighResolutionCapable": True,
        "NSHumanReadableCopyright": "Kamata %s, GPL-3.0. It contains no game data." % version,
    }


def make_icon(ico, resources):
    """kamata.icns from the project's own kamata.ico (its largest image, 256 px; the 512 px sizes are scaled up)."""
    with tempfile.TemporaryDirectory() as tmp:
        big = os.path.join(tmp, "kamata.png")
        run("sips", "-s", "format", "png", ico, "--out", big)
        iconset = os.path.join(tmp, "kamata.iconset")
        os.makedirs(iconset)
        for size in (16, 32, 128, 256):
            for scale, suffix in ((1, ""), (2, "@2x")):
                run("sips", "-z", str(size * scale), str(size * scale), big, "--out", os.path.join(iconset, "icon_%dx%d%s.png" % (size, size, suffix)))
        run("iconutil", "-c", "icns", iconset, "-o", os.path.join(resources, "kamata.icns"))


def notice_sections_mac(deps):
    """The Windows packager's sections minus what the Mac build does not link (FSR 2, its d3dx12.h and Streamline are Direct3D 12 and DLSS code), plus Metal Shader Converter."""
    left_out = ("AMD FidelityFX", "d3dx12.h", "NVIDIA Streamline")
    sections = []
    for title, used, licence, text in pc.notice_sections(deps):
        if title.startswith(left_out):
            continue
        if title.startswith("miniz 3.1.2"):
            used = "CHD deflate decoding"   # the DLAA download is Windows only
        sections.append((title, used, licence, text))
    acknowledgements = run("textutil", "-convert", "txt", "-stdout", os.path.join(CONVERTER_INCLUDE, "Acknowledgements.rtf"))
    pc.expect("Metal Shader Converter", pc.macro_version(os.path.join(CONVERTER_INCLUDE, "ir_version.h"), ["IR_VERSION_MAJOR", "IR_VERSION_MINOR", "IR_VERSION_PATCH"]), "4.0.3")
    sections.append(("Apple Metal Shader Converter 4.0.3: libmetalirconverter.dylib (in Kamata.app/Contents/Frameworks)", "turns each pipeline's shaders into Metal code when the pipeline is made",
                     "Apple's own (Copyright (C) 2023-2026 Apple Inc. All rights reserved), under Apple's terms, which are not included here. The text below is the library's "
                     "Acknowledgements (Acknowledgements.rtf): the licences of the third-party code inside it, not Apple's terms for the library itself",
                     acknowledgements))
    sections.append(("Apple Metal Shader Converter headers (metal_irconverter, metal_irconverter_runtime)", "compiled into kamata: the converter's interface and its runtime helpers",
                     "Apache-2.0", pc.whole(os.path.join(CONVERTER_INCLUDE, "LICENSE.txt"))))
    return sections


def make_notices(deps, version):
    out = ["Kamata %s for the Mac: licences of the software inside Kamata.app" % version, "",
           "Kamata's own code is under the GNU General Public License version 3, with an additional permission under its section 7 to convey it with Apple's Metal Shader Converter library (LICENSE in this folder).",
           "Kamata contains no game data and no code taken from a console emulator. The components below are linked into Kamata.app/Contents/MacOS/kamata, except Apple's Metal Shader",
           "Converter library, which is a separate file in Kamata.app/Contents/Frameworks. Each text is the one the component ships with.",
           "SDL's source also holds the Khronos and Direct3D headers and X11-only code (imKStoUCS); headers carry no code into the program and the X11 code is not built for the Mac.",
           "macOS, Metal and the other system frameworks are used from the system and are not part of this download.", ""]
    for title, used, licence, text in notice_sections_mac(deps):
        if not text.strip():
            raise SystemExit("package_mac_app: no licence text could be read for " + title)
        out += [pc.RULE, title, "Used for: " + used, "Licence: " + licence, pc.RULE, "", text.rstrip(), ""]
    return "\n".join(out) + "\n"


def make_bundle(app, exe, library, version, minimum, notices):
    contents = os.path.join(app, "Contents")
    macos, frameworks, resources = (os.path.join(contents, d) for d in ("MacOS", "Frameworks", "Resources"))
    for folder in (macos, frameworks, resources):
        os.makedirs(folder)
    shutil.copyfile(exe, os.path.join(macos, "kamata"))
    os.chmod(os.path.join(macos, "kamata"), 0o755)
    shutil.copyfile(library, os.path.join(frameworks, CONVERTER))   # byte for byte: no install_name_tool, no lipo, Apple's signature kept
    os.chmod(os.path.join(frameworks, CONVERTER), 0o755)
    bundled_exe = os.path.join(macos, "kamata")
    for path in load_commands(bundled_exe, "LC_RPATH"):
        run("install_name_tool", "-delete_rpath", path, bundled_exe)
    run("install_name_tool", "-add_rpath", FRAMEWORKS_RPATH, bundled_exe)
    with open(os.path.join(contents, "Info.plist"), "wb") as f:
        plistlib.dump(info_plist(version, minimum), f)
    with open(os.path.join(contents, "PkgInfo"), "w", encoding="ascii") as f:
        f.write("APPL????")
    make_icon(os.path.join(ROOT, "src", "host", "live", "kamata.ico"), resources)
    shutil.copyfile(os.path.join(ROOT, "LICENSE"), os.path.join(resources, "LICENSE"))
    with open(os.path.join(resources, "THIRD_PARTY_NOTICES.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write(notices)
    run("xattr", "-cr", app)   # Finder and the build leave attributes that codesign refuses ("resource fork, Finder information, or similar detritus")
    run("codesign", "--force", "--sign", "-", "--timestamp=none", app)   # signs the main exe and seals Contents; the library is sealed as it is, with Apple's signature (no --deep)


def verify_bundle(app, library):
    """What the release check also asserts on the unpacked zip: the seal, the rpath, the library and the plist."""
    problems = []
    check = subprocess.run(["codesign", "--verify", "--strict", "--verbose=2", app], capture_output=True, text=True)
    if check.returncode != 0:
        problems.append("codesign --verify --strict: " + (check.stderr or check.stdout).strip())
    exe = os.path.join(app, "Contents", "MacOS", "kamata")
    if load_commands(exe, "LC_RPATH") != [FRAMEWORKS_RPATH]:
        problems.append("the bundled exe's LC_RPATH is %s, not [%s]" % (load_commands(exe, "LC_RPATH"), FRAMEWORKS_RPATH))
    bundled = os.path.join(app, "Contents", "Frameworks", CONVERTER)
    if pc.sha256_of(bundled) != pc.sha256_of(library):
        problems.append("the bundled converter differs from " + library)
    with open(os.path.join(app, "Contents", "Info.plist"), "rb") as f:
        plist = plistlib.load(f)
    for key, wanted in (("LSApplicationCategoryType", "public.app-category.racing-games"), ("GCSupportsGameMode", True), ("NSHighResolutionCapable", True), ("CFBundleExecutable", "kamata")):
        if plist.get(key) != wanted:
            problems.append("Info.plist %s is %r, not %r" % (key, plist.get(key), wanted))
    return problems


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--public-repo", help="the link of the public repository the source is published in (README.txt names it); refused until MSC_REDISTRIBUTION_CONFIRMED and GPL_SECTION7_MAC_CONFIRMED")
    ap.add_argument("--draft", action="store_true", help="no release: README.txt carries a marked placeholder (an owner build and the release check)")
    ap.add_argument("--no-build", action="store_true", help="take the kamata the build tree already holds")
    ap.add_argument("--build-dir", default=os.path.join(ROOT, "local", "build", "mac-release"))
    ap.add_argument("--out", default=os.path.join(ROOT, "local", "release"), help="the folder of the bundle's folder and the zip (default local/release)")
    ap.add_argument("--disc", default=os.environ.get("KAMATA_DISC_FOLDER"), help="the unpacked disc: the exe is also checked for byte windows of it")
    args = ap.parse_args()
    if not args.public_repo and not args.draft:
        raise SystemExit("package_mac_app: refused: a release names where its source is published: give --public-repo <url> (or --draft for an owner build)")
    if args.public_repo and not (MSC_REDISTRIBUTION_CONFIRMED and GPL_SECTION7_MAC_CONFIRMED):
        open_questions = [question for confirmed, question in (
            (MSC_REDISTRIBUTION_CONFIRMED, "MSC_REDISTRIBUTION_CONFIRMED: do Apple's terms allow redistributing libmetalirconverter.dylib inside Kamata.app?"),
            (GPL_SECTION7_MAC_CONFIRMED, "GPL_SECTION7_MAC_CONFIRMED: does Kamata's GPL-3.0 LICENSE need a section 7 permission for the bundled proprietary libmetalirconverter.dylib, as it has for NVIDIA's libraries?"),
        ) if not confirmed]
        raise SystemExit("package_mac_app: refused: two owner questions gate a Mac release (docs/status/k13/phase1.md, slice 13); still open in this script:\n  "
                         + "\n  ".join(open_questions) + "\nUse --draft for an owner build.")
    version = "%d.%d.%d" % pc.read_version()
    build_dir = args.build_dir
    exe = os.path.join(build_dir, "src", "host", "kamata")
    if not args.no_build:
        print("building %s ..." % build_dir, flush=True)
        run("cmake", "--build", build_dir, "--target", "kamata", capture=False)
    values = pc.cache_values(build_dir)
    library = values.get("KAMATA_IRCONVERTER_LIBRARY", "")
    problems = check_build_tree(values)
    if not os.path.isfile(exe):
        raise SystemExit("package_mac_app: no exe at " + exe)
    if not os.path.isfile(library):
        raise SystemExit("package_mac_app: the build names no Metal Shader Converter library (KAMATA_IRCONVERTER_LIBRARY is %r)" % library)
    problems += check_fresh(exe, build_dir)
    minimum = (load_commands(exe, "LC_BUILD_VERSION") or [""])[0]
    exe_problems, data = check_exe(exe, version, minimum)
    problems += exe_problems
    problems += check_converter(library, minimum or "0")
    if args.disc and os.path.isdir(args.disc):
        print("checking the exe for byte windows of the disc in %s ..." % args.disc, flush=True)
        problems += binary_check.disc_findings(data, args.disc, quiet=True)
    if problems:
        raise SystemExit("package_mac_app: refused:\n  " + "\n  ".join(problems))
    source_line = args.public_repo or pc.PLACEHOLDER
    readme = pc.text_of(os.path.join(RELEASE_FILES, "README-mac.txt")).replace("{version}", version).replace("{source_line}", source_line).replace("{minimum}", minimum)
    if args.draft:
        readme = DRAFT_NOTICE + readme
    notices = make_notices(os.path.join(ROOT, "local", "deps"), version)

    folder_name = "Kamata-%s-mac" % version
    folder = os.path.join(args.out, folder_name)
    zip_path = os.path.join(args.out, "Kamata-%s-mac-arm64%s.zip" % (version, "-draft" if args.draft else ""))   # a draft is never mistaken for the release zip
    os.makedirs(args.out, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.out) as tmp:   # made beside the final place so that the renames below do not cross volumes
        staged = os.path.join(tmp, folder_name)
        os.makedirs(staged)
        app = os.path.join(staged, "Kamata.app")
        make_bundle(app, exe, library, version, minimum, notices)
        shutil.copyfile(os.path.join(ROOT, "LICENSE"), os.path.join(staged, "LICENSE"))
        for name, text in (("README.txt", readme), ("THIRD_PARTY_NOTICES.txt", notices)):
            with open(os.path.join(staged, name), "w", encoding="utf-8", newline="\n") as f:
                f.write(text)
        problems = verify_bundle(app, library)
        if problems:
            raise SystemExit("package_mac_app: the bundle is refused:\n  " + "\n  ".join(problems))
        staged_zip = os.path.join(tmp, os.path.basename(zip_path))
        run("ditto", "-c", "-k", "--keepParent", staged, staged_zip)
        sha = pc.sha256_of(staged_zip)
        if os.path.exists(folder):
            shutil.rmtree(folder)
        os.replace(staged, folder)
        os.replace(staged_zip, zip_path)
        with open(zip_path + ".sha256", "w", encoding="ascii", newline="\n") as f:
            f.write("%s *%s\n" % (sha, os.path.basename(zip_path)))
    print("app:    %s (version %s, macOS %s or later, arm64)" % (os.path.join(folder, "Kamata.app"), version, minimum))
    print("zip:    %s (%d bytes)\nsha256: %s" % (zip_path, os.path.getsize(zip_path), sha))
    if args.draft:
        print("DRAFT: README.txt says so and carries a placeholder for the source link: do not publish this zip.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
