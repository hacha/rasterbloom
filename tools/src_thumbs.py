#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 hacha
"""The sources' list's pictures (app.c list_band): every source as the host draws it a second in, its knobs at their
defaults, layer A alone (before the mix and the post pass), made small: each pixel the frames' byte (shade << 4 | hue),
its shade halfway from the mean of the place's to its brightest (thin lines kept), its hue the one most of the light
there has.

  ./build.sh --host && python3 tools/src_thumbs.py      writes app/src_thumbs.h (committed: the build needs no host)"""
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / "app" / "build" / "host" / "rasterbloom_host"
FB_W, FB_H = 160, 90
W, H = 38, 20                                        # app.c's TL_W, TL_H
WAIT_MS = 1000                                       # each source this long before it is taken


def src_count():                                     # the SRC_* before SRC_N in engine/rb.h
    text = (ROOT / "app" / "engine" / "rb.h").read_text()
    body = text[text.index("enum { SRC_TUNNEL"):text.index("SRC_N };")]
    return body.count("SRC_")


def small(raw):
    out = []
    for ty in range(H):
        y0, y1 = ty * FB_H // H, (ty + 1) * FB_H // H
        for tx in range(W):
            x0, x1 = tx * FB_W // W, (tx + 1) * FB_W // W
            sh, top, n, vote = 0, 0, 0, [0] * 16
            for y in range(y0, y1):
                for x in range(x0, x1):
                    v = raw[y * FB_W + x]
                    sh += v >> 4
                    top = max(top, v >> 4)
                    n += 1
                    vote[v & 15] += (v >> 4) + 1
            out.append(((sh + n * top + n) // (2 * n)) << 4 | max(range(16), key=lambda h: vote[h]))
    return out


def main():
    n = src_count()
    if not HOST.exists():
        sys.exit("no host build: ./build.sh --host first")
    with tempfile.TemporaryDirectory() as tmp:
        script = Path(tmp) / "thumbs.txt"
        lines = ["wait 2900"]
        for s in range(n):
            lines += [f"src {s}", f"wait {WAIT_MS}", f"rawdump {tmp}/s{s}.raw"]
        script.write_text("\n".join(lines) + "\n")
        subprocess.run([str(HOST), str(script), tmp], check=True, stdout=subprocess.DEVNULL)
        pics = [small((Path(tmp) / f"s{s}.raw").read_bytes()) for s in range(n)]
    out = ROOT / "app" / "src_thumbs.h"
    with open(out, "w") as f:
        f.write("/* SPDX-License-Identifier: GPL-3.0-only\n * Copyright (C) 2026 hacha\n *\n"
                f" * The sources' pictures for the list (by number, as SRC_*): each {W} x {H}, a byte a pixel as the\n"
                " * frames (shade << 4 | hue), layer A alone a second in, its knobs at their defaults. Made by\n"
                " * tools/src_thumbs.py: not by hand */\n")
        f.write(f"#define THUMB_N {n}u\n#define THUMB_W {W}u\n#define THUMB_H {H}u\n")
        f.write("static const uint8_t SRC_THUMB[THUMB_N][THUMB_W * THUMB_H] = {\n")
        for p in pics:
            v = [f"0x{b:02X}" for b in p]
            f.write("    {" + ",\n     ".join(", ".join(v[i:i + 19]) for i in range(0, len(v), 19)) + "},\n")
        f.write("};\n")
    print(f"{out.relative_to(ROOT)}: {n} sources, {W} x {H}")


if __name__ == "__main__":
    main()
