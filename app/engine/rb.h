/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 hacha */
/* Rasterbloom's engine: the picture, 160 x 90 (16:9; the USB camera gets it doubled, 320 x 180), one byte a pixel,
 * index = shade << 4 | hue (16 shades from black, 16 hues: the palette, app.c, makes them colours).
 *
 * A frame (app.c drives it, the work split between the two cores by rows or columns):
 *   rb_prepare(f, out, prev)   once, on the first core: the frame's settings; out the buffer to fill, prev the last
 *                              frame (feedback)
 *   rb_gen(a, b, part, n)      the source into rb_genbuf: units a .. b-1 with unit % n == part (a unit is a row, or a
 *                              column for the sources that draw by columns: rb_units() of them, rb_round() a round)
 *   rb_post(a, b, part, n)     then rows of out from rb_genbuf and prev: mirror, mosaic, punch, glitch, feedback
 * rb_gen's rounds all done (both cores) before rb_post's start. */
#pragma once
#include <stdint.h>

#define FB_W 160u
#define FB_H 90u
#define FB_N (FB_W * FB_H)

enum { SRC_TUNNEL, SRC_PLASMA, SRC_TERRAIN, SRC_SOLID, SRC_GRID, SRC_WAVES, SRC_N };   /* (new ones at the end: the scenes
                                                                                * keep them by number) */
extern const char *const SRC_NAME[SRC_N];
extern const char *const SRC_KNOB[SRC_N][4];   /* the source's four knobs */

typedef struct {
    uint32_t src;
    uint32_t frame;              /* counts frames (dither, glitch) */
    float dt;                    /* the picture's time since the last frame, seconds (SPEED scales it; 0: frozen) */
    uint8_t sp[4];               /* the source's knobs, 0..127 */
    uint8_t fb_amt;              /* feedback: 0 off; more, longer trails */
    uint8_t fb_zoom, fb_rot;     /* 64: still; under / over: out / in, one way / the other */
    uint8_t fb_hue;              /* 64: still; the trails' hue walks either way */
    uint8_t mirror;              /* 0 off, 1 left to right, 2 top to bottom, 3 both */
    uint8_t mosaic;              /* 0 off; more, bigger blocks */
    uint8_t glitch;              /* 0 off; more, more rows torn sideways */
    uint8_t punch;               /* 0 off; the picture zoomed in (an envelope's hit) */
} rb_frame_t;

extern uint8_t rb_genbuf[FB_N];

void rb_init(void);                                       /* the tables (app_init) */
void rb_prepare(const rb_frame_t *f, uint8_t *out, const uint8_t *prev);
uint32_t rb_units(void);
uint32_t rb_round(void);
void rb_gen(uint32_t a, uint32_t b, uint32_t part, uint32_t n);
void rb_post(uint32_t a, uint32_t b, uint32_t part, uint32_t n);

/* the JPEG (engine/jpeg.c: Synthesthetic's encoder, in rows): the frame doubled to 320 x 180, a restart marker
 * between MCU rows so the two cores can each take rows. rb_jpeg_lut between frames only (both cores read it) */
#define RB_JPEG_ROWS ((FB_H * 2u + 15u) / 16u)
void rb_jpeg_lut(const uint8_t (*rgb)[3]);
int32_t rb_jpeg_head(const uint8_t *fb, uint32_t quality, uint8_t *out, uint32_t cap);   /* -> bytes, -1 over */
int32_t rb_jpeg_row(uint32_t enc, uint32_t row, uint8_t *out, uint32_t cap);           /* encoder 0 / 1 (a core
                                                                                         * each) -> bytes, -1 over */
