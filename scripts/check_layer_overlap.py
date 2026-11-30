"""Textual-overlap audit of Kamata's V0 execution layer against Fukami's runtime headers.

Usage: py -3 -I scripts/check_layer_overlap.py <fukami-checkout> [min-run-tokens]

Reads (never copies) ps2_runtime_macros.h and ps2_runtime.h from the Fukami
checkout, tokenises them and Kamata's tests/v0/ee/* and tools/census/*, and
lists every run of at least `min-run-tokens` consecutive identical tokens
(default 14, comments stripped). Exit 1 if there is any. Short shared runs are
expected and harmless: macro names and signatures dictated by the generated
sources, include lines, `for (int i = 0; i < 4`. Anything long is text that must
be rewritten. Written 2026-11-01 after the first audit found five such runs
(an inline function body, two macro definitions, a struct opening and a
constructor), all since rewritten.
"""
import glob
import os
import re
import sys


def tokens(text):
    text = re.sub(r'//[^\n]*', ' ', text)
    text = re.sub(r'/\*.*?\*/', ' ', text, flags=re.S)
    return re.findall(r'[A-Za-z_][A-Za-z_0-9]*|0x[0-9A-Fa-f]+|\d+|\S', text)


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    fukami = sys.argv[1]
    min_run = int(sys.argv[2]) if len(sys.argv) > 2 else 14
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    inc = os.path.join(fukami, 'third_party', 'ps2recomp', 'ps2xRuntime', 'include')
    ref = []
    for name in ('ps2_runtime_macros.h', 'ps2_runtime.h'):
        with open(os.path.join(inc, name), encoding='utf-8', errors='replace') as f:
            ref += tokens(f.read()) + ['<end of file>']
    n = 8
    grams = {tuple(ref[i:i + n]) for i in range(len(ref) - n + 1)}
    files = glob.glob(os.path.join(root, 'tests', 'v0', 'ee', '*')) + \
        glob.glob(os.path.join(root, 'tools', 'census', '*.[ch]*'))
    found = 0
    for path in sorted(files):
        with open(path, encoding='utf-8', errors='replace') as f:
            t = tokens(f.read())
        i = 0
        while i <= len(t) - n:
            if tuple(t[i:i + n]) in grams:
                j = i + n
                while j < len(t) and tuple(t[j - n + 1:j + 1]) in grams:
                    j += 1
                if j - i >= min_run:
                    found += 1
                    print('%s: %d shared tokens: %s' % (os.path.relpath(path, root), j - i, ' '.join(t[i:j])[:160]))
                i = j
            else:
                i += 1
    print('%d shared run(s) of at least %d tokens in %d files' % (found, min_run, len(files)))
    return 1 if found else 0


if __name__ == '__main__':
    sys.exit(main())
