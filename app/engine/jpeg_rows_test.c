/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 hacha */
/* Host check of the encoder in rows (vjpeg_head / vjpeg_row2, restart markers): a 160 x 90 palette frame encoded
 * whole (vjpeg_encode) and in rows, even rows by one encoder and odd by another as the two cores do; both files
 * written, to be decoded and compared pixel for pixel (engine/jpeg_rows_test.sh).
 *   cc -O2 -I. engine/jpeg_rows_test.c -o /tmp/t && /tmp/t whole.jpg rows.jpg */
#include <stdio.h>
#include <math.h>
#include "vjpeg.c"

#define W 160u
#define H 90u
static uint8_t px[W * H], out[65536], tmp[16384];
static vjpeg_ycc_t lut[256];
static vjpeg_t e2[2];

int main(int argc, char **argv)
{
    uint8_t rgb[256][3];
    uint32_t i, x, y, rows, r;
    int32_t n, pos;
    vjpeg_src_t s = {0};
    FILE *f;
    if (argc < 3)
        return 2;
    for (i = 0; i < 256u; i++) {
        rgb[i][0] = (uint8_t)(i * 37u);
        rgb[i][1] = (uint8_t)(i * 91u + 13u);
        rgb[i][2] = (uint8_t)(255u - i);
    }
    vjpeg_lut_from_rgb((const uint8_t (*)[3])rgb, lut, 256);
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
            px[y * W + x] = (uint8_t)(((x * x + y * 7u) >> 3) ^ (y * 3u) ^ (uint32_t)(64.0 * sin(x * 0.11)));
    s.px = px; s.lut = lut; s.w = W; s.h = H; s.pitch = W; s.zoom = 2;
    n = vjpeg_encode(&s, 75, out, sizeof out);
    f = fopen(argv[1], "wb"); fwrite(out, 1, (size_t)n, f); fclose(f);
    printf("whole %d B\n", (int)n);
    pos = vjpeg_head(&e2[0], &s, 75, out, sizeof out);
    for (i = 0; i < 2u; i++)
        for (x = 0; x < 64u; x++)
            e2[1].qt[i][x] = e2[0].qt[i][x], e2[1].recip[i][x] = e2[0].recip[i][x];
    rows = (H * 2u + 15u) / 16u;
    for (r = 0; r < rows; r++) {
        n = vjpeg_row2(&e2[r & 1u], &s, r, tmp, sizeof tmp);
        for (i = 0; i < (uint32_t)n; i++)
            out[pos++] = tmp[i];
        if (r + 1u < rows) {
            out[pos++] = 0xFF;
            out[pos++] = (uint8_t)(0xD0u + (r & 7u));
        }
    }
    out[pos++] = 0xFF;
    out[pos++] = 0xD9;
    f = fopen(argv[2], "wb"); fwrite(out, 1, (size_t)pos, f); fclose(f);
    printf("rows %d B (%u rows)\n", (int)pos, rows);
    return 0;
}
