/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 hacha */
/* Rasterbloom's engine: the picture, 160 x 90 (16:9; the USB camera gets it doubled, 320 x 180), one byte a pixel,
 * index = shade << 4 | hue (16 shades from black, 16 hues: the palette, app.c, makes them colours).
 *
 * A frame (app.c drives it, the work split between the two cores by rows or columns):
 *   rb_prepare(f, out, prev)   once, on the first core: the frame's settings, layer A's source; out the buffer to fill,
 *                              prev the last frame (feedback)
 *   rb_gen(a, b, part, n)      the source into its buffer: units a .. b-1 with unit % n == part (a unit is a row, or a
 *                              column for the sources that draw by columns: rb_units() of them, rb_round() a round)
 *   rb_layer_b()               then, if it gives 1, layer B's source: rb_gen again (rb_units, rb_round: B's), then
 *                              rb_mix(a, b, part, n) over the rows (A and B together, as f->blend says)
 *   rb_post(a, b, part, n)     then rows of out from that and prev: mirror, mosaic, punch, glitch, feedback
 * Each pass's rounds all done (both cores) before the next one's start. */
#pragma once
#include <stdint.h>

#define FB_W 160u
#define FB_H 90u
#define FB_N (FB_W * FB_H)

enum { SRC_TUNNEL, SRC_PLASMA, SRC_TERRAIN, SRC_SOLID, SRC_GRID, SRC_WAVES, SRC_SHARDS, SRC_GATES, SRC_TILES,
       SRC_CITY, SRC_STARS, SRC_CONTOUR, SRC_CELLS, SRC_CRYSTAL, SRC_WIRE, SRC_ROAD, SRC_SEA, SRC_CHECKER, SRC_PILLARS,
       SRC_DOTS, SRC_KNOT, SRC_BLOB, SRC_CUBES, SRC_HELIX, SRC_BARS, SRC_SCOPE, SRC_PULSE, SRC_LASER, SRC_SPIRAL,
       SRC_MANDALA, SRC_BLOCKS, SRC_CONFETTI, SRC_DEBRIS, SRC_RIBBON, SRC_SLABS, SRC_RASTER, SRC_N };   /* (new ones at the end: the scenes keep them by number) */
extern const char *const SRC_NAME[SRC_N];
extern const char *const SRC_KNOB[SRC_N][4];   /* the source's four knobs */
typedef struct {                         /* a source's knob that counts a few steps (SP * n / 128: the step) */
    uint8_t n, first;                    /* how many; the first one's count (names: none) */
    const char *const *name;             /* each one's name, or 0: counts */
} rb_steps_t;
const rb_steps_t *rb_steps(uint32_t src, uint32_t k);   /* source src's knob k (0..3): its steps, or 0 (all values) */
extern const uint8_t SRC_ORDER[SRC_N];       /* the order the knobs go through them: by kind (spaces, patterns,
                                              * objects, shapes: the manual's 6), whatever their numbers */

/* how layer B acts on A (its amount: how much; 0, not at all): the brighter wins; added; their difference; A's dark
 * parts show B; B's dark parts darken A; A pushed about by B's brightness; A's hues turned by it */
enum { BL_LIGHTEN, BL_ADD, BL_DIFF, BL_KEY, BL_OVER, BL_MASK, BL_WARP, BL_TINT, BL_N };   /* (the scenes keep them by
                                 * number) */

