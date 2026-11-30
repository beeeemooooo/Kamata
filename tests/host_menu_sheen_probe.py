"""Written fresh for Kamata (K8 playtest 3, 2026-11-21). The car select's sheen in a shot against the game's frames (docs/status/k8/playtest-3-sheen.md),
values measured once on the oracle's frames and written here. Stdlib only (zlib, struct): reads the 8-bit RGB or RGBA PNG kamata writes.
  host_menu_sheen_probe.py car shot-597x448.png      the list car (tick 1113 against t-2204): the mean RGB of three boxes on its highlights, each within 6 of 255
  host_menu_sheen_probe.py engine shot-2388x1792.png  the colour page's engine at tick 1254 (a 4x shot, box-reduced to 597x448: the stock frames are drawn at scale 4)
                                                    against its stock field: the engine box's luminance percentiles 99 and 99.5 (its thin highlights) within 10 of the game's and
                                                    within 4 of Kamata's own at this change
exit 0 pass, 1 fail, 2 unreadable"""
import struct
import sys
import zlib

CAR_TOLERANCE = 6.0
# box (x0, y0, x1, y1) in the 597 x 448 frame -> the game's mean RGB there (t-2204.png); without the sheen these were 20 to 49 lower.
CAR_PROBES = {
    "hood bulge right": ((300, 212, 360, 222), (223.9, 88.6, 88.2)),
    "bumper lip": ((250, 286, 350, 294), (95.6, 41.6, 52.5)),
    "bumper strip": ((220, 295, 240, 305), (58.7, 54.5, 52.8)),
}
ENGINE_TOLERANCE = 10.0
ENGINE_BOX = (150, 70, 330, 300)   # the engine, without the logo, the title, the typed line and the AT/MT box
# percentile -> the luminance of the oracle's 597 x 448 field 2347 (pt3-w1-frames, the pose Kamata's tick 1254 matches best: mean absolute 2.4 over the box); without the
# environment pass Kamata gives 122.7 and 140.7, with it 139.7 and 159.0
ENGINE_WANT = {99: 147.7, 99.5: 167.0}
# and Kamata's own values at this change (a regression pin, tighter than the game's tolerance: the pair is the best-aligned pose, not the same tick, so the game's check alone leaves room)
ENGINE_PIN = {99: 139.6, 99.5: 158.8}
ENGINE_PIN_TOLERANCE = 4.0
ENGINE_SCALE = 4


def read_png(path):
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    at, idat, width, height, channels = 8, b"", 0, 0, 0
    while at < len(data):
        size, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + size]
        if kind == b"IHDR":
            width, height, depth, colour = struct.unpack(">IIBB", body[:10])
            if depth != 8 or colour not in (2, 6) or body[12] != 0:
                raise ValueError("only 8-bit RGB or RGBA, not interlaced")
            channels = 3 if colour == 2 else 4
        elif kind == b"IDAT":
            idat += body
        at += 12 + size
    raw = zlib.decompress(idat)
    stride = width * channels
    rows, prev, at = [], bytearray(stride), 0
    for _ in range(height):
        kind, line = raw[at], bytearray(raw[at + 1:at + 1 + stride])
        at += 1 + stride
        if kind:
            for i in range(stride):
                a = line[i - channels] if i >= channels else 0
                b = prev[i]
                c = prev[i - channels] if i >= channels else 0
                if kind == 1:
                    line[i] = (line[i] + a) & 0xFF
                elif kind == 2:
                    line[i] = (line[i] + b) & 0xFF
                elif kind == 3:
                    line[i] = (line[i] + (a + b) // 2) & 0xFF
                elif kind == 4:
                    p = a + b - c
                    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                    line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 0xFF
        rows.append(line)
        prev = line
    return width, height, channels, rows


def check_car(width, height, channels, rows):
    if (width, height) != (597, 448):
        print("the shot is %d x %d, the car's probes are for 597 x 448" % (width, height))
        return 2
    failed = False
    for name, ((x0, y0, x1, y1), want) in CAR_PROBES.items():
        sums, n = [0, 0, 0], 0
        for y in range(y0, y1):
            for x in range(x0, x1):
                for k in range(3):
                    sums[k] += rows[y][x * channels + k]
                n += 1
        got = [s / n for s in sums]
        worst = max(abs(g - w) for g, w in zip(got, want))
        failed |= worst > CAR_TOLERANCE
        print("%-17s got %5.1f %5.1f %5.1f  game %5.1f %5.1f %5.1f  worst %4.1f %s" % ((name,) + tuple(got) + tuple(want) + (worst, "ok" if worst <= CAR_TOLERANCE else "FAIL")))
    return 1 if failed else 0


def percentile(values, q):
    v = sorted(values)
    k = (len(v) - 1) * q / 100.0
    lo = int(k)
    hi = min(lo + 1, len(v) - 1)
    return v[lo] + (v[hi] - v[lo]) * (k - lo)


def check_engine(width, height, channels, rows):
    s = ENGINE_SCALE
    if (width, height) != (597 * s, 448 * s):
        print("the shot is %d x %d, the engine's probe is for %d x %d" % (width, height, 597 * s, 448 * s))
        return 2
    x0, y0, x1, y1 = ENGINE_BOX
    lum = []
    for y in range(y0, y1):
        for x in range(x0, x1):
            total = 0
            for yy in range(y * s, y * s + s):
                row = rows[yy]
                for xx in range(x * s, x * s + s):
                    o = xx * channels
                    total += row[o] + row[o + 1] + row[o + 2]
            lum.append(total / (3.0 * s * s))
    failed = False
    for q, want in ENGINE_WANT.items():
        got = percentile(lum, q)
        pin = ENGINE_PIN[q]
        ok = abs(got - want) <= ENGINE_TOLERANCE and abs(got - pin) <= ENGINE_PIN_TOLERANCE
        failed |= not ok
        print("engine luminance p%-5s got %5.1f  game %5.1f (within %g)  pinned %5.1f (within %g)  %s" % (q, got, want, ENGINE_TOLERANCE, pin, ENGINE_PIN_TOLERANCE, "ok" if ok else "FAIL"))
    return 1 if failed else 0


def main():
    if len(sys.argv) != 3 or sys.argv[1] not in ("car", "engine"):
        print(__doc__)
        return 2
    try:
        image = read_png(sys.argv[2])
    except (OSError, ValueError, zlib.error) as e:
        print("cannot read %s: %s" % (sys.argv[2], e))
        return 2
    return check_car(*image) if sys.argv[1] == "car" else check_engine(*image)


if __name__ == "__main__":
    sys.exit(main())
