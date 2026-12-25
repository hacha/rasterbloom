#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 hacha
# Rasterbloom's manuals as HTML to read on this computer (not the site): app/build/manual/, dark, wide, no site links
set -e
cd "$(dirname "$0")/.."
out=app/build/manual
rm -rf "$out"
mkdir -p "$out"
cp -R app/docs/img "$out/"
for lang in ja en; do
    src=app/docs/MANUAL.md
    dst=$out/MANUAL.html
    if [ $lang = ja ]; then
        src=app/docs/MANUAL.ja.md
        dst=$out/MANUAL.ja.html
    fi
    python3 base/tools/manual_html.py "$src" "$dst" --name RASTERBLOOM >/dev/null
    python3 - "$dst" <<'EOF'
import re, sys
p = sys.argv[1]
s = open(p).read()
s = re.sub(r'<header class="site">.*?</header>\n?', '', s, flags=re.S)
dark = """
:root { --paper: #111318; --sheet: #1c1f27; --rule: #2f3440; --ink: #e4e6eb; --muted: #9aa0ad;
  --hot: #ff9a3c; --hot-t: #3b2a1a; --cool: #d9a21b; --cool-t: #3a3015; --hot-ink: #ffab5c; color-scheme: dark; }
main, .page > .site { max-width: min(100%, 76rem); }
p, li { max-width: 80ch; }
"""
s = s.replace("</style>", dark + "</style>", 1)
open(p, "w").write(s)
EOF
done
echo "$PWD/$out/MANUAL.ja.html"
