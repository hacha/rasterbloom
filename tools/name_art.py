#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 hacha
"""The name for the start's last steps (app.c intro_name): RASTER and BLOOM a little apart, bigger than FONT_L
(the same face, fm1-base's Barlow Semi Condensed Bold, at PX), each pixel's coverage 0..15, two a byte (the left
one high), only its lit box.

  python3 tools/name_art.py      writes app/name_art.h (committed: the build needs no PIL)"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
FACE = ROOT / "base" / "assets" / "fonts" / "BarlowSemiCondensed-Bold.ttf"
PX = 36                                              # FONT_L is 31: the most that leaves the screen a margin
GAP = 5                                              # RASTER .. BLOOM: this much more than the letters' own room
WORDS = ("RASTER", "BLOOM")


def main():
    font = ImageFont.truetype(str(FACE), PX)
    im = Image.new("L", (PX * 12, PX * 2), 0)
    d = ImageDraw.Draw(im)
    d.text((PX // 2, PX // 2), WORDS[0], font=font, fill=255)
    d.text((PX // 2 + font.getlength(WORDS[0]) + GAP, PX // 2), WORDS[1], font=font, fill=255)
    im = im.crop(im.getbbox())
    w, h = im.size
    px = im.load()
    rows = []
    for y in range(h):
        a = [(px[x, y] * 15 + 127) // 255 for x in range(w)] + [0]
        v = [f"0x{a[x] << 4 | a[x + 1]:02X}" for x in range(0, w, 2)]
        rows.append(",\n     ".join(", ".join(v[i:i + 16]) for i in range(0, len(v), 16)))
    out = ROOT / "app" / "name_art.h"
    with open(out, "w") as f:
        f.write("/* SPDX-License-Identifier: GPL-3.0-only\n * Copyright (C) 2026 hacha\n *\n"
                f" * The name, {PX} px Barlow Semi Condensed Bold (SIL OFL 1.1, fm1-base's assets/fonts), RASTER and BLOOM\n"
                f" * {GAP} px further apart: each pixel's coverage 0..15, two a byte, the left one high. Made by\n"
                " * tools/name_art.py: not by hand */\n")
        f.write(f"#define NAME_ART_W {w}u\n#define NAME_ART_H {h}u\n")
        f.write(f"static const uint8_t NAME_ART[NAME_ART_H][(NAME_ART_W + 1u) / 2u] = {{\n")
        for r in rows:
            f.write(f"    {{{r}}},\n")
        f.write("};\n")
    print(f"{out.relative_to(ROOT)}: {w} x {h}, {h * ((w + 1) // 2)} bytes")


if __name__ == "__main__":
    main()
