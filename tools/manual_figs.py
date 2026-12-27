#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 hacha
"""The manual's numbered figure of the panel (from RhinoTiger's tools/manual_figs.py):

  img/panel.svg   the FM-1's panel (fm1-base's web/fm1panel.js, its layout), each control numbered, the page buttons
                  coloured, the screen from screen-playing.png (5. Controls and lights)
  img/src-*.png   each source's shot cut to the picture, no panel (6. Picture sources); again: left as it is

The numbers alone, no words: one figure for both manuals, the table under it says what each is.
  ./build.sh --host, app/build/host/rasterbloom_host app/tests/docs.txt app/docs/img, then python3 tools/manual_figs.py"""
import base64
import io
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
IMG = ROOT / "app" / "docs" / "img"
HOT, PAGE = "#e5482e", "#d9a21b"                      # the manual's vermilion (a number), its mustard (a page's button)
FONT = "'Helvetica Neue', Helvetica, Arial, sans-serif"


def png64(name):
    """a screenshot, packed small (the shots are stored plain), as a data URL"""
    buf = io.BytesIO()
    Image.open(IMG / name).convert("RGB").quantize(64).save(buf, "PNG", optimize=True)
    return "data:image/png;base64," + base64.b64encode(buf.getvalue()).decode()


def badge(x, y, n, r=16):
    return (f'<circle cx="{x}" cy="{y}" r="{r}" fill="{HOT}" stroke="#fff" stroke-width="2"/>'
            f'<text x="{x}" y="{y + r * 0.38:.1f}" text-anchor="middle" font-family="{FONT}" font-size="{r * 1.1:.0f}" '
            f'font-weight="700" fill="#fff">{n}</text>')


def lead(x0, y0, x1, y1):
    """a leader from a number to the thing: a line and a dot at the thing"""
    return (f'<line x1="{x0}" y1="{y0}" x2="{x1}" y2="{y1}" stroke="{HOT}" stroke-width="2"/>'
            f'<circle cx="{x1}" cy="{y1}" r="3.5" fill="{HOT}"/>')


def panel():
    BODY, TRAY, KEY_W, KEY_B, KNOB, BTNC, LABEL = "#3a3d42", "#26282c", "#d9dadc", "#c9cacd", "#1f2124", "#2e3135", "#e8e8ea"
    o = []

    def text(x, y, s, size, fill=LABEL):
        o.append(f'<text x="{x}" y="{y}" text-anchor="middle" font-family="{FONT}" font-size="{size}" font-weight="600" '
                 f'fill="{fill}" letter-spacing=".05em">{s}</text>')

    def knob(x, y, r, label):
        o.append(f'<circle cx="{x}" cy="{y}" r="{r + 5}" fill="{TRAY}"/>'
                 f'<circle cx="{x}" cy="{y}" r="{r}" fill="{KNOB}" stroke="#44474c" stroke-width="2"/>'
                 f'<line x1="{x}" y1="{y - r + 5}" x2="{x}" y2="{y - r + 15}" stroke="{LABEL}" stroke-width="3" '
                 f'stroke-linecap="round"/>')
        text(x, y - r - 12, label, 17)

    def button(x, y, w, h, label, page=False, two=None):
        fill, ink = (PAGE, "#2a1d00") if page else (BTNC, LABEL)
        o.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="9" fill="{fill}" stroke="#4a4d52" stroke-width="1.5"/>')
        if two:
            text(x + w / 2, y + h / 2 - 1, label, 12, ink)
            text(x + w / 2, y + h / 2 + 12, two, 12, ink)
        else:
            text(x + w / 2, y + h / 2 + 5, label, 15, ink)

    o.append(f'<rect x="4" y="4" width="992" height="632" rx="44" fill="{BODY}"/>')
    knob(105, 100, 24, "MASTER")
    knob(215, 100, 24, "SELECT")
    knob(105, 205, 24, "PRESETS")
    knob(215, 205, 24, "ALGORITHM")
    for i in range(4):
        knob(610 + i * 104, 100, 22, f"K{i + 1}")
    o.append(f'<rect x="58" y="258" width="210" height="58" rx="14" fill="{TRAY}"/>')
    button(72, 268, 82, 38, "OCT−")
    button(170, 268, 82, 38, "OCT+")
    o.append('<rect x="300" y="44" width="236" height="236" rx="26" fill="#111214"/>'
             f'<image x="306" y="50" width="224" height="224" href="{png64("screen-playing.png")}" '
             'style="image-rendering: pixelated"/>')
    o.append(f'<rect x="568" y="160" width="400" height="140" rx="18" fill="{TRAY}"/>')
    pages = {"FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "ARP", "SEQ", "REC"}
    for i, b in enumerate(["FX", "SEL", "ENV", "LFO", "EDIT", "GLO"]):
        button(582 + i * 63, 174, 54, 48, b, b in pages)
    for i, b in enumerate(["HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC"]):
        button(582 + i * 63, 236, 54, 48, b, b in pages, "STOP" if b == "PLAY" else None)
    x0, y0, w, h = 36, 340, 928, 270                  # the keys: 16 white, 11 black over them
    o.append(f'<rect x="{x0}" y="{y0}" width="{w}" height="{h}" rx="18" fill="{TRAY}"/>')
    pitch = (w - 24) / 16
    kw = pitch * 0.78
    for a in [0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14]:
        o.append(f'<rect x="{x0 + 12 + (a + 1) * pitch - kw / 2:.1f}" y="{y0 + h * 0.06:.1f}" width="{kw:.1f}" '
                 f'height="{h * 0.33:.1f}" rx="{kw / 2:.1f}" fill="{KEY_B}"/>')
    for i in range(16):
        o.append(f'<rect x="{x0 + 12 + i * pitch + (pitch - kw) / 2:.1f}" y="{y0 + h * 0.43:.1f}" width="{kw:.1f}" '
                 f'height="{h * 0.52:.1f}" rx="{kw / 2:.1f}" fill="{KEY_W}"/>')

    # the numbers, in the order of the manual's list
    o.append(badge(46, 100, 1))                        # MASTER
    o.append(badge(266, 100, 2))                       # SELECT
    o.append(badge(46, 205, 3))                        # PRESETS
    o.append(badge(266, 205, 4))                       # ALGORITHM
    o.append(badge(34, 287, 5))                        # OCT− OCT+
    o.append(badge(300, 44, 6))                        # the screen
    o.append(f'<line x1="588" y1="140" x2="944" y2="140" stroke="{HOT}" stroke-width="2"/>')
    o.append(badge(766, 140, 7))                       # K1-K4
    o.append(badge(552, 229, 8))                       # the pages' buttons
    for n, i in ((9, 1), (10, 4)):                     # SAVE, PLAY
        o.append(badge(582 + i * 63 + 27, 320, n))
    o.append(badge(20, 400, 11))                       # the black keys
    o.append(badge(20, 526, 12))                       # the white keys
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1000 640" width="1000" height="640">'
            + "".join(o) + "</svg>\n")


def sources():
    """the sources' shots (docs.txt: the whole screen) cut to the picture above the panel, 240 x 135"""
    for p in sorted(IMG.glob("src-*.png")):
        im = Image.open(p)
        if im.size != (240, 135):
            im.convert("RGB").crop((0, 0, 240, 135)).save(p, optimize=True)


if __name__ == "__main__":
    (IMG / "panel.svg").write_text(panel())
    sources()
    print("panel.svg in", IMG)
