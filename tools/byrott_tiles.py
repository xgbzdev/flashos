#!/usr/bin/env python3
"""ByroTT 4.0 "Mirage" art: the UI tileset, pixel icons, the boot logo.

  byrott_tiles.py OUTDIR

Writes into OUTDIR:
  tileset.png  every piece of the UI as 8x8 tiles: window frames, bars,
               buttons, the dock, menus, every letter, the icons and the logo.
               Edit this one picture to change how ByroTT looks.
  tileset.txt  where each piece is: "name col row w h" (in 8 px tiles)
  icon_earth.png / icon_earth_s.png   the Internet app (64 / 32 px)
  boot_logo.png                       the logo of the boot screen
  wall_sand.jpg                       the wallpaper when pyramids-planet is
                                      not in the build (it is private)
Copyright (c) 2026 FlashOS. All rights reserved.
"""
import math
import os
import sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.path.join(HERE, "..", "apps", "byrott", "art")
UNIFONT = os.path.join(HERE, "..", "apps", "byrott", "unifont.otf")
C = 8
PAL = {"K": (0, 0, 0), "O": (255, 140, 26), "D": (178, 82, 0), "L": (255, 200, 130),
       "W": (255, 255, 255), "Y": (255, 228, 190), "G": (168, 168, 168), ".": None}


