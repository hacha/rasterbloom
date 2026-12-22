/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 hacha */
/* The picture as a JPEG (rb.h): Synthesthetic's encoder (vjpeg.c, its own unit here at -O2), the frame in rows, one
 * encoder a core. */
#include <stdint.h>
#include "rb.h"
#include "vjpeg.c"

static vjpeg_ycc_t jlut[256];
static vjpeg_t enc[2];
static vjpeg_src_t jsrc;

void rb_jpeg_lut(const uint8_t (*rgb)[3]) { vjpeg_lut_from_rgb(rgb, jlut, 256); }

int32_t rb_jpeg_head(const uint8_t *fb, uint32_t quality, uint8_t *out, uint32_t cap)
{
    uint32_t t, i;
    int32_t n;
    jsrc.px = fb;
    jsrc.lut = jlut;
    jsrc.w = FB_W;
    jsrc.h = FB_H;
    jsrc.pitch = FB_W;
    jsrc.zoom = 2;
    jsrc.yield = 0;
    jsrc.ow = jsrc.oh = jsrc.ox = jsrc.oy = 0;
    n = vjpeg_head(&enc[0], &jsrc, quality, out, cap);
    for (t = 0; t < 2u; t++)                 /* the second core's encoder: the same tables */
        for (i = 0; i < 64u; i++) {
            enc[1].qt[t][i] = enc[0].qt[t][i];
            enc[1].recip[t][i] = enc[0].recip[t][i];
        }
    return n;
}

int32_t rb_jpeg_row(uint32_t e, uint32_t row, uint8_t *out, uint32_t cap)
{
    return vjpeg_row2(&enc[e & 1u], &jsrc, row, out, cap);
}
