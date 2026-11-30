#!/usr/bin/env python3
"""Reads a built kamata.exe and fails when it holds what a release must not (docs/K10_PLAN.md, row "Binary clean").

Usage:
  check_release_binary.py <kamata.exe>               the static checks (ctest release_binary_check)
  check_release_binary.py <kamata.exe> --disc-only   only the game-data fingerprints against the disc folder in
                                                     KAMATA_DISC_FOLDER (or --disc <folder>); exit 77 without one
                                                     (ctest host_release_binary_disc)
  check_release_binary.py <kamata.exe> --selftest    plants each forbidden thing in a copy of the exe, in made-up executables and in a
                                                     made-up disc, and demands that the check sees it (ctest release_binary_check_selftest)
Exit: 0 clean, 1 a finding, 2 usage or unreadable file, 77 skipped.

What the static checks cover (nothing is read from the network or the disc):
  1. The forbidden names of cmake/forbidden_names.txt (the list the source check uses too), as ASCII and as UTF-16, any case.
  2. Tracy and PIX: their strings and their import names (TracyClient, WinPixEventRuntime, PIXBeginEvent ...).
  3. The import table and the delay-import table (parsed, bounds-checked): every DLL must be on ALLOWED_IMPORTS, a Windows system DLL; none may name a profiler.
  4. A second executable or a PS2 program inside: any PE image (an MZ header whose e_lfanew points at PE) beyond the file's own, or an ELF header of a MIPS program.
  5. No NVIDIA file inside: the DLAA files are downloaded on the player's yes, never shipped (an embedded DLL shows as 4 above).
What the disc check covers: windows of 32 bytes sampled at even steps from every file under the player's disc folder (subfolders too) must not
appear in the exe as a run of MIN_RUN bytes or more. The names of the disc's files (SLUS_200.02, SYSTEM.CNF, BOOT2) are allowed in the exe: the
loader reads them by name at run time. Their contents are not. Sampling steps: the boot ELF every 320 bytes; any other file at most every
256 KB (never fewer than PER_FILE_MIN windows), so an embedded piece of 256 KB + MIN_RUN bytes or more is always seen, a shorter piece of a big file may be missed.
"""
import os
import struct
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))   # -I leaves the script's folder out of the path
from pe_info import Pe, embedded_images   # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FORBIDDEN_FILE = os.path.join(ROOT, "cmake", "forbidden_names.txt")

# Windows system DLLs the release exe may import (2026-11-28, from the built msvc-release and clangcl-release exe; the C runtime is
# linked statically, so no MSVCP/VCRUNTIME/api-ms-win-crt). Each line says what asks for it.
ALLOWED_IMPORTS = {
    "kernel32.dll", "user32.dll", "gdi32.dll", "advapi32.dll", "shell32.dll", "ole32.dll", "oleaut32.dll",   # the system's basics, SDL3, the launch dialogs
    "winmm.dll", "imm32.dll", "version.dll", "setupapi.dll",                                                  # SDL3: timers, input method, device enumeration
    "comctl32.dll",                                                                                          # the launch's progress window
    "d3d12.dll", "dxgi.dll", "dwmapi.dll",                                                                   # the renderer and the compositor's timing
    "bcrypt.dll", "wintrust.dll", "crypt32.dll", "winhttp.dll",                                              # the DLAA download: HTTPS, the signature of what was fetched
    "dbghelp.dll",                                                                                           # the crash dump writer (MiniDumpWriteDump, host/live/crash_dump.cpp): a system DLL, local file only
}

# Names that are only ever Tracy's or PIX's (checked in the bytes, any case, ASCII and UTF-16, and in the import names).
PROFILER_NAMES = [
    "tracy", "winpixeventruntime", "pixbeginevent", "pixendevent", "pixsetmarker", "pixscopedevent",
    "pixeventsgpu", "pixeventsthreadinfo", "pixgetthreadinfo", "pixreportcounter", "pixloadlatestwingputransportlib",
]

