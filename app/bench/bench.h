/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 hacha */
/* Rasterbloom's bench: picture kernels that draw into an 8-bit index buffer (16 shades x 16 hues: index = shade << 4 |
 * hue), at a square internal resolution, for the app to time, scale up and send to the screen. A frame can be split
 * into parts (rows, or columns for the terrain) so the second core draws one of them. Compiled at -O2 (fm1.toml o2). */
#pragma once
#include <stdint.h>

enum { K_BASE, K_TUNNEL, K_VOXEL, K_POLY, K_MARCH_F, K_MARCH_Q, K_N };
extern const char *const KERN_NAME[K_N];

#define BENCH_MAXW 120u                     /* the largest internal resolution: 120 x 120 */

extern uint8_t bench_idx[BENCH_MAXW * BENCH_MAXW];   /* the picture: W x W indices, row by row */

void bench_init(void);                      /* once: the terrain's map, the torus's mesh (the pool's buffers) */
void bench_setup(uint32_t k, uint32_t w);   /* kernel k at w x w (80 or 120): its tables; before the first frame */
void bench_prepare(uint32_t t);             /* frame t's shared state (the mesh turned and projected): core 0, first */
/* the lines a .. b-1 of the frame bench_prepare set up (rows; columns for the terrain), those whose number % n is part:
 * either core. Two cores take the lines in turn, so their shares cost the same (the second core's job must come back
 * within 8 ms of the first core's wait) */
void bench_part(uint32_t a, uint32_t b, uint32_t part, uint32_t n);
uint32_t bench_round(void);                 /* lines a round (a pair of jobs): W, or fewer for the heavy kernels */
uint32_t bench_sum(void);                   /* a checksum of the picture (host and device compared) */

/* the arithmetic alone, ns per operation (loops of 65536): float multiply-add, int multiply-add, float divide, int
 * divide, fm_sqrtf, an integer square root */
enum { M_FMAC, M_IMAC, M_FDIV, M_IDIV, M_FSQRT, M_ISQRT, M_N };
extern const char *const MICRO_NAME[M_N];
uint32_t bench_micro(uint32_t m, uint32_t (*ticks)(void));   /* -> ticks (24 a microsecond) for 65536 operations */

/* the picture as the USB video would send it (bench/jpeg.c, Synthesthetic's vjpeg): 320 x 240 JPEG, the W x W
 * picture doubled in the middle; -> bytes, -1 when over cap. yield (or 0): called once a row of 16 output rows */
void bench_jpeg_lut(const uint8_t (*rgb)[3]);   /* the palette's 256 colours, once */
int32_t bench_jpeg(uint32_t w, uint32_t quality, uint8_t *out, uint32_t cap, void (*yield)(void));
