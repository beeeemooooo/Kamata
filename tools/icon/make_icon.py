"""Kamata's app icon: an italic K racing out of a night horizon, with speed streaks.

Drawn with polygons at 4x supersampling, then reduced. The small sizes (16-32) drop the horizon and
the streaks' fine detail so the K stays legible. Writes kamata.ico (16..256) and preview PNGs.
"""
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter

OUT = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).parent
S = 1024          # master design size
SS = 4            # supersampling

NAVY_TOP = (14, 20, 44)
NAVY_BOT = (4, 6, 14)
GLOW = (255, 70, 60)
ACCENT = (255, 112, 32)
ACCENT2 = (255, 64, 72)
WHITE = (246, 248, 255)

SHEAR = 0.24      # italic slant: x moves right as y goes up


def sk(x, y, base=780):
    return (x + (base - y) * SHEAR, y)


def poly(draw, pts, fill, k):
    draw.polygon([(x * k, y * k) for x, y in pts], fill=fill)


def rounded_mask(n, radius_frac=0.2):
    m = Image.new("L", (n, n), 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, n - 1, n - 1), radius=int(n * radius_frac), fill=255)
    return m


def background(n, detail):
    img = Image.new("RGB", (n, n))
    px = img.load()
    for y in range(n):
        t = y / (n - 1)
        c = tuple(int(NAVY_TOP[i] * (1 - t) + NAVY_BOT[i] * t) for i in range(3))
        for x in range(n):
            px[x, y] = c
    if detail:
        # a low warm glow on the horizon
        glow = Image.new("L", (n, n), 0)
        gd = ImageDraw.Draw(glow)
        cy = int(n * 0.80)
        gd.ellipse((int(-n * 0.2), cy - int(n * 0.16), int(n * 1.2), cy + int(n * 0.16)), fill=115)
        glow = glow.filter(ImageFilter.GaussianBlur(n * 0.07))
        img = Image.composite(Image.new("RGB", (n, n), GLOW), img, glow)
        # the horizon line
        d = ImageDraw.Draw(img)
        d.rectangle((0, int(n * 0.80) - max(1, n // 400), n, int(n * 0.80) + max(1, n // 400)), fill=(255, 150, 90))
    return img


def letter(draw, k, detail):
    # stem
    poly(draw, [sk(250, 780), sk(400, 780), sk(400, 230), sk(250, 230)], WHITE, k)
    # upper arm: from the stem's middle up to the top right
    poly(draw, [sk(380, 560), sk(380, 455), sk(640, 230), sk(820, 230)], WHITE, k)
    # lower leg, in the accent colour, running out like a racing line
    leg = ACCENT if detail else ACCENT
    poly(draw, [sk(450, 470), sk(560, 400), sk(860, 780), sk(690, 780)], leg, k)
    if detail:
        # speed streaks to the left of the stem
        for y, x0, h, c in ((300, 70, 34, ACCENT2), (420, 20, 34, ACCENT), (540, 90, 34, ACCENT2)):
            x1 = 225
            poly(draw, [sk(x0, y + h), sk(x1, y + h), sk(x1, y), sk(x0 + 40, y)], c, k)


def render(n, detail):
    big = n * SS
    bg = background(big, detail)
    d = ImageDraw.Draw(bg)
    k = big / S
    letter(d, k, detail)
    img = bg.resize((n, n), Image.LANCZOS)
    out = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    out.paste(img, (0, 0), rounded_mask(n))
    return out


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    sizes = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]
    frames = {n: render(n, detail=n >= 48) for n in sizes}
    master = render(512, detail=True)
    master.save(OUT / "kamata_icon_512.png")
    frames[256].save(OUT / "kamata.ico", sizes=[(n, n) for n in sizes], append_images=[frames[n] for n in sizes if n != 256])
    # a preview sheet of the sizes on a light and a dark strip
    w = sum(sizes) + 12 * len(sizes) + 12
    sheet = Image.new("RGBA", (w, 2 * 256 + 36), (255, 255, 255, 255))
    ImageDraw.Draw(sheet).rectangle((0, 256 + 18, w, 2 * 256 + 36), fill=(32, 32, 36, 255))
    x = 12
    for n in sizes:
        sheet.alpha_composite(frames[n], (x, 9 + (256 - n) // 2))
        sheet.alpha_composite(frames[n], (x, 256 + 27 + (256 - n) // 2))
        x += n + 12
    sheet.save(OUT / "kamata_icon_sizes.png")


if __name__ == "__main__":
    main()