WINDOW = 32
MIN_DISTINCT = 12          # a window of mostly one byte value (padding, zero tables) is no fingerprint
PER_FILE_MIN = 300         # windows per disc file at least
PER_FILE_MAX = 4000        # and at most (a file of over 1 GB is sampled further apart than 256 KB)
FILE_STEP = 256 * 1024     # the step of a big file's windows
PER_ELF = 4000             # windows of the boot ELF (one every 320 bytes: a table of MIN_RUN bytes holds at least one)
MIN_RUN = 512              # a run this long or longer, equal in the exe and on the disc, is data; shorter ones are constants a port legitimately holds
RUN_LOOK = 65536           # how far a hit is followed in each direction
MIPS_ELF = b"\x7fELF\x01\x01\x01"   # an ELF header of the 32-bit little-endian kind; e_machine 8 (MIPS) is the PS2's program
DOS_STUB = b"This program cannot be run in DOS mode."


def read_terms(path=FORBIDDEN_FILE):
    terms = []
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if line and not line.startswith("#"):
                terms.append(line.lower())
    if not terms:
        raise SystemExit("no terms in " + path)
    return terms


def count_mips_elf(data):
    n, i = 0, data.find(MIPS_ELF)
    while i >= 0:
        if data[i + 18:i + 20] == b"\x08\x00":
            n += 1
        i = data.find(MIPS_ELF, i + 1)
    return n


def _contains_any(blob_lower, terms):
    found = []
    for term in terms:
        ascii_hit = term.encode("ascii") in blob_lower
        wide_hit = term.encode("utf-16-le") in blob_lower
        if ascii_hit or wide_hit:
            found.append(term + (" (UTF-16)" if wide_hit and not ascii_hit else ""))
    return found


def static_findings(data, terms):
    problems = []
    lower = data.lower()
    for term in _contains_any(lower, terms):
        problems.append("forbidden name in the binary: " + term)
    for name in _contains_any(lower, PROFILER_NAMES):
        problems.append("Tracy or PIX string in the binary: " + name)
    try:
        imports = Pe(data).imports()
    except (ValueError, struct.error) as why:
        return problems + ["the import table cannot be read: %s" % why]
    for dll, _, kind in imports:
        if dll not in ALLOWED_IMPORTS:
            problems.append("%s of a DLL that is not allowed: %s" % (kind, dll))
        if any(p in dll for p in PROFILER_NAMES):
            problems.append("%s of a profiler: %s" % (kind, dll))
    images = embedded_images(data)
    if images != [0]:
        problems.append("%d PE images in the binary, at %s (1 expected, at 0: another means an executable or DLL is embedded)" % (len(images), [hex(i) for i in images]))
    if count_mips_elf(data):
        problems.append("a MIPS ELF header is embedded (PS2 program data)")
    return problems


