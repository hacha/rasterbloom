/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 hacha */
/* The bench's JPEG: Synthesthetic's encoder (vjpeg.c, its own unit here at -O2) on the bench's picture, as the USB
 * video would send it: 320 x 240, the picture doubled (zoom 2) in the middle, black around. */
#include <stdint.h>
#include "bench.h"
#include "vjpeg.c"

static vjpeg_ycc_t jlut[256];

void bench_jpeg_lut(const uint8_t (*rgb)[3]) { vjpeg_lut_from_rgb(rgb, jlut, 256); }

int32_t bench_jpeg(uint32_t w, uint32_t quality, uint8_t *out, uint32_t cap, void (*yield)(void))
{
    vjpeg_src_t s;
    s.px = bench_idx;
    s.lut = jlut;
    s.w = s.h = s.pitch = w;
    s.zoom = 2;
    s.yield = yield;
    s.ow = 320;
    s.oh = 240;
    s.ox = (320u - 2u * w) / 2u;
    s.oy = (240u - 2u * w) / 2u;
    return vjpeg_encode(&s, quality, out, cap);
}
