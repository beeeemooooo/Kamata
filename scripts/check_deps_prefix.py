#!/usr/bin/env python3
"""Check that Ninja can read the header dependencies of a build tree made with cl or clang-cl (D1844).

Ninja strips the lines `cl /showIncludes` prints by their prefix (`msvc_deps_prefix` in CMakeFiles/rules.ninja, which CMake found
at configure time). The compiler prints that prefix in the language of Windows ("Nota: inclusion del archivo: ") and encodes it
in the console's code page, so a tree configured under one code page and built under another (UTF-8 65001 against 850 or 1252)
matches no line: `ninja -t deps` shows 0 headers and a change to a header rebuilds nothing, leaving stale objects of an old layout.

This runs the tree's own compiler on a probe that includes one header, under the code page of the calling shell, and compares
the prefix it prints with the one in rules.ninja. Exit 0: equal (or a compiler that is not cl-like). Exit 1: different.
Usage: py -I scripts\\check_deps_prefix.py <build dir>
"""
import os
import re
import subprocess
import sys
import tempfile


def cached(build_dir, name):
    with open(os.path.join(build_dir, "CMakeCache.txt"), encoding="utf-8", errors="replace") as f:
        for line in f:
            if line.startswith(name + ":"):
                return line.split("=", 1)[1].strip()
    return None


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    build_dir = sys.argv[1]
    rules = os.path.join(build_dir, "CMakeFiles", "rules.ninja")
    if not os.path.exists(rules):
        print("check_deps_prefix: %s has no rules.ninja (not configured yet)" % build_dir)
        return 2
    with open(rules, "rb") as f:
        match = re.search(rb"^msvc_deps_prefix = (.*?)\r?$", f.read(), re.M)
    if not match:
        return 0  # not an MSVC-style compiler: nothing to check
    configured = match.group(1)
    compiler = cached(build_dir, "CMAKE_CXX_COMPILER")
    if not compiler:
        print("check_deps_prefix: no CMAKE_CXX_COMPILER in the cache")
        return 2
    with tempfile.TemporaryDirectory() as tmp:
        header = os.path.join(tmp, "probe.h")
        source = os.path.join(tmp, "probe.cpp")
        with open(header, "w") as f:
            f.write("#pragma once\n")
        with open(source, "w") as f:
            f.write('#include "probe.h"\n')
        done = subprocess.run([compiler, "/nologo", "/showIncludes", "/Zs", "/TP", source], cwd=tmp, capture_output=True)
    out = done.stdout + done.stderr
    # The probe's include line is "<prefix><path of probe.h>"; the path starts at the drive letter.
    line = next((l for l in out.splitlines() if l.rstrip().endswith(b"probe.h")), None)
    if line is None:
        print("check_deps_prefix: the compiler printed no include line for the probe: %r" % out[:200])
        return 2
    drive = re.search(rb"[A-Za-z]:\\", line)
    actual = line[: drive.start()] if drive else line
    if actual == configured:
        return 0
    print("check_deps_prefix: %s would record NO header dependencies (D1844)." % build_dir)
    print("  rules.ninja prefix: %r" % configured)
    print("  the compiler prints: %r (code page of this shell: set it to 65001 with `chcp 65001` and use scripts\\build.cmd)" % actual)
    print("  Rebuild the tree from scratch with the same code page for configure and build: scripts\\clean_local.cmd rm <preset>")
    return 1


if __name__ == "__main__":
    sys.exit(main())