def windows_of(path, per_file):
    """Evenly spaced WINDOW-byte windows of a file that are varied enough to be a fingerprint: {window: file offset}."""
    size = os.path.getsize(path)
    if size < WINDOW:
        return {}
    out = {}
    with open(path, "rb") as f:
        if size <= 16 * 1024 * 1024:
            blob = f.read()
            step = max(1, (size - WINDOW) // per_file)
            for at in range(0, size - WINDOW + 1, step):
                w = blob[at:at + WINDOW]
                if len(set(w)) >= MIN_DISTINCT:
                    out.setdefault(w, at)
        else:
            step = (size - WINDOW) // per_file
            for k in range(per_file):
                f.seek(k * step)
                w = f.read(WINDOW)
                if len(w) == WINDOW and len(set(w)) >= MIN_DISTINCT:
                    out.setdefault(w, k * step)
    return out


def disc_needles(folder):
    """{window: (path under the folder, offset)} over every file under the disc folder, subfolders included."""
    needles = {}
    for top, dirs, files in os.walk(folder):
        dirs.sort()
        for name in sorted(files):
            path = os.path.join(top, name)
            rel = os.path.relpath(path, folder).replace(os.sep, "/")
            if name.upper().startswith("SLUS"):
                per = PER_ELF
            else:
                per = min(PER_FILE_MAX, max(PER_FILE_MIN, os.path.getsize(path) // FILE_STEP))
            for w, at in windows_of(path, per).items():
                needles.setdefault(w, (rel, at))
    return needles


def key_of(window):
    """Where in a window to look: the 8 bytes with the most distinct values (a zero-heavy prefix occurs thousands of times in an exe, a varied one almost never)."""
    best, best_at = -1, 0
    for at in range(WINDOW - 8 + 1):
        n = len(set(window[at:at + 8]))
        if n > best:
            best, best_at = n, at
            if n == 8:
                break
    return best_at


def common_run(data, at, folder, rel, offset):
    """The length of the run of equal bytes around a hit (the exe from `at`, the disc file from `offset`), looked for up to RUN_LOOK each way."""
    with open(os.path.join(folder, rel), "rb") as f:
        lo = max(0, offset - RUN_LOOK)
        f.seek(lo)
        blob = f.read(offset - lo + WINDOW + RUN_LOOK)
    here = offset - lo
    back = 0
    while back < here and at - back > 0 and data[at - back - 1] == blob[here - back - 1]:
        back += 1
    fwd = WINDOW
    while here + fwd < len(blob) and at + fwd < len(data) and data[at + fwd] == blob[here + fwd]:
        fwd += 1
    return back + fwd


def disc_findings(data, folder, quiet=False):
    """A run of MIN_RUN equal bytes or more is game data in the exe. A shorter one is a small table of constants that the ported code holds
    (the physics' own numbers); it is printed as a note and does not fail."""
    needles = disc_needles(folder)
    if not needles:
        return ["no fingerprints could be taken from " + folder]
    by_key = {}
    for w, hit in needles.items():
        k = key_of(w)
        by_key.setdefault((w[k:k + 8], k), []).append((w, hit))
    problems, seen, notes = [], set(), {}
    find = data.find
    # One pass over the exe finds which keys occur at all: the exe's 8-byte words at each of the 8 alignments are read as integers (a C-speed cast) and intersected with the
    # needles' keys. Only keys that occur are then searched for their places (a search per key, which cost 20 s over 6,500 keys, is left to those few).
    key_ints = {struct.unpack("<Q", key)[0] for key, _ in by_key}
    present = set()
    view = memoryview(data)
    for shift in range(8):
        usable = (len(data) - shift) // 8 * 8
        present |= key_ints.intersection(view[shift:shift + usable].cast("Q"))
    by_key = {kk: g for kk, g in by_key.items() if struct.unpack("<Q", kk[0])[0] in present}
    for (key, k), group in by_key.items():   # each key that occurs, with the C-speed search, the whole window compared at the hit
        i = find(key)
        while i >= 0:
            start = i - k
            if start >= 0:
                for w, hit in group:
                    if data[start:start + WINDOW] == w and (hit, start) not in seen:
                        seen.add((hit, start))
                        run = common_run(data, start, folder, hit[0], hit[1])
                        if run >= MIN_RUN:
                            problems.append("game data in the binary: %d bytes of %s (offset 0x%x) equal at exe offset 0x%x" % (run, hit[0], hit[1], start))
                        else:
                            notes.setdefault((hit, run), []).append(start)   # the same table is often copied into several translation units
            i = find(key, i + 1)
    if notes and not quiet:
        largest = max(run for (_, run) in notes)
        print("note: %d short runs of disc bytes (the largest %d bytes, under %d) sit in the exe as small tables of constants: ported code, not data" % (sum(len(v) for v in notes.values()), largest, MIN_RUN))
    return problems


def make_pe(imports=(), delay=(), import_rva=None):
    """A made-up 64-bit PE image (one section) whose import and delay-import tables name the given DLLs: for the self-test of the table readers."""
    va, raw = 0x1000, 0x400
    body = bytearray(0x400)
    cursor = 0x200
    names = {}
    for n in list(imports) + list(delay):
        names[n] = cursor
        body[cursor:cursor + len(n) + 1] = n.encode() + b"\0"
        cursor += len(n) + 1
    imp_at, del_at = 0, 0x100
    for i, n in enumerate(imports):
        struct.pack_into("<5I", body, imp_at + 20 * i, 0, 0, 0, va + names[n], 0)
    for i, n in enumerate(delay):
        struct.pack_into("<8I", body, del_at + 32 * i, 1, va + names[n], 0, 0, 0, 0, 0, 0)
    head = bytearray(0x400)
    head[0:2] = b"MZ"
    struct.pack_into("<I", head, 0x3C, 0x80)
    head[0x40:0x40 + len(DOS_STUB)] = DOS_STUB
    head[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<HHIIIHH", head, 0x84, 0x8664, 1, 0, 0, 0, 0xF0, 0x22)
    opt = 0x98
    struct.pack_into("<H", head, opt, 0x20B)
    struct.pack_into("<I", head, opt + 108, 16)
    struct.pack_into("<II", head, opt + 112 + 8 * 1, (import_rva if import_rva is not None else va + imp_at) if imports else 0, 20 * (len(imports) + 1))
    struct.pack_into("<II", head, opt + 112 + 8 * 13, va + del_at if delay else 0, 32 * (len(delay) + 1))
    struct.pack_into("<8sIIIIIIHHI", head, opt + 0xF0, b".rdata", 0x400, va, 0x400, raw, 0, 0, 0, 0, 0x40000040)
    return bytes(head) + bytes(body)


def selftest(data, terms):
    """Mutation check: every forbidden thing planted in a copy of the exe (or a made-up image) must be found; the clean ones must pass."""
    bad = 0

    def expect(label, blob, needle):
        nonlocal bad
        got = static_findings(blob, terms)
        if not any(needle in g for g in got):
            print("SELFTEST FAIL: %s was not found (got %s)" % (label, got))
            bad += 1

    def expect_clean(label, blob):
        nonlocal bad
        got = static_findings(blob, terms)
        if got:
            print("SELFTEST FAIL: %s is not clean: %s" % (label, got))
            bad += 1

    expect_clean("the unmodified exe", data)
    expect("the first forbidden name", data + ("\0planted " + terms[0].upper() + " text\0").encode(), terms[0])
    expect("a forbidden name, UTF-16", data + ("planted " + terms[1]).encode("utf-16-le"), terms[1])
    expect("the last forbidden name", data + ("\0" + terms[-1] + "\0").encode(), terms[-1])
    expect("TracyClient", data + b"\0TracyClient.dll\0", "tracy")
    expect("WinPixEventRuntime", data + b"\0WinPixEventRuntime.dll\0", "winpixeventruntime")
    expect("PIXBeginEvent", data + b"\0PIXBeginEvent\0", "pixbeginevent")
    # The import mutation hits the name the import table points at (dwmapi.dll, parsed; a delay import since K10 N3, which the delay-import table reads the same way), not a string that happens to look like it.
    entries = [(n, at) for n, at, kind in Pe(data).imports() if n == "dwmapi.dll"]
    if entries:
        mutated = bytearray(data)
        mutated[entries[0][1]:entries[0][1] + 10] = b"evilxx.dll"
        expect("an unexpected import", bytes(mutated), "evilxx.dll")
    else:
        print("SELFTEST FAIL: dwmapi.dll is not imported, the import mutation has nothing to change")
        bad += 1
    # Made-up images: the readers see imports and delay imports, and refuse a table that points outside the sections.
    expect_clean("a made-up image with allowed imports", make_pe(["kernel32.dll"], ["d3d12.dll"]))
    expect("an import in a made-up image", make_pe(["kernel32.dll", "evil1.dll"]), "evil1.dll")
    expect("a delay import in a made-up image", make_pe(["kernel32.dll"], ["evil2.dll"]), "evil2.dll")
    expect("an import table outside every section", make_pe(["kernel32.dll"], import_rva=0x90000), "cannot be read")
    expect("an embedded image", data + make_pe(["kernel32.dll"]), "PE images")
    header = MIPS_ELF + b"\0" * 9 + b"\x02\x00\x08\x00" + b"\0" * 20
    expect("a MIPS ELF", data + header, "MIPS ELF")
    # The version reader reads the real exe's resource (the packager relies on it).
    if Pe(data).fixed_version() is None:
        print("SELFTEST FAIL: the exe has no readable version resource")
        bad += 1
    # The disc fingerprints, on a made-up disc folder with a subfolder: a window planted in the exe is found, a clean exe is not accused.
    with tempfile.TemporaryDirectory() as tmp:
        blob = bytes((i * 7919 + (i >> 8) * 31) & 0xFF for i in range(200000))
        sub = bytes((i * 104729 + (i >> 5) * 17 + 3) & 0xFF for i in range(100000))
        os.makedirs(os.path.join(tmp, "sub"))
        with open(os.path.join(tmp, "SLUS_999.99"), "wb") as f:
            f.write(blob)
        with open(os.path.join(tmp, "sub", "DATA.BIN"), "wb") as f:
            f.write(sub)
        if disc_findings(data, tmp, True):
            print("SELFTEST FAIL: the exe was accused of a made-up disc's bytes")
            bad += 1
        if disc_findings(data + blob[100000:100200], tmp, True):
            print("SELFTEST FAIL: 200 bytes of constants (under MIN_RUN) were failed as data")
            bad += 1
        if not disc_findings(data + blob[100000:101500], tmp, True):
            print("SELFTEST FAIL: 1500 bytes of a made-up disc file inside the exe were not found")
            bad += 1
        if not disc_findings(data + sub[50000:52000], tmp, True):
            print("SELFTEST FAIL: 2000 bytes of a file in a subfolder were not found")
            bad += 1
    if bad == 0:
        print("OK: the self-test saw every planted forbidden thing and accepted the clean images")
    return 1 if bad else 0


def report(problems, what):
    if problems:
        for p in problems:
            print("FAIL: " + p)
        return 1
    print("OK: " + what)
    return 0


def main(argv):
    args = list(argv[1:])
    if not args or args[0].startswith("-"):
        print(__doc__)
        return 2
    exe = args.pop(0)
    disc = None
    if "--disc" in args:
        at = args.index("--disc")
        disc = args[at + 1] if at + 1 < len(args) else None
    disc = disc or os.environ.get("KAMATA_DISC_FOLDER")
    try:
        with open(exe, "rb") as f:
            data = f.read()
    except OSError as why:
        print("cannot read %s: %s" % (exe, why))
        return 2
    terms = read_terms()
    if "--selftest" in args:
        return selftest(data, terms)
    if "--disc-only" in args:
        if not disc or not os.path.isdir(disc):
            print("KAMATA_SKIP: no disc folder (KAMATA_DISC_FOLDER or --disc)")
            return 77
        return report(disc_findings(data, disc), "no byte window of the disc in %s" % os.path.basename(exe))
    if "--disc" in args and disc and os.path.isdir(disc):
        return report(static_findings(data, terms) + disc_findings(data, disc), "static checks and disc fingerprints")
    return report(static_findings(data, terms), "no forbidden name, no Tracy or PIX, imports allowed (%d names checked)" % len(terms))


if __name__ == "__main__":
    sys.exit(main(sys.argv))
