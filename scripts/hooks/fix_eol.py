"""Repair line endings so no file in the repository ends up with the wrong ones.

Policy (same as .gitattributes): text files are LF only; .cmd, .bat and .ps1 are
CRLF only; every text file ends with a newline.

Two ways to run it:
  - as a Claude Code PostToolUse hook (settings.json): reads the hook JSON on stdin,
    repairs the one file that Write or Edit just touched, and says so on stdout;
  - by hand: `python scripts/hooks/fix_eol.py --all` (every tracked text file) or
    `python scripts/hooks/fix_eol.py FILE...`; `--check` only reports (ctest runs
    `--all --check`, and `--selftest` proves the check can fail).
Exit code 0 always for the hook; 1 from --check when a file is wrong.
Why Python and not CMake: CMake's file(READ) drops the CR of a CRLF pair on Windows,
so a CMake check cannot see the problem.
"""
import json
import os
import subprocess
import sys
import tempfile

CRLF_EXT = {".cmd", ".bat", ".ps1"}
BINARY_EXT = {".pkl", ".png", ".jpg", ".jpeg", ".gif", ".ico", ".bin", ".zip", ".gz", ".7z", ".exe",
              ".dll", ".lib", ".obj", ".pdb", ".pdf", ".ttf", ".otf", ".woff", ".woff2", ".mp4",
              ".wav", ".ogg", ".chd"}
SKIP_PARTS = ("/local/", "/build/", "/.git/", "/third_party/")


def repo_root():
    here = os.path.dirname(os.path.abspath(__file__))
    return os.path.dirname(os.path.dirname(here))


def wanted(path):
    norm = path.replace("\\", "/")
    ext = os.path.splitext(norm)[1].lower()
    if ext in BINARY_EXT or any(p in norm + "/" for p in SKIP_PARTS):
        return False
    return os.path.isfile(path)


def fixed_bytes(path, data):
    ext = os.path.splitext(path)[1].lower()
    if b"\x00" in data:
        return data  # binary
    text = data.replace(b"\r\n", b"\n").replace(b"\r", b"\n")
    if text and not text.endswith(b"\n"):
        text += b"\n"
    if ext in CRLF_EXT:
        text = text.replace(b"\n", b"\r\n")
    return text


def process(path, check_only):
    """Return True when the file was wrong (and, unless check_only, has been repaired)."""
    if not wanted(path):
        return False
    with open(path, "rb") as f:
        data = f.read()
    new = fixed_bytes(path, data)
    if new == data:
        return False
    if not check_only:
        with open(path, "wb") as f:
            f.write(new)
    return True


def tracked_files(root):
    out = subprocess.run(["git", "-C", root, "ls-files", "-z"], capture_output=True, check=True).stdout
    return [os.path.join(root, p.decode()) for p in out.split(b"\0") if p]


def selftest():
    cases = [
        ("crlf_in_cpp", "x.cpp", b"int a\r\nint b\r\n", True),
        ("bare_cr", "x.cpp", b"int a\rint b\n", True),
        ("no_final_newline", "x.cpp", b"int a", True),
        ("lf_in_cmd", "x.cmd", b"@echo off\necho hi\n", True),
        ("mixed_cmd", "x.cmd", b"@echo off\r\necho hi\n", True),
        ("cmd_without_final_newline", "x.cmd", b"@echo off\r\necho hi", True),
        ("clean_cpp", "ok.cpp", b"int a\nint b\n", False),
        ("clean_cmd", "ok.cmd", b"@echo off\r\necho hi\r\n", False),
    ]
    bad = 0
    with tempfile.TemporaryDirectory() as tmp:
        for name, fname, body, must_flag in cases:
            path = os.path.join(tmp, name + "_" + fname)
            with open(path, "wb") as f:
                f.write(body)
            flagged = process(path, True)
            if flagged != must_flag:
                print("selftest FAILED: %s flagged=%s expected=%s" % (name, flagged, must_flag))
                bad += 1
            elif must_flag:
                process(path, False)
                if process(path, True):
                    print("selftest FAILED: %s not repaired" % name)
                    bad += 1
    print("line-ending selftest: %s" % ("FAILED" if bad else "passed"))
    return 1 if bad else 0


def main(argv):
    if "--selftest" in argv:
        return selftest()
    check_only = "--check" in argv
    args = [a for a in argv if not a.startswith("--")]
    if "--all" in argv:
        files = tracked_files(repo_root())
    elif args:
        files = [os.path.abspath(a) for a in args]
    else:
        # Hook mode: Claude Code passes JSON on stdin.
        try:
            payload = json.load(sys.stdin)
            path = payload.get("tool_input", {}).get("file_path", "")
        except Exception:
            return 0
        if not path:
            return 0
        root = repo_root().replace("\\", "/").lower()
        norm = os.path.abspath(path).replace("\\", "/").lower()
        # Only files of this repository or of one of its worktrees.
        if not (norm.startswith(root + "/") or "/dev/kamata/" in norm):
            return 0
        if process(os.path.abspath(path), False):
            print("fix_eol: normalised line endings of " + path)
        return 0
    changed = [p for p in files if process(p, check_only)]
    for p in changed:
        print(("wrong: " if check_only else "fixed: ") + os.path.relpath(p, repo_root()))
    print("%d file(s) %s" % (len(changed), "with wrong line endings" if check_only else "repaired"))
    return 1 if (check_only and changed) else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
