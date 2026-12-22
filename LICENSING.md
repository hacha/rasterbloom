# Licensing

Rasterbloom is GPL-3.0-only (LICENSE).

- `base/`: fm1-base (MPL-2.0) and felucca-bsp, a git submodule; their files keep their own notices.
- `app/app.h` and the build scripts come from fm1-base's template and AMB-1 (MPL-2.0) and keep their notices.
- `app/bench/vjpeg.c`, `app/bench/vjpeg_tables.h`: copied from Synthesthetic
  (https://github.com/michaeljsmalley/synthesthetic, GPL-3.0-only), by the Synthesthetic contributors; the tables are
  ITU-T T.81 Annex K as reproduced in stb_image_write.h v1.16 (public domain).
- Everything else: GPL-3.0-only, Copyright (C) 2026 hacha.