typedef struct {
    uint32_t src;
    uint32_t frame;              /* counts frames (dither, glitch) */
    float dt;                    /* the picture's time since the last frame, seconds (SPEED scales it; 0: frozen;
                                  * under 0: backwards) */
    uint8_t sp[4];               /* the source's knobs, 0..127 */
    uint8_t fb_amt;              /* feedback: 0 off; more, longer trails */
    uint8_t fb_zoom, fb_rot;     /* 64: still; under / over: out / in, one way / the other */
    uint8_t fb_hue;              /* 64: still; the trails' hue walks either way */
    uint8_t mirror;              /* 0 off, 1 left to right, 2 top to bottom, 3 both */
    uint8_t mosaic;              /* 0 off; more, bigger blocks */
    uint8_t glitch;              /* 0 off; more, more rows torn sideways */
    uint8_t ripple;              /* 0 off; more, the rows bent further sideways by a slow wave */
    uint8_t tile;                /* 0 off; 1..3: the picture 2, 3, 4 times across and down */
    uint8_t edge;                /* 0 off; more, the outlines alone */
    uint8_t polar;               /* 64 off; over, the picture further round a ring, its foot in the middle; under, its
                                  * top (inside out) */
    uint8_t punch;               /* 0 off; the picture zoomed in (an envelope's hit) */
    uint32_t src_b;              /* layer B's source; SRC_N: none */
    uint8_t sp_b[4];             /* its knobs */
    uint8_t blend, mix;          /* how B acts on A (BL_*), how much: 0, A alone (B not drawn) */
    uint8_t floor;               /* the shades taken as black (0..15): B's (KEY: A's, its holes; OVER: B's, its) */
    uint8_t angle, spread;       /* WARP: its push turned (0..127 a turn); TINT: how far B turns the hues (63: twice
                                  * its brightness) */
    uint8_t band;                /* KEY, OVER: how many shades from FLOOR B shows in (KEY: A's down from it, its
                                  * holes; OVER: B's up from it; 0: all of them) */
    uint8_t hue_b;               /* B's hues turned, 0..15 */
    uint8_t split;               /* 1: hues 0..11 A's, 12..15 B's (B's own palette: rb_mix narrows them; the trails
                                  * keep to their layer's) */
    int8_t shake_x, shake_y;     /* the picture moved (pixels, round the edges: the SHAKE key) */
} rb_frame_t;

extern uint8_t rb_genbuf[FB_N];
#define RB_SPLIT_A 12u                       /* split: hues 0..11 A's, 12..15 B's */
extern const uint8_t RB_SPLIT_HUE[16];       /* split: a hue as drawn -> its colour in its layer's palette */
extern const uint8_t RB_SPLIT_OF_A[16];      /* split: A's hue -> as drawn */

void rb_init(void);                                       /* the tables (app_init) */
void rb_prepare(const rb_frame_t *f, uint8_t *out, const uint8_t *prev);
uint32_t rb_units(void);
uint32_t rb_round(void);
void rb_gen(uint32_t a, uint32_t b, uint32_t part, uint32_t n);
int rb_layer_b(void);
void rb_mix(uint32_t a, uint32_t b, uint32_t part, uint32_t n);
void rb_peek(uint32_t layer, uint8_t *out, uint32_t w, uint32_t h);   /* a layer as drawn (after its rb_gen, before
                                 * rb_mix), w x h, its hues as the mix takes them (0: A, 1: B) */
const uint8_t *rb_hue_map(uint32_t layer);   /* those hues: a layer's hue -> as drawn (B's turned; split) */
void rb_post(uint32_t a, uint32_t b, uint32_t part, uint32_t n);

/* the JPEG (engine/jpeg.c: Synthesthetic's encoder, in rows): the frame doubled to 320 x 180, a restart marker
 * between MCU rows so the two cores can each take rows. rb_jpeg_lut between frames only (both cores read it) */
#define RB_JPEG_ROWS ((FB_H * 2u + 15u) / 16u)
void rb_jpeg_lut(const uint8_t (*rgb)[3]);
int32_t rb_jpeg_head(const uint8_t *fb, uint32_t quality, uint8_t *out, uint32_t cap);   /* -> bytes, -1 over */
int32_t rb_jpeg_row(uint32_t enc, uint32_t row, uint8_t *out, uint32_t cap);           /* encoder 0 / 1 (a core
                                                                                         * each) -> bytes, -1 over */