class Atlas:
    COLS = 32

    def __init__(self):
        self.blocks = []          # (name, img, col, row)
        self.x = self.y = self.rowh = 0

    def section(self):
        if self.x:
            self.x, self.y, self.rowh = 0, self.y + self.rowh, 0

    def add(self, name, img):
        w, h = img.size[0] // C, img.size[1] // C
        assert img.size[0] % C == 0 and img.size[1] % C == 0, name
        if self.x + w > self.COLS:
            self.section()
        self.blocks.append((name, img, self.x, self.y))
        self.x += w
        self.rowh = max(self.rowh, h)

    def save(self, png, txt):
        rows = max(b[3] + b[1].size[1] // C for b in self.blocks)
        sheet = Image.new("RGBA", (self.COLS * C, rows * C), (0, 0, 0, 0))
        lines = ["# ByroTT 4.0 tileset: name col row w h (8 px tiles). Edit tileset.png freely;",
                 "# keep each piece where this list says it is."]
        for name, img, x, y in self.blocks:
            sheet.paste(img, (x * C, y * C))
            lines.append("%s %d %d %d %d" % (name, x, y, img.size[0] // C, img.size[1] // C))
        sheet.save(png)
        with open(txt, "w") as f:
            f.write("\n".join(lines) + "\n")


def art(rows, scale=2):
    im = Image.new("RGBA", (len(rows[0]), len(rows)), (0, 0, 0, 0))
    for y, r in enumerate(rows):
        for x, c in enumerate(r):
            if PAL[c]:
                im.putpixel((x, y), PAL[c] + (255,))
    return im.resize((im.size[0] * scale, im.size[1] * scale), Image.NEAREST)


def rot(rows, n):
    for _ in range(n):
        rows = ["".join(rows[len(rows) - 1 - y][x] for y in range(len(rows))) for x in range(len(rows[0]))]
    return rows


def shade(rows):
    return [r.replace("L", "D") for r in rows]


def nine(at, prefix, TL, TE, fill, dark=True):
    sh = shade if dark else (lambda r: r)
    parts = {"tl": TL, "t": TE, "tr": rot(TL, 1), "l": rot(TE, 3), "f": [fill * 8] * 8, "r": sh(rot(TE, 1)),
             "bl": sh(rot(TL, 3)), "b": sh(rot(TE, 2)), "br": sh(rot(TL, 2))}
    for k in ["tl", "t", "tr", "l", "f", "r", "bl", "b", "br"]:
        at.add(prefix + k, art(parts[k]))


def pix(img, art_px, size):
    i = img.convert("RGBA").resize((art_px, art_px), Image.LANCZOS)
    a = i.split()[3].point(lambda v: 255 if v > 110 else 0)
    i.putalpha(a)
    return i.resize((size, size), Image.NEAREST)


def earth(size):
    """a pixel-art globe: blue sea, green land, black outline"""
    n = 32
    im = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    cx = cy = (n - 1) / 2
    r = 14
    land = [(-0.5, -0.45, 0.32), (-0.25, 0.2, 0.28), (0.35, -0.3, 0.22), (0.45, 0.25, 0.3), (0.05, 0.62, 0.18), (-0.1, -0.7, 0.16)]
    for y in range(n):
        for x in range(n):
            dx, dy = (x - cx) / r, (y - cy) / r
            d = dx * dx + dy * dy
            if d > 1.0:
                continue
            if d > 0.80:
                im.putpixel((x, y), (0, 0, 0, 255))
                continue
            isl = any((dx - lx) ** 2 + (dy - ly) ** 2 < lr * lr for lx, ly, lr in land)
            shade_ = 1.0 - 0.35 * max(0.0, dx * 0.6 + dy * 0.6)
            col = (60, 170, 70) if isl else (40, 110, 230)
            if -0.75 < dx < -0.35 and -0.75 < dy < -0.4 and not isl:
                col = (150, 205, 255)        # shine
            im.putpixel((x, y), tuple(int(c * shade_) for c in col) + (255,))
    return im.resize((size, size), Image.NEAREST)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    os.makedirs(out, exist_ok=True)
    eg = earth(64)
    eg.save(os.path.join(out, "icon_earth.png"))
    earth(32).save(os.path.join(out, "icon_earth_s.png"))

    at = Atlas()
    # ---- window frame, dock slot, bars, panels
    nine(at, "win.", ["KKKKKKKK", "KLLLLLLL", "KLODOOOD", "KLDKKKKK", "KLOKWWWW", "KLOKWWWW", "KLDKWWWW", "KLOKWWWW"],
         ["KKKKKKKK", "LLLLLLLL", "OODOOODO", "KKKKKKKK", "WWWWWWWW", "WWWWWWWW", "WWWWWWWW", "WWWWWWWW"], "W")
    at.section()
    nine(at, "slot.", ["WWWWWWWW", "WKKKKKKK", "WKOOOOOO", "WKOLLLLL", "WKOLLLLL", "WKOLLLLL", "WKOLLLLL", "WKOLLLLL"],
         ["WWWWWWWW", "KKKKKKKK", "OOOOOOOO", "LLLLLLLL", "LLLLLLLL", "LLLLLLLL", "LLLLLLLL", "LLLLLLLL"], "L", False)
    at.section()
    at.add("title.top", art(["OOOOOOOO", "OLOOOLOO", "OOOOOOOO", "OOOOOOOO", "OOOOOOOO", "OOOOOOOO", "OOOOOOOO", "OOOOOOOO"]))
    at.add("title.bot", art(["OOOOOOOO", "OOOOOOOO", "OOOOOOOO", "OOOOOOOO", "OOOOOOOO", "OOOOOOOO", "ODODODOD", "DDDDDDDD"]))
    at.add("title.off", art(["YYYYYYYY", "YYYYYYYY", "YYYYYYYY", "YYYYYYYY", "YYYYYYYY", "YYYYYYYY", "YYYYYYYY", "LLLLLLLL"]))
    at.add("bar.top", art(["LLLLLLLL", "OOOOOOOO", "OOOOOOOO", "OOOOOOOO", "OOOOOOOO", "OOOOOOOO", "OOOOOOOO", "OOOOOOOO"]))
    at.add("bar.bot", art(["OOOOOOOO", "OOOOOOOO", "OOOOOOOO", "OOOOOOOO", "OOOOOOOO", "ODODODOD", "DDDDDDDD", "KKKKKKKK"]))
    for n, c in [("panel", "Y"), ("sel", "O"), ("black", "K"), ("white", "W"), ("light", "L")]:
        at.add(n, art([c * 4] * 4))
    at.add("line", art(["....", "....", "KKKK", "...."], 1).resize((8, 8), Image.NEAREST))
    at.add("btn._", art(["KKKKKKKK", "KWWWWWWK", "KWWWWWWK", "KWWWWWWK", "KWWWWWWK", "KWKKKKWK", "KWWWWWWK", "KKKKKKKK"]))
    at.add("btn.full", art(["KKKKKKKK", "KWWWWWWK", "KWKKKKWK", "KWKWWKWK", "KWKWWKWK", "KWKKKKWK", "KWWWWWWK", "KKKKKKKK"]))
    at.add("btn.back", art(["KKKKKKKK", "KWWWWWWK", "KWWKKKKK", "KWKKKKWK", "KWKWKKWK", "KWKKKWWK", "KWWWWWWK", "KKKKKKKK"]))
    at.add("btn.x", art(["KKKKKKKK", "KWWWWWWK", "KWKWWKWK", "KWWKKWWK", "KWWKKWWK", "KWKWWKWK", "KWWWWWWK", "KKKKKKKK"]))
    at.add("run", art(["....", "KKKK", "KKKK", "...."]))
    at.add("wifi", art(["......KK", "......KK", "...KK.KK", "...KK.KK", "KK.KK.KK", "KK.KK.KK", "KK.KK.KK", "KK.KK.KK"]))
    at.add("nowifi", art(["......GG", "......GG", "...GG.GG", "...GG.GG", "KK.GG.GG", "KK.GG.GG", "KK.GG.GG", "KK.GG.GG"]))
    at.add("arrow", art(["........", ".KK.....", ".KKKK...", ".KKKKKK.", ".KKKKKK.", ".KKKK...", ".KK.....", "........"]))
    # ---- letters: 8x16 Unifont glyphs, black (the colour is set when drawn)
    at.section()
    uf = ImageFont.truetype(UNIFONT, 16)
    for ch in range(32, 127):
        g = Image.new("RGBA", (8, 16), (0, 0, 0, 0))
        ImageDraw.Draw(g).text((0, 0), chr(ch), font=uf, fill=(0, 0, 0, 255))
        at.add("ch.%d" % ch, g)
    # ---- icons, pixelated: 64 px (desktop, lists) and 32 px (dock, menus)
    at.section()
    names = sorted(f[5:-4] for f in os.listdir(ART) if f.startswith("icon_") and f.endswith(".png") and not f.endswith("_s.png"))
    icons = {n: Image.open(os.path.join(ART, "icon_%s.png" % n)) for n in names}
    icons["earth"] = eg
    for n in sorted(icons):
        at.add("icon64." + n, pix(icons[n], 32, 64))
    at.section()
    for n in sorted(icons):
        at.add("icon32." + n, pix(icons[n], 16, 32))
    at.section()
    logo = Image.open(os.path.join(ART, "logo_mid.png"))
    at.add("logo24", pix(logo, 24, 24))
    at.add("logo32", pix(logo, 32, 32))
    at.save(os.path.join(out, "tileset.png"), os.path.join(out, "tileset.txt"))

    # ---- boot logo (sand screen)
    big = Image.open(os.path.join(ART, "logo_big.png")).convert("RGBA").resize((200, 200), Image.LANCZOS)
    big.save(os.path.join(out, "boot_logo.png"))

    # ---- fallback wallpaper: sand dunes and pyramids under a pale sky
    W, H = 1024, 768
    im = Image.new("RGB", (W, H))
    d = ImageDraw.Draw(im)
    for y in range(H):
        t = y / H
        if y < 420:
            c = (int(236 - 40 * t), int(206 - 50 * t), int(160 - 70 * t))
        else:
            c = (int(214 - 60 * t), int(170 - 60 * t), int(112 - 50 * t))
        d.line([(0, y), (W, y)], fill=c)
    d.ellipse((640, 70, 900, 330), fill=(245, 228, 196))
    for px, base, hgt in [(260, 520, 260), (520, 540, 200), (760, 535, 150)]:
        d.polygon([(px - hgt, base), (px, base - hgt), (px + hgt, base)], fill=(190, 140, 80))
        d.polygon([(px, base - hgt), (px + hgt, base), (px + hgt * 0.35, base)], fill=(150, 105, 60))
    for k in range(6):
        y0 = 540 + k * 40
        d.chord((-200 + k * 90, y0 - 60, 900 + k * 120, y0 + 140), 180, 360, fill=(int(205 - k * 10), int(160 - k * 9), int(100 - k * 7)))
    im = im.filter(ImageFilter.GaussianBlur(1.2))
    im.save(os.path.join(out, "wall_sand.jpg"), quality=88)
    print("tiles:", len(at.blocks), "pieces ->", out)


if __name__ == "__main__":
    main()
