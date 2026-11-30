"""Compare the '[gate3-digest] start=N cycle=C ram=H' lines of two Fukami stderr logs; print the first start that differs."""
import re, sys

LINE = re.compile(r"\[gate3-digest\] start=(\d+) cycle=(\d+) ram=([0-9a-f]+)")


def digests(path):
    out = {}
    with open(path, errors="replace") as f:
        for line in f:
            m = LINE.search(line)
            if m:
                out[int(m.group(1))] = (int(m.group(2)), m.group(3))
    return out


def main(argv):
    if len(argv) != 3:
        print("usage: digest_compare.py <live-stderr.log> <replay-stderr.log>")
        return 2
    a, b = digests(argv[1]), digests(argv[2])
    common = sorted(set(a) & set(b))
    print("starts: first %d, second %d, common %d" % (len(a), len(b), len(common)))
    for n in common:
        if a[n] != b[n]:
            print("first difference at start %d: first %s, second %s" % (n, a[n], b[n]))
            return 1
    print("equal through start %d" % (common[-1] if common else 0))
    return 0


sys.exit(main(sys.argv))
