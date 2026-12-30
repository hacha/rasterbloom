/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 hacha */
/* Rasterbloom's sources, the layers and the post pass (rb.h). The sources draw into rb_genbuf (layer B into its own
 * buffer, then the two mixed there); the post pass reads that through a column map and a row map (mirror, mosaic and
 * the punch's zoom, the tiles are each one axis at a time), tears and bends rows sideways (glitch, ripple), may wrap
 * the picture round a ring and keep its outlines (polar, edge: a row at a time through a line), and lays the result
 * over the last frame,
 * warped and fading (feedback): the brighter of the two wins, so trails stay behind what moves. Float for the frame's set-up (the FPU, single precision: fastmath.h), integers per
 * pixel; no 64-bit products (base/bsp/docs/CPU.md), no libc (the device has none). */
#include <stdint.h>
#include "plat.h"
#include "fastmath.h"
#include "rb.h"

const char *const SRC_NAME[SRC_N] = {"TUNNEL", "PLASMA", "TERRAIN", "SOLID", "GRID", "WAVES", "SHARDS", "GATES",
                                     "TILES", "CITY", "STARS", "CONTOUR", "CELLS", "CRYSTAL", "WIRE", "ROAD", "SEA",
                                     "CHECKER", "PILLARS", "DOTS", "KNOT", "BLOB", "CUBES", "HELIX", "BARS", "SCOPE",
                                     "PULSE", "LASER", "SPIRAL", "MANDALA", "BLOCKS", "CONFETTI", "DEBRIS",
                                     "RIBBON", "SLABS", "RASTER"};
const char *const SRC_KNOB[SRC_N][4] = {
    {"SPEED", "TWIST", "DENSITY", "PATTERN"},
    {"SPEED", "SCALE", "WARP", "BANDS"},
    {"SPEED", "HEIGHT", "TURN", "HAZE"},
    {"SPIN", "SIZE", "WOBBLE", "TILT"},
    {"SPEED", "TURN", "DENSITY", "HEIGHT"},
    {"SPEED", "ACROSS", "DOWN", "BEND"},
    {"SPEED", "SPREAD", "COUNT", "SIZE"},
    {"SPEED", "TWIST", "GAP", "FORM"},
    {"SPEED", "SCALE", "FLIP", "FORM"},
    {"SPEED", "HEIGHT", "TURN", "DENSITY"},
    {"SPEED", "TWIST", "COUNT", "STREAK"},
    {"SPEED", "SCALE", "LINES", "WIDTH"},     /* CONTOUR */
    {"SPEED", "SIZE", "GAP", "SCATTER"},      /* CELLS */
    {"SPIN", "SIZE", "SPIKE", "FORM"},
    {"SPIN", "SIZE", "COPIES", "FORM"},
    {"SPEED", "CURVE", "WIDTH", "LANES"},     /* ROAD */
    {"SPEED", "SCALE", "GLOW", "HEIGHT"},     /* SEA */
    {"SPEED", "SCALE", "TURN", "WARP"},       /* CHECKER */
    {"SPEED", "GAP", "HEIGHT", "SWAY"},       /* PILLARS */
    {"SPEED", "SCALE", "WAVE", "FORM"},       /* DOTS */
    {"SPIN", "SIZE", "THICK", "FORM"},        /* KNOT */
    {"SPIN", "SIZE", "BUMPS", "LOBES"},       /* BLOB */
    {"SPIN", "SIZE", "COUNT", "BREATH"},      /* CUBES */
    {"SPIN", "SIZE", "TURNS", "STRANDS"},     /* HELIX */
    {"SPEED", "GAP", "COUNT", "FORM"},        /* BARS */
    {"SPEED", "RATIO", "WIDTH", "FORM"},      /* SCOPE */
    {"SPEED", "WIDTH", "GAP", "FORM"},        /* PULSE */
    {"SPEED", "SPREAD", "COUNT", "FORM"},     /* LASER */
    {"SPEED", "ARMS", "WIDTH", "CURL"},       /* SPIRAL */
    {"SPIN", "SIZE", "LAYERS", "POINTS"},     /* MANDALA */
    {"SPEED", "SCALE", "AMOUNT", "FORM"},     /* BLOCKS */
    {"SPEED", "SIZE", "COUNT", "FORM"},       /* CONFETTI */
    {"SPEED", "COUNT", "SIZE", "FORM"},       /* DEBRIS */
    {"SPEED", "TWIST", "WIDTH", "COUNT"},     /* RIBBON */
    {"SPEED", "SIZE", "SPREAD", "WAVE"},      /* SLABS */
    {"SPEED", "COUNT", "WIDTH", "BEND"},      /* RASTER */
};
/* the knobs that count a few steps, each read as SP * n / 128 (their sources': the same) */
static const char *const ST_PATTERN[] = {"CHECKS", "RINGS", "SPOKES", "WEAVE"};
static const char *const ST_SIDES[] = {"TRIANGLE", "SQUARE", "HEXAGON", "OCTAGON"};
static const char *const ST_DOTS[] = {"CIRCLE", "SQUARE", "DIAMOND", "LINE"};
static const char *const ST_FACES[] = {"4 FACES", "6 FACES", "8 FACES", "12 FACES", "20 FACES"};
static const char *const ST_KNOT[] = {"KNOT 1", "KNOT 2", "KNOT 3", "KNOT 4"};
static const char *const ST_BARS[] = {"RISE", "MIDDLE", "SIDEWAYS", "BLOCKS"};
static const char *const ST_RATIO[] = {"1:1", "1:2", "2:3", "3:4", "2:5", "3:5", "4:5", "5:6"};
static const char *const ST_SCOPE[] = {"CROSS", "PETALS", "LOOPS", "WAVE"};
static const char *const ST_PULSE[] = {"CIRCLE", "TRIANGLE", "SQUARE", "HEXAGON"};
static const char *const ST_LASER[] = {"BELOW", "CORNERS", "MIDDLE", "BOTH"};
static const char *const ST_BLOCKS[] = {"RANDOM", "SWEEP", "RINGS", "FALL"};
static const char *const ST_CONFETTI[] = {"SQUARE", "TRIANGLE", "STRIP", "MIX"};
static const char *const ST_DEBRIS[] = {"4 FACES", "6 FACES", "8 FACES", "MIX"};
static const struct {
    uint8_t src, k;
    rb_steps_t st;
} STEPS[] = {
    {SRC_TUNNEL, 2, {4, 1, 0}}, {SRC_TUNNEL, 3, {4, 0, ST_PATTERN}}, {SRC_PLASMA, 3, {8, 1, 0}},
    {SRC_GRID, 2, {8, 1, 0}}, {SRC_WAVES, 1, {16, 1, 0}}, {SRC_WAVES, 2, {16, 1, 0}},
    {SRC_GATES, 3, {4, 0, ST_SIDES}}, {SRC_TILES, 3, {3, 0, ST_SIDES}}, {SRC_CONTOUR, 2, {16, 3, 0}},
    {SRC_CRYSTAL, 3, {5, 0, ST_FACES}}, {SRC_WIRE, 2, {6, 1, 0}}, {SRC_WIRE, 3, {5, 0, ST_FACES}},
    {SRC_ROAD, 3, {4, 1, 0}}, {SRC_DOTS, 3, {4, 0, ST_DOTS}}, {SRC_KNOT, 3, {4, 0, ST_KNOT}},
    {SRC_CUBES, 2, {3, 2, 0}}, {SRC_HELIX, 3, {4, 1, 0}}, {SRC_BARS, 3, {4, 0, ST_BARS}},
    {SRC_SCOPE, 1, {8, 0, ST_RATIO}}, {SRC_SCOPE, 3, {4, 0, ST_SCOPE}}, {SRC_PULSE, 3, {4, 0, ST_PULSE}},
    {SRC_LASER, 2, {16, 1, 0}}, {SRC_LASER, 3, {4, 0, ST_LASER}}, {SRC_SPIRAL, 1, {8, 1, 0}},
    {SRC_MANDALA, 2, {6, 1, 0}}, {SRC_MANDALA, 3, {10, 3, 0}}, {SRC_BLOCKS, 3, {4, 0, ST_BLOCKS}},
    {SRC_CONFETTI, 3, {4, 0, ST_CONFETTI}}, {SRC_DEBRIS, 3, {4, 0, ST_DEBRIS}}, {SRC_RIBBON, 3, {4, 1, 0}}, {SRC_RASTER, 1, {12, 1, 0}},
};

const rb_steps_t *rb_steps(uint32_t src, uint32_t k)
{
    uint32_t i;
    for (i = 0; i < sizeof STEPS / sizeof STEPS[0]; i++)
        if (STEPS[i].src == src && STEPS[i].k == k)
            return &STEPS[i].st;
    return 0;
}

const uint8_t SRC_ORDER[SRC_N] = {
    SRC_TUNNEL, SRC_TERRAIN, SRC_GRID, SRC_GATES, SRC_CITY, SRC_STARS, SRC_ROAD, SRC_SEA,             /* spaces */
    SRC_PILLARS, SRC_SLABS, SRC_RIBBON, SRC_DEBRIS,                                                   /* (polygons) */
    SRC_PLASMA, SRC_WAVES, SRC_TILES, SRC_CONTOUR, SRC_CELLS, SRC_CHECKER, SRC_DOTS, SRC_RASTER,         /* patterns */
    SRC_SOLID, SRC_SHARDS, SRC_CRYSTAL, SRC_WIRE, SRC_KNOT, SRC_BLOB, SRC_CUBES, SRC_HELIX,           /* objects */
    SRC_BARS, SRC_SCOPE, SRC_PULSE, SRC_LASER, SRC_SPIRAL, SRC_MANDALA, SRC_BLOCKS, SRC_CONFETTI};    /* shapes */

uint8_t rb_genbuf[FB_N] PLAT_POOL;
static uint8_t genbuf_b[FB_N] PLAT_POOL;     /* layer B's; then A and B together (rb_mix) */

static rb_frame_t F;                         /* the frame's settings (rb_prepare's copy: both cores read it) */
static uint8_t *OUT;
static const uint8_t *PREV;
/* the layer being drawn (set before its rb_gen, which both cores run): its source's state (each source keeps one a
 * layer: the same source on both moves on its own), knobs and buffer */
static uint32_t LY, CUR;
static const uint8_t *SP;
static uint8_t *G;
static const uint8_t *POST_IN;               /* what the post pass reads: A's buffer, or A and B together */
static float DT;
static int8_t SINT[256];                     /* sin, 127 a unit, 256 a turn */

#define CX (FB_W / 2u)
#define CY (FB_H / 2u)

static inline float wrap(float v, float p)   /* into 0 .. p (the phases: no precision lost over hours) */
{
    while (v >= p)
        v -= p;
    while (v < 0.0f)
        v += p;
    return v;
}
#define TAU 6.2831853f

static inline uint32_t first_unit(uint32_t a, uint32_t part, uint32_t n) { return a + (part + n - a % n) % n; }
static inline uint32_t hash32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

static float atan2_approx(float y, float x)  /* to 1e-3 rad: for the tables */
{
    float ax = fm_fabsf(x), ay = fm_fabsf(y), a, s, r;
    if (ax < 1e-9f && ay < 1e-9f)
        return 0.0f;
    a = ax < ay ? ax / ay : ay / ax;
    s = a * a;
    r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
    if (ay > ax)
        r = 1.57079637f - r;
    if (x < 0.0f)
        r = 3.14159274f - r;
    return y < 0.0f ? -r : r;
}

/* ---------------------------------------------------------------- tunnel --- */
/* per pixel, from tables: its angle (256 a turn) and its depth (K / r); a texture of the two, moved along and turned */
static uint8_t tun_ang[FB_N] PLAT_POOL, tun_dep[FB_N] PLAT_POOL;
static uint8_t tun_shade[256];
typedef struct {
    float travel, turn;
    uint32_t u0, v0, um, vm, pat;
} tun_t;
static tun_t tu[2];

static void tunnel_init(void)
{
    uint32_t x, y, i;
    for (y = 0; y < FB_H; y++)
        for (x = 0; x < FB_W; x++) {
            float dx = (float)x + 0.5f - (float)CX, dy = (float)y + 0.5f - (float)CY;
            float r = fm_sqrtf(dx * dx + dy * dy), d = 1400.0f / (r + 0.5f);
            float a = atan2_approx(dy, dx) * (256.0f / 6.2831853f);
            tun_ang[y * FB_W + x] = (uint8_t)((int32_t)(a + 256.0f) & 255);
            tun_dep[y * FB_W + x] = (uint8_t)(d > 255.0f ? 255 : (int32_t)d);
        }
    for (i = 0; i < 256u; i++)               /* deeper, darker */
        tun_shade[i] = (uint8_t)(15u - (i * 14u >> 8));
}

static void tunnel_prepare(float dt)
{
    tun_t *T = &tu[LY];
    T->travel = wrap(T->travel + dt * (float)SP[0] * 3.0f, 256.0f);
    T->turn = wrap(T->turn + dt * ((float)SP[1] - 64.0f) * 2.0f, 256.0f);
    T->v0 = (uint32_t)(int32_t)T->travel & 255u;
    T->u0 = (uint32_t)(int32_t)T->turn & 255u;
    T->um = 1u + (uint32_t)SP[2] * 4u / 128u;   /* 1..4 repeats around, 1, 1, 2, 3 along */
    T->vm = T->um < 3u ? 1u : T->um - 1u;
    T->pat = SP[3] / 32u;                  /* 0 checks, 1 rings, 2 spokes, 3 weave */
}

static void tunnel_rows(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    const tun_t *T = &tu[LY];
    uint32_t y, i;
    for (y = first_unit(a, part, n); y < b; y += n)
        for (i = y * FB_W; i < (y + 1u) * FB_W; i++) {
            uint32_t d = tun_dep[i], u = (tun_ang[i] * T->um + T->u0) & 255u, v = (d * T->vm + T->v0) & 255u;
            uint32_t s = tun_shade[d], h, on;
            switch (T->pat) {
            case 0: on = (u ^ v) & 32u; h = (u >> 5) + (v >> 5); break;
            case 1: on = v & 32u; h = v >> 4; break;
            case 2: on = u & 32u; h = u >> 4; break;
            default: on = (u + (SINT[v] >> 2)) & 32u; h = (u ^ v) >> 4; break;
            }
            if (!on)
                s = s > 5u ? s - 5u : 0u;
            G[i] = (uint8_t)(s << 4 | (h & 15u));
        }
}

/* ---------------------------------------------------------------- plasma --- */
/* four sines over the picture (across, down, diagonal, rings from the middle), the sum banded into shades */
typedef struct {
    float ph[4];
    int32_t fx, fy, fz, fr, warp;            /* Q8 index steps */
    uint32_t p[4], bands;
} pla_t;
static pla_t pl[2];

static void plasma_prepare(float dt)
{
    pla_t *T = &pl[LY];
    float sp = (float)SP[0] * 0.8f, sc = 0.25f + (float)SP[1] * (2.5f / 127.0f);
    T->ph[0] = wrap(T->ph[0] + dt * sp * 1.0f, 256.0f);
    T->ph[1] = wrap(T->ph[1] + dt * sp * 1.37f, 256.0f);
    T->ph[2] = wrap(T->ph[2] - dt * sp * 0.71f, 256.0f);
    T->ph[3] = wrap(T->ph[3] + dt * sp * 1.93f, 256.0f);
    T->p[0] = (uint32_t)(int32_t)T->ph[0] & 255u;
    T->p[1] = (uint32_t)(int32_t)T->ph[1] & 255u;
    T->p[2] = (uint32_t)(int32_t)T->ph[2] & 255u;
    T->p[3] = (uint32_t)(int32_t)T->ph[3] & 255u;
    T->fx = (int32_t)(sc * 4.0f * 256.0f);
    T->fy = (int32_t)(sc * 5.0f * 256.0f);
    T->fz = (int32_t)(sc * 2.5f * 256.0f);
    T->fr = (int32_t)(sc * 0.09f * 256.0f);
    T->warp = SP[2];
    T->bands = 1u + SP[3] / 16u;           /* 1..8: how many times the shades go round */
}

static void plasma_rows(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    const pla_t *T = &pl[LY];
    uint32_t y, x;
    for (y = first_unit(a, part, n); y < b; y += n) {
        uint8_t *o = G + y * FB_W;
        int32_t dy = (int32_t)y - (int32_t)CY;
        uint32_t ty = (uint32_t)(((int32_t)y * T->fy) >> 8) + T->p[1];
        int32_t sy = SINT[ty & 255u];
        int32_t wx = (SINT[(y * 3u + T->p[3]) & 255u] * T->warp) >> 5;   /* the across term pushed per row */
        for (x = 0; x < FB_W; x++) {
            int32_t dx = (int32_t)x - (int32_t)CX;
            int32_t v = SINT[(uint32_t)((((int32_t)x * T->fx) >> 8) + wx + (int32_t)T->p[0]) & 255u] + sy
                      + SINT[(uint32_t)((((int32_t)(x + y) * T->fz) >> 8) + (int32_t)T->p[2]) & 255u]
                      + SINT[(uint32_t)((((dx * dx + dy * dy) * T->fr) >> 8) + (int32_t)T->p[3]) & 255u];
            uint32_t u = (uint32_t)(v + 512);                          /* 0..1023 */
            uint32_t s = (u * T->bands >> 5) & 31u;
            s = s > 15u ? 31u - s : s;                                 /* up and down: no edge */
            o[x] = (uint8_t)(s << 4 | ((u >> 6) & 15u));
        }
    }
}

/* --------------------------------------------------------------- terrain --- */
/* a height map (128 x 128, wrapping), drawn column by column from near to far: each sample higher on the screen than
 * the column's top so far fills the rows between */
#define VX_ZMAX 160
static uint8_t vx_map[128 * 128] PLAT_POOL, vx_col[128 * 128] PLAT_POOL;   /* the heights; their colours (lit from
                                                                           * one side; the hue by height) */
static int32_t vx_inv[VX_ZMAX + 40];         /* the projection: rows per height unit at distance z, Q8 */
typedef struct {
    float head, fx, fy, camh;                /* the heading; the camera's place, map units (the map: 128 a side);
                                              * its height, easing after the ground's */
    int32_t px, py, cosa, sina, hs, zmax;
} ter_t;
static ter_t vx[2];

static void terrain_init(void)
{
    uint32_t x, y;
    int32_t z;
    for (y = 0; y < 128u; y++)
        for (x = 0; x < 128u; x++) {
            float fx = (float)x * (6.2831853f / 128.0f), fy = (float)y * (6.2831853f / 128.0f);
            float h = 100.0f + 60.0f * fm_sinf(fx * 2.0f) * fm_cosf(fy * 3.0f) + 34.0f * fm_sinf((fx + fy) * 5.0f)
                    + 10.0f * fm_sinf(fx * 9.0f + fm_sinf(fy * 4.0f) * 2.0f);
            vx_map[y * 128u + x] = (uint8_t)(h < 0.0f ? 0 : h > 255.0f ? 255 : (int32_t)h);
        }
    for (y = 0; y < 128u; y++)
        for (x = 0; x < 128u; x++) {
            int32_t h = vx_map[y * 128u + x], s;
            s = 9 + (vx_map[y * 128u + ((x + 1u) & 127u)] - vx_map[y * 128u + ((x - 1u) & 127u)]
                     + vx_map[((y + 1u) & 127u) * 128u + x] - vx_map[((y - 1u) & 127u) * 128u + x]) / 3;
            vx_col[y * 128u + x] = (uint8_t)((s < 2 ? 2 : s > 15 ? 15 : s) << 4 | (uint32_t)(h * 4 / 256));
        }
    for (z = 1; z < VX_ZMAX + 40; z++)
        vx_inv[z] = 3200 / z;
}

static void terrain_prepare(float dt)
{
    ter_t *T = &vx[LY];
    T->head = wrap(T->head + dt * ((float)SP[2] - 64.0f) * 0.012f, TAU);
    T->cosa = (int32_t)(fm_cosf(T->head) * 4096.0f);
    T->sina = (int32_t)(fm_sinf(T->head) * 4096.0f);
    T->fx = wrap(T->fx + dt * (float)SP[0] * 0.25f * fm_cosf(T->head), 128.0f);
    T->fy = wrap(T->fy + dt * (float)SP[0] * 0.25f * fm_sinf(T->head), 128.0f);
    T->px = (int32_t)(T->fx * 256.0f);
    T->py = (int32_t)(T->fy * 256.0f);
    T->hs = 8 + SP[1] / 2;                 /* the hills' height, x/64 */
    {                                        /* over the highest ground a little ahead, eased */
        int32_t k, hi = 0;
        for (k = 0; k < 12; k += 3) {
            uint32_t mx = (uint32_t)(T->px + T->cosa * k / 16) >> 8 & 127u, my = (uint32_t)(T->py + T->sina * k / 16) >> 8 & 127u;
            int32_t hh = (vx_map[my * 128u + mx] * T->hs) >> 6;
            if (hh > hi)
                hi = hh;
        }
        float ad = dt < 0.0f ? -dt : dt;     /* (backwards too: the camera follows the ground) */
        T->camh += ((float)(hi + 24) - T->camh) * (ad * 3.0f > 1.0f ? 1.0f : ad * 3.0f);
        if (T->camh < (float)(hi + 6))
            T->camh = (float)(hi + 6);
    }
    T->zmax = 40 + (127 - SP[3]) * (VX_ZMAX - 40) / 127;   /* haze: nearer */
}

static void terrain_cols(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    const ter_t *T = &vx[LY];
    uint32_t x;
    int32_t horizon = (int32_t)FB_H * 2 / 5, zmax = T->zmax, camh = (int32_t)T->camh;
    for (x = first_unit(a, part, n); x < b; x += n) {
        int32_t k = (int32_t)((2 * x + 1) * 3277u / FB_W) - 3277;   /* -0.8 .. 0.8 in Q12 */
        int32_t dx = T->cosa - ((T->sina * k) >> 12), dy = T->sina + ((T->cosa * k) >> 12);
        int32_t ybuf = (int32_t)FB_H, z = 1, y;
        uint8_t *col = G + x;
        while (z < zmax && ybuf > 0) {
            uint32_t mx = (uint32_t)(T->px + ((dx * z) >> 4)) >> 8 & 127u, my = (uint32_t)(T->py + ((dy * z) >> 4)) >> 8 & 127u;
            int32_t h = (vx_map[my * 128u + mx] * T->hs) >> 6, c0 = vx_col[my * 128u + mx];
            int32_t sy = horizon + (((camh - h) * vx_inv[z]) >> 8);
            if (sy < 0)
                sy = 0;
            if (sy < ybuf) {                 /* lit, fading into the distance: to 2, over the sky's 0..1 (FLOOR 1
                                              * keys the sky alone, the hills whole) */
                uint8_t c = (uint8_t)((2 + ((c0 >> 4) - 2) * (zmax - z) / zmax) << 4 | (c0 & 15));
                for (y = sy; y < ybuf; y++)
                    col[(uint32_t)y * FB_W] = c;
                ybuf = sy;
            }
            z += 1 + (z >> 4);
        }
        for (y = 0; y < ybuf; y++)           /* the sky: dark, a band near the horizon */
            col[(uint32_t)y * FB_W] = (uint8_t)((y >= horizon ? 1 : y * 2 / horizon) << 4 | 9);
    }
}

/* ----------------------------------------------------------------- solid --- */
/* a torus of 16 x 10 quads (320 triangles), turned, its points pushed along a wave (wobble), projected and sorted
 * far to near once a frame; each core fills its own rows. Black around: feedback trails show there */
#define TU 16
#define TV 10
#define NVERT (TU * TV)
#define NTRI (TU * TV * 2)
static float mv[NVERT][3], mnorm[NVERT][3];  /* the mesh and its points' normals */
static uint16_t mt[NTRI][3];
typedef struct { int32_t x[3], y[3]; uint8_t c; } tri_t;
static tri_t vis[NTRI];
static uint32_t nvis;
typedef struct { float ax, ay, wob; } sol_t;
static sol_t so[2] = {{0.7f, 0.3f, 0.0f}, {0.7f, 0.3f, 0.0f}};   /* (tilted at the start: the ring shows) */

static void solid_init(void)
{
    uint32_t i, j, n = 0;
    for (i = 0; i < TU; i++)
        for (j = 0; j < TV; j++) {
            float u = (float)i * (6.2831853f / TU), v = (float)j * (6.2831853f / TV);
            float r = 1.0f + 0.42f * fm_cosf(v);
            mv[i * TV + j][0] = r * fm_cosf(u);
            mv[i * TV + j][1] = 0.42f * fm_sinf(v);
            mv[i * TV + j][2] = r * fm_sinf(u);
            mnorm[i * TV + j][0] = fm_cosf(v) * fm_cosf(u);
            mnorm[i * TV + j][1] = fm_sinf(v);
            mnorm[i * TV + j][2] = fm_cosf(v) * fm_sinf(u);
        }
    for (i = 0; i < TU; i++)
        for (j = 0; j < TV; j++) {
            uint16_t a = (uint16_t)(i * TV + j), b = (uint16_t)(((i + 1) % TU) * TV + j);
            uint16_t c = (uint16_t)(((i + 1) % TU) * TV + (j + 1) % TV), d = (uint16_t)(i * TV + (j + 1) % TV);
            mt[n][0] = a; mt[n][1] = b; mt[n][2] = c; n++;
            mt[n][0] = a; mt[n][1] = c; mt[n][2] = d; n++;
        }
}

static void solid_prepare(float dt)
{
    sol_t *T = &so[LY];
    static float pv[NVERT][3];
    static int32_t sx[NVERT], sy[NVERT];
    static uint16_t order[NTRI], key[NTRI], sorted[NTRI];
    uint16_t bucket[64], start[64];
    float spin = (float)SP[0] * 0.03f, tilt = ((float)SP[3] - 64.0f) * 0.02f;
    float dist = 5.5f - (float)SP[1] * (3.2f / 127.0f), focal = (float)FB_H * 1.1f;
    float wa = (float)SP[2] * (0.5f / 127.0f), cx, sxx, cy, syy;
    uint32_t i, n, acc;
    int32_t b;
    T->ay = wrap(T->ay + dt * spin, TAU);
    T->ax = wrap(T->ax + dt * (spin * 0.6f + tilt), TAU);
    T->wob = wrap(T->wob + dt * 3.0f, TAU);
    cx = fm_cosf(T->ax); sxx = fm_sinf(T->ax); cy = fm_cosf(T->ay); syy = fm_sinf(T->ay);
    for (i = 0; i < NVERT; i++) {
        float w = wa * fm_sinf(T->wob + (float)(i / TV) * 0.785f + (float)(i % TV) * 1.3f);
        float x = mv[i][0] + mnorm[i][0] * w, y = mv[i][1] + mnorm[i][1] * w, z = mv[i][2] + mnorm[i][2] * w;
        float x1 = x * cy + z * syy, z1 = z * cy - x * syy;       /* about y */
        float y2 = y * cx - z1 * sxx, z2 = y * sxx + z1 * cx;      /* about x */
        float iz = 1.0f / (z2 + dist);
        pv[i][0] = x1; pv[i][1] = y2; pv[i][2] = z2;
        sx[i] = (int32_t)(((float)CX + x1 * focal * iz) * 16.0f);
        sy[i] = (int32_t)(((float)CY - y2 * focal * iz) * 16.0f);
    }
    for (i = 0; i < 64u; i++)
        bucket[i] = 0;
    n = 0;
    for (i = 0; i < NTRI; i++) {             /* the facing triangles, by depth */
        const uint16_t *t = mt[i];
        int32_t ex1 = sx[t[1]] - sx[t[0]], ey1 = sy[t[1]] - sy[t[0]], ex2 = sx[t[2]] - sx[t[0]], ey2 = sy[t[2]] - sy[t[0]];
        float z = pv[t[0]][2] + pv[t[1]][2] + pv[t[2]][2];
        int32_t k;
        if (ex1 * ey2 - ey1 * ex2 >= 0)
            continue;
        k = (int32_t)((z + 4.5f) * (64.0f / 9.0f));
        key[i] = (uint16_t)(k < 0 ? 0 : k > 63 ? 63 : k);
        order[n++] = (uint16_t)i;
        bucket[key[i]]++;
    }
    acc = 0;
    for (b = 63; b >= 0; b--) {              /* far (big z) first */
        start[b] = (uint16_t)acc;
        acc += bucket[b];
    }
    for (i = 0; i < n; i++)
        sorted[start[key[order[i]]]++] = order[i];
    nvis = n;
    for (i = 0; i < n; i++) {
        uint32_t ti = sorted[i], k;
        const uint16_t *t = mt[ti];
        float e1x = pv[t[1]][0] - pv[t[0]][0], e1y = pv[t[1]][1] - pv[t[0]][1], e1z = pv[t[1]][2] - pv[t[0]][2];
        float e2x = pv[t[2]][0] - pv[t[0]][0], e2y = pv[t[2]][1] - pv[t[0]][1], e2z = pv[t[2]][2] - pv[t[0]][2];
        float nx = e1y * e2z - e1z * e2y, ny = e1z * e2x - e1x * e2z, nz = e1x * e2y - e1y * e2x;
        float l = (-nx * 0.4f + ny * 0.5f - nz * 0.77f) * fm_rsqrtf(nx * nx + ny * ny + nz * nz + 1e-12f);
        int32_t s = 2 + (int32_t)(fm_fabsf(l) * 13.0f);
        for (k = 0; k < 3u; k++) {
            vis[i].x[k] = sx[t[k]];
            vis[i].y[k] = sy[t[k]];
        }
        vis[i].c = (uint8_t)((s > 15 ? 15 : s) << 4 | (((ti >> 1) / TV) & 7u) | 8u);
    }
}

static void tri_fill(const tri_t *t, int32_t r0, int32_t r1, uint32_t part, uint32_t n)   /* rows r0 .. r1-1 */
{
    int32_t x0 = t->x[0], y0 = t->y[0], x1 = t->x[1], y1 = t->y[1], x2 = t->x[2], y2 = t->y[2], s, y, ya, yb;
    if (y0 > y1) { s = y0; y0 = y1; y1 = s; s = x0; x0 = x1; x1 = s; }
    if (y1 > y2) { s = y1; y1 = y2; y2 = s; s = x1; x1 = x2; x2 = s; }
    if (y0 > y1) { s = y0; y0 = y1; y1 = s; s = x0; x0 = x1; x1 = s; }
    if (y2 == y0)
        return;
    ya = (y0 + 7) >> 4;
    yb = (y2 + 7) >> 4;
    if (ya < r0)
        ya = r0;
    if (yb > r1)
        yb = r1;
    if (ya >= yb)
        return;
    for (y = (int32_t)first_unit((uint32_t)ya, part, n); y < yb; y += (int32_t)n) {
        int32_t yc = y * 16 + 8, xl, xr, xa, xb;
        uint8_t *o;
        xl = x0 + (x2 - x0) * (yc - y0) / (y2 - y0);
        if (yc < y1)
            xr = x0 + (x1 - x0) * (yc - y0) / (y1 - y0);
        else if (y2 != y1)
            xr = x1 + (x2 - x1) * (yc - y1) / (y2 - y1);
        else
            xr = x1;
        if (xl > xr) { s = xl; xl = xr; xr = s; }
        xa = (xl + 7) >> 4;
        xb = (xr + 7) >> 4;
        if (xa < 0)
            xa = 0;
        if (xb > (int32_t)FB_W)
            xb = (int32_t)FB_W;
        o = G + (uint32_t)y * FB_W;
        for (; xa < xb; xa++)
            o[xa] = t->c;
    }
}

static void solid_rows(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    uint32_t i, x, y;
    for (y = first_unit(a, part, n); y < b; y += n)
        for (x = 0; x < FB_W; x++)
            G[y * FB_W + x] = 0;
    for (i = 0; i < nvis; i++)
        tri_fill(&vis[i], (int32_t)a, (int32_t)b, part, n);
}

/* ------------------------------------------------------------------ grid --- */
/* a floor and a ceiling to the horizon, a grid on each, moving towards the eye and turning. Per row (float): where
 * its pixels fall on the plane, in cells (Q16); per pixel, a step. A line is at least as wide as a pixel's step
 * across the cells (none missed between pixels or rows); where the cells get smaller than that, a haze */
typedef struct {
    float travel, yaw, cosq, sinq, dens, hgt;
} grd_t;
static grd_t gr[2];

static void grid_prepare(float dt)
{
    grd_t *T = &gr[LY];
    T->travel = wrap(T->travel + dt * (float)SP[0] * 0.05f, 1024.0f);   /* (a whole number of cells) */
    T->yaw = wrap(T->yaw + dt * ((float)SP[1] - 64.0f) * 0.01f, TAU);
    T->cosq = fm_cosf(T->yaw);
    T->sinq = fm_sinf(T->yaw);
    T->dens = (float)(1 + SP[2] / 16);     /* cells a unit (1..8) */
    T->hgt = 0.15f + (float)SP[3] * (0.6f / 127.0f);   /* the eye's height, units */
}

static void grid_rows(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    const grd_t *T = &gr[LY];
    uint32_t y, x;
    for (y = first_unit(a, part, n); y < b; y += n) {
        uint8_t *o = G + y * FB_W;
        int32_t dy = (int32_t)y * 2 - (int32_t)FB_H + 1, ady = dy < 0 ? -dy : dy;   /* half rows from the horizon */
        int32_t fade = 2 + ady * 13 / (int32_t)FB_H, U, V, dU, dV, tu, tv;          /* dim towards the horizon */
        uint32_t hue = dy < 0 ? 12u : 6u;
        float z, dz, pw, k = T->dens * 65536.0f;
        if (ady < 2) {
            for (x = 0; x < FB_W; x++)
                o[x] = (uint8_t)(10u << 4 | hue);
            continue;
        }
        z = T->hgt * (float)FB_H / (float)ady;              /* the row's distance; a 90-degree view across */
        dz = z - T->hgt * (float)FB_H / (float)(ady + 2);   /* to the next row's */
        pw = z * 2.0f / (float)FB_W;                        /* a pixel, across */
        U = (int32_t)((-(float)CX * pw * T->cosq - z * T->sinq) * k);
        V = (int32_t)((-(float)CX * pw * T->sinq + z * T->cosq + T->travel) * k);
        dU = (int32_t)(pw * T->cosq * k);
        dV = (int32_t)(pw * T->sinq * k);
        tu = 3072 + (int32_t)((fm_fabsf(pw * T->cosq) + fm_fabsf(dz * T->sinq)) * k);
        tv = 3072 + (int32_t)((fm_fabsf(pw * T->sinq) + fm_fabsf(dz * T->cosq)) * k);
        if (tu > 26000 || tv > 26000) {      /* (the haze: 2, FLOOR 2 keys it) */
            for (x = 0; x < FB_W; x++)
                o[x] = (uint8_t)(2u << 4 | hue);
            continue;
        }
        if (fade < 3)                        /* the cells 1 everywhere (FLOOR 1 keys them whole, the lines kept), the
                                              * lines 3..15 */
            fade = 3;
        for (x = 0; x < FB_W; x++) {
            uint32_t line = (int32_t)((uint32_t)U & 0xFFFFu) < tu || (int32_t)((uint32_t)V & 0xFFFFu) < tv;
            o[x] = (uint8_t)((line ? (uint32_t)fade : 1u) << 4 | ((hue + (line ? ((uint32_t)V >> 16) & 3u : 0u)) & 15u));
            U += dU;
            V += dV;
        }
    }
}

/* ----------------------------------------------------------------- waves --- */
/* the video synthesizer's own picture: an oscillator across and one down, the first's phase pushed by the second
 * (BEND) and by a slow third; their sum banded into shades, their difference into hues */
typedef struct {
    float ph[3];
    uint32_t sx, sy, p[3], bend;
} wav_t;
static wav_t wv[2];

static void waves_prepare(float dt)
{
    wav_t *T = &wv[LY];
    float sp = (float)SP[0] * 1.2f;
    T->ph[0] = wrap(T->ph[0] + dt * sp, 256.0f);
    T->ph[1] = wrap(T->ph[1] - dt * sp * 0.61f, 256.0f);
    T->ph[2] = wrap(T->ph[2] + dt * sp * 0.23f, 256.0f);
    T->p[0] = (uint32_t)(int32_t)T->ph[0] & 255u;
    T->p[1] = (uint32_t)(int32_t)T->ph[1] & 255u;
    T->p[2] = (uint32_t)(int32_t)T->ph[2] & 255u;
    T->sx = (1u + SP[1] / 8u) * 65536u / FB_W;   /* 1..16 waves across, Q8 index steps a pixel */
    T->sy = (1u + SP[2] / 8u) * 65536u / FB_H;
    T->bend = SP[3];
}

static void waves_rows(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    const wav_t *T = &wv[LY];
    uint32_t y, x;
    for (y = first_unit(a, part, n); y < b; y += n) {
        uint8_t *o = G + y * FB_W;
        int32_t oy = SINT[((y * T->sy) >> 8) + T->p[1] & 255u];
        int32_t push = (SINT[(y * 2u + T->p[2]) & 255u] + oy) * (int32_t)T->bend >> 6;   /* the row's phase */
        uint32_t ix = (uint32_t)((int32_t)(T->p[0] << 8) + push * 256);
        for (x = 0; x < FB_W; x++, ix += T->sx) {
            int32_t ox = SINT[(ix >> 8) & 255u], v = ox + oy + 256;   /* 2..510 */
            uint32_t s = ((uint32_t)v >> 4) & 31u;
            s = s > 15u ? 31u - s : s;
            o[x] = (uint8_t)(s << 4 | ((uint32_t)(ox - oy + 256) >> 5 & 15u));
        }
    }
}

/* -------------------------------------------------------------- polygons --- */
/* the other polygon sources' triangles (SHARDS, GATES, TILES, STARS, CRYSTAL, WIRE; KNOT, BLOB, CUBES, HELIX in
 * more.c; most of shapes.c's): made once a frame (prepare), in
 * pixels, sorted far to near by a key; each core fills its own rows from them, as the solid's (tri_fill). Black
 * around */
#define PL_MAX 1024u
typedef struct {
    int16_t x[3], y[3];                      /* 1/16 pixels */
    uint8_t c, ya, yb;                       /* the rows it fills: ya .. yb-1 (on the screen; none: ya = yb) */
} ptri_t;
static ptri_t pt[PL_MAX] PLAT_POOL;
static uint8_t pl_key[PL_MAX] PLAT_POOL;
static uint16_t pl_ord[PL_MAX] PLAT_POOL;
static uint32_t pl_n;

static void pl_add(const float *px, const float *py, uint32_t shade, uint32_t hue, uint32_t key)   /* key: 0 near ..
                                                                                                      * 63 far */
{
    uint32_t k;
    ptri_t *t;
    if (pl_n >= PL_MAX || !shade)
        return;
    for (k = 0; k < 3u; k++)                 /* (far off the screen: left out, the fill's products in range) */
        if (px[k] < -600.0f || px[k] > (float)FB_W + 600.0f || py[k] < -600.0f || py[k] > (float)FB_H + 600.0f)
            return;
    t = &pt[pl_n];
    for (k = 0; k < 3u; k++) {
        t->x[k] = (int16_t)(px[k] * 16.0f);
        t->y[k] = (int16_t)(py[k] * 16.0f);
    }
    t->c = (uint8_t)((shade > 15u ? 15u : shade) << 4 | (hue & 15u));
    {                                        /* (as tri_fill finds them: each part's rows skip the others) */
        int32_t lo = t->y[0], hi = t->y[0], ya, yb;
        for (k = 1; k < 3u; k++) {
            lo = t->y[k] < lo ? t->y[k] : lo;
            hi = t->y[k] > hi ? t->y[k] : hi;
        }
        ya = (lo + 7) >> 4;
        yb = (hi + 7) >> 4;
        ya = ya < 0 ? 0 : ya > (int32_t)FB_H ? (int32_t)FB_H : ya;
        yb = yb < 0 ? 0 : yb > (int32_t)FB_H ? (int32_t)FB_H : yb;
        t->ya = (uint8_t)(hi == lo ? 0 : ya);
        t->yb = (uint8_t)(hi == lo ? 0 : yb);
    }
    pl_key[pl_n++] = (uint8_t)(key > 63u ? 63u : key);
}

static void pl_sort(void)                    /* far (the bigger key) first */
{
    uint16_t bucket[64], start[64];
    uint32_t i, acc = 0;
    int32_t b;
    for (i = 0; i < 64u; i++)
        bucket[i] = 0;
    for (i = 0; i < pl_n; i++)
        bucket[pl_key[i]]++;
    for (b = 63; b >= 0; b--) {
        start[b] = (uint16_t)acc;
        acc += bucket[b];
    }
    for (i = 0; i < pl_n; i++)
        pl_ord[start[pl_key[i]]++] = (uint16_t)i;
}

static void poly_rows(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    uint32_t i, k, x, y;
    for (y = first_unit(a, part, n); y < b; y += n)
        for (x = 0; x < FB_W; x++)
            G[y * FB_W + x] = 0;
    for (i = 0; i < pl_n; i++) {
        const ptri_t *p = &pt[pl_ord[i]];
        tri_t t;
        if (p->ya >= b || p->yb <= a || p->ya >= p->yb)   /* (none of these rows) */
            continue;
        for (k = 0; k < 3u; k++) {
            t.x[k] = p->x[k];
            t.y[k] = p->y[k];
        }
        t.c = p->c;
        tri_fill(&t, (int32_t)a, (int32_t)b, part, n);
    }
}

static float frand(uint32_t i, uint32_t salt) { return (float)(hash32(i * 0x9E3779B9u + salt) >> 8) * (1.0f / 16777216.0f); }

static void rand_dir(float *d, uint32_t i, uint32_t salt)   /* a direction, even over the sphere */
{
    float z = 2.0f * frand(i, salt) - 1.0f, a = TAU * frand(i, salt + 1u), r = fm_sqrtf(1.0f - z * z);
    d[0] = r * fm_cosf(a);
    d[1] = z;
    d[2] = r * fm_sinf(a);
}

/* ---------------------------------------------------------------- shards --- */
/* up to 96 long tetrahedra round a centre, each tumbling about its own axis, the cloud turning; SPREAD how far out
 * they sit (gathered into a ball .. flown past the screen's edges), COUNT how many, SIZE how big */
#define NSH 96u
static float sh_v[4][3];                     /* a shard, its faces turned outward */
static uint8_t sh_f[4][3];
static float sh_dir[NSH][3], sh_ax[NSH][3], sh_rad[NSH], sh_rate[NSH], sh_ph[NSH];
typedef struct {
    float ay, ax, tum;
} shd_t;
static shd_t sd[2];

static void shards_init(void)
{
    static const float V[4][3] = {{0.0f, 1.6f, 0.0f}, {-0.55f, -0.4f, 0.45f}, {0.55f, -0.4f, 0.45f}, {0.0f, -0.4f, -0.6f}};
    static const uint8_t FACE[4][3] = {{0, 1, 2}, {0, 2, 3}, {0, 3, 1}, {1, 3, 2}};
    float c[3] = {0.0f, 0.0f, 0.0f};
    uint32_t i, k;
    for (i = 0; i < 4u; i++)
        for (k = 0; k < 3u; k++) {
            sh_v[i][k] = V[i][k];
            c[k] += V[i][k] * 0.25f;
        }
    for (i = 0; i < 4u; i++) {
        const float *a = V[FACE[i][0]], *b = V[FACE[i][1]], *d = V[FACE[i][2]];
        float e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {d[0] - a[0], d[1] - a[1], d[2] - a[2]};
        float n0 = e1[1] * e2[2] - e1[2] * e2[1], n1 = e1[2] * e2[0] - e1[0] * e2[2], n2 = e1[0] * e2[1] - e1[1] * e2[0];
        int out = n0 * (a[0] - c[0]) + n1 * (a[1] - c[1]) + n2 * (a[2] - c[2]) > 0.0f;
        sh_f[i][0] = FACE[i][0];
        sh_f[i][1] = out ? FACE[i][1] : FACE[i][2];
        sh_f[i][2] = out ? FACE[i][2] : FACE[i][1];
    }
    for (i = 0; i < NSH; i++) {
        rand_dir(sh_dir[i], i, 11u);
        rand_dir(sh_ax[i], i, 23u);
        sh_rad[i] = 0.65f + 0.35f * frand(i, 37u);
        sh_rate[i] = (float)(10 + (int32_t)(frand(i, 41u) * 19.0f)) * (1.0f / 16.0f)   /* (sixteenths: whole turns at
                                                     * the tumble's wrap) */
                     * (frand(i, 43u) < 0.5f ? -1.0f : 1.0f);
        sh_ph[i] = TAU * frand(i, 47u);
    }
}

static void shards_prepare(float dt)
{
    shd_t *T = &sd[LY];
    float R = 0.3f + (float)SP[1] * (2.3f / 127.0f), sz = 0.08f + (float)SP[3] * (0.45f / 127.0f);
    float focal = (float)FB_H * 1.1f, dist = 4.0f, cx, sxx, cy, syy;
    uint32_t n = 8u + (uint32_t)SP[2] * 88u / 127u, i, k, f;
    T->ay = wrap(T->ay + dt * (float)SP[0] * 0.015f, TAU);
    T->ax = wrap(T->ax + dt * (float)SP[0] * 0.006f, TAU);
    T->tum = wrap(T->tum + dt * (float)SP[0] * 0.04f, TAU * 16.0f);
    cx = fm_cosf(T->ax); sxx = fm_sinf(T->ax); cy = fm_cosf(T->ay); syy = fm_sinf(T->ay);
    pl_n = 0;
    for (i = 0; i < n; i++) {
        const float *ka = sh_ax[i];
        float th = T->tum * sh_rate[i] + sh_ph[i], ct = fm_cosf(th), st = fm_sinf(th), p[4][3], px[4], py[4], zc;
        for (k = 0; k < 4u; k++) {           /* its own turn (about its axis), out to its place, the cloud's turn */
            const float *v = sh_v[k];
            float kv = ka[0] * v[0] + ka[1] * v[1] + ka[2] * v[2];
            float x = v[0] * ct + (ka[1] * v[2] - ka[2] * v[1]) * st + ka[0] * kv * (1.0f - ct);
            float y = v[1] * ct + (ka[2] * v[0] - ka[0] * v[2]) * st + ka[1] * kv * (1.0f - ct);
            float z = v[2] * ct + (ka[0] * v[1] - ka[1] * v[0]) * st + ka[2] * kv * (1.0f - ct);
            float x1, z1, y2, z2, iz;
            x = x * sz + sh_dir[i][0] * sh_rad[i] * R;
            y = y * sz + sh_dir[i][1] * sh_rad[i] * R;
            z = z * sz + sh_dir[i][2] * sh_rad[i] * R;
            x1 = x * cy + z * syy; z1 = z * cy - x * syy;
            y2 = y * cx - z1 * sxx; z2 = y * sxx + z1 * cx + dist;
            p[k][0] = x1; p[k][1] = y2; p[k][2] = z2;
            iz = 1.0f / (z2 < 0.3f ? 0.3f : z2);
            px[k] = (float)CX + x1 * focal * iz;
            py[k] = (float)CY - y2 * focal * iz;
        }
        zc = (p[0][2] + p[1][2] + p[2][2] + p[3][2]) * 0.25f;
        if (zc < 0.6f)
            continue;
        for (f = 0; f < 4u; f++) {           /* the faces towards the eye, lit as the solid's */
            const float *a = p[sh_f[f][0]], *b = p[sh_f[f][1]], *d = p[sh_f[f][2]];
            float e1x = b[0] - a[0], e1y = b[1] - a[1], e1z = b[2] - a[2], e2x = d[0] - a[0], e2y = d[1] - a[1],
                  e2z = d[2] - a[2];
            float nx = e1y * e2z - e1z * e2y, ny = e1z * e2x - e1x * e2z, nz = e1x * e2y - e1y * e2x, l;
            float fx[3] = {px[sh_f[f][0]], px[sh_f[f][1]], px[sh_f[f][2]]};
            float fy[3] = {py[sh_f[f][0]], py[sh_f[f][1]], py[sh_f[f][2]]};
            if (nx * a[0] + ny * a[1] + nz * a[2] >= 0.0f)
                continue;
            l = (-nx * 0.4f + ny * 0.5f - nz * 0.77f) * fm_rsqrtf(nx * nx + ny * ny + nz * nz + 1e-12f);
            pl_add(fx, fy, 2u + (uint32_t)(fm_fabsf(l) * 13.0f), hash32(i + 977u), (uint32_t)((zc - 0.6f) * 9.0f));
        }
    }
    pl_sort();
}

/* ----------------------------------------------------------------- gates --- */
/* frames (3, 4, 6 or 8 sides: FORM) one after another down a swaying corridor, coming at the eye: TWIST turns them
 * (64 still; either way, a spiral and a spin), GAP how far apart. Each a ring of quads, lit by its side, dimmer far
 * off; black between */
#define NGATE 14u
typedef struct {
    float pos, turn, sway;                   /* pos: in gates (round 16: their hues) */
} gat_t;
static gat_t ga[2];

static void gates_prepare(float dt)
{
    static const uint8_t SIDES[4] = {3, 4, 6, 8};
    gat_t *T = &ga[LY];
    float gap = 0.35f + (float)SP[2] * (1.2f / 127.0f), tw = ((float)SP[1] - 64.0f) * (1.0f / 64.0f);
    float focal = (float)FB_H * 1.1f, zfar = gap * (float)NGATE, fr, step;
    uint32_t sides = SIDES[SP[3] >> 5], g0, j;
    int32_t i;
    T->pos = wrap(T->pos + dt * (float)SP[0] * 0.03f / gap, 16.0f);
    T->turn = wrap(T->turn + dt * tw * 1.5f, TAU);
    T->sway = wrap(T->sway + dt * (0.3f + (float)SP[0] * 0.006f), TAU * 5.0f);   /* (5 turns: 0.8 of it whole too) */
    g0 = (uint32_t)T->pos;
    fr = T->pos - (float)g0;
    step = TAU / (float)sides;
    pl_n = 0;
    for (i = (int32_t)NGATE - 1; i >= 0; i--) {   /* far to near */
        float z = gap * ((float)i + 1.0f - fr), b = 1.0f - z / zfar, iz;
        float rot = T->turn + tw * z * 0.5f + 1.5707963f + step * 0.5f;   /* (64: a flat top) */
        float ox = 0.3f * (fm_sinf(0.45f * z + T->sway) - fm_sinf(T->sway));   /* (the sway 0 at the eye: the
                                                                         * near frames round it, off the screen) */
        float oy = 0.22f * (fm_cosf(0.35f * z + T->sway * 0.8f) - fm_cosf(T->sway * 0.8f));
        uint32_t hue = ((g0 + (uint32_t)i + 1u) * 3u) & 15u;
        if (z < 0.3f)
            continue;
        iz = focal / z;
        for (j = 0; j < sides; j++) {
            float a0 = rot + (float)j * step, a1 = a0 + step, c0 = fm_cosf(a0), s0 = fm_sinf(a0), c1 = fm_cosf(a1),
                  s1 = fm_sinf(a1), lit = 0.6f + 0.4f * fm_cosf(a0 + step * 0.5f - 2.2f);
            float qx[4] = {ox + c0, ox + c1, ox + c1 * 0.8f, ox + c0 * 0.8f}, qy[4] = {oy + s0, oy + s1, oy + s1 * 0.8f,
                                                                                   oy + s0 * 0.8f};
            float tx[3], ty[3];
            uint32_t sh = (uint32_t)(b * b * 15.0f * lit + 0.5f), k;
            for (k = 0; k < 4u; k++) {
                qx[k] = (float)CX + qx[k] * iz;
                qy[k] = (float)CY - qy[k] * iz;
            }
            tx[0] = qx[0]; ty[0] = qy[0]; tx[1] = qx[1]; ty[1] = qy[1]; tx[2] = qx[2]; ty[2] = qy[2];
            pl_add(tx, ty, sh, hue, (uint32_t)i * 4u);
            tx[1] = qx[2]; ty[1] = qy[2]; tx[2] = qx[3]; ty[2] = qy[3];
            pl_add(tx, ty, sh, hue, (uint32_t)i * 4u);
        }
    }
    pl_sort();
}

/* ----------------------------------------------------------------- tiles --- */
/* the screen tiled (triangles, squares or hexagons: FORM; SCALE finer), a slow-turning wave running across that
 * turns each tile over about the line along the wave's front (FLIP how far: at the top, right over to its back, the
 * other colour); black between the tiles */
typedef struct {
    float ph, dir;
} til_t;
static til_t tl[2];

static void tile_one(float cx, float cy, const float *vx, const float *vy, uint32_t nv, float kw, float amt,
                     float dx, float dy, float ph, uint32_t hue)
{
    float p = kw * ((cx - (float)CX) * dx + (cy - (float)CY) * dy) - ph, ang = amt * (0.5f - 0.5f * fm_cosf(p));
    float ca = fm_cosf(ang), sq = 1.0f - ca, tx[3], ty[3], ux[6], uy[6], m = fm_fabsf(vx[0]) + fm_fabsf(vy[0]);
    uint32_t k;
    if (cx < -m || cx > (float)FB_W + m || cy < -m || cy > (float)FB_H + m)
        return;                              /* (off the screen: the finest hexagons within PL_MAX) */
    for (k = 0; k < nv; k++) {               /* squashed across the wave's front: turned that far */
        float o = vx[k] * dx + vy[k] * dy;
        ux[k] = cx + (vx[k] - sq * o * dx) * 0.86f;
        uy[k] = cy + (vy[k] - sq * o * dy) * 0.86f;
    }
    if (ca < 0.0f)
        hue += 8u;
    for (k = 1; k + 1u < nv; k++) {          /* a fan from the first corner */
        tx[0] = ux[0]; ty[0] = uy[0]; tx[1] = ux[k]; ty[1] = uy[k]; tx[2] = ux[k + 1u]; ty[2] = uy[k + 1u];
        pl_add(tx, ty, 3u + (uint32_t)(fm_fabsf(ca) * 12.0f + 0.5f), hue, 0u);
    }
}

static void tiles_prepare(float dt)
{
    til_t *T = &tl[LY];
    uint32_t form = (uint32_t)SP[3] * 3u / 128u;
    float r = 20.0f - (float)SP[1] * (14.0f / 127.0f), amt = (float)SP[2] * (3.14159265f / 127.0f), kw, dx, dy;
    float vx[6], vy[6];
    int32_t i, j, ni, nj;
    uint32_t k;
    T->ph = wrap(T->ph + dt * (float)SP[0] * 0.05f, TAU);
    T->dir = wrap(T->dir + dt * (float)SP[0] * 0.0008f, TAU);
    kw = TAU / (r * 7.0f);                   /* the wave: about seven tiles long */
    dx = fm_cosf(T->dir);
    dy = fm_sinf(T->dir);
    pl_n = 0;
    if (form == 0u) {                        /* triangles, up and down in turn */
        float a = r * 1.7320508f, h = a * 0.8660254f;
        ni = (int32_t)((float)CX / (a * 0.5f)) + 2;
        nj = (int32_t)((float)CY / h) + 2;
        for (j = -nj; j <= nj; j++)
            for (i = -ni; i <= ni; i++) {
                int up = ((i + j) & 1) == 0;
                float cx = (float)CX + (float)i * a * 0.5f, cy = (float)CY + (float)j * h + (up ? h * 2.0f / 3.0f : h / 3.0f);
                vx[0] = 0.0f; vy[0] = up ? -h * 2.0f / 3.0f : h * 2.0f / 3.0f;
                vx[1] = -a * 0.5f; vy[1] = up ? h / 3.0f : -h / 3.0f;
                vx[2] = a * 0.5f; vy[2] = vy[1];
                tile_one(cx, cy, vx, vy, 3u, kw, amt, dx, dy, T->ph, (uint32_t)(i + 2 * j));
            }
    } else if (form == 1u) {                 /* squares */
        float a = r * 1.4142136f;
        vx[0] = -a * 0.5f; vy[0] = -a * 0.5f; vx[1] = a * 0.5f; vy[1] = -a * 0.5f;
        vx[2] = a * 0.5f; vy[2] = a * 0.5f; vx[3] = -a * 0.5f; vy[3] = a * 0.5f;
        ni = (int32_t)((float)CX / a) + 2;
        nj = (int32_t)((float)CY / a) + 2;
        for (j = -nj; j <= nj; j++)
            for (i = -ni; i <= ni; i++)
                tile_one((float)CX + (float)i * a, (float)CY + (float)j * a, vx, vy, 4u, kw, amt, dx, dy, T->ph,
                         (uint32_t)(i + 2 * j));
    } else {                                 /* hexagons, pointed at the top */
        float w = r * 1.7320508f;
        for (k = 0; k < 6u; k++) {
            float an = (float)k * (TAU / 6.0f) - 1.5707963f;
            vx[k] = r * fm_cosf(an);
            vy[k] = r * fm_sinf(an);
        }
        ni = (int32_t)((float)CX / w) + 2;
        nj = (int32_t)((float)CY / (r * 1.5f)) + 2;
        for (j = -nj; j <= nj; j++)
            for (i = -ni; i <= ni; i++)
                tile_one((float)CX + (float)i * w + ((j & 1) ? w * 0.5f : 0.0f), (float)CY + (float)j * r * 1.5f, vx, vy,
                         6u, kw, amt, dx, dy, T->ph, (uint32_t)(i + 2 * j));
    }
    pl_sort();
}

/* -------------------------------------------------------------- the lines --- */
/* a line as two thin triangles (STARS, WIRE), cut to the screen and a little round it first (pl_add would leave out
 * a triangle with a corner far off it): at least w across, a dot a square */
static void pl_line(float x0, float y0, float x1, float y1, float w, uint32_t shade, uint32_t hue, uint32_t key)
{
    float dx = x1 - x0, dy = y1 - y0, t0 = 0.0f, t1 = 1.0f, p[4], q[4], l, nx, ny, tx[3], ty[3];
    uint32_t k;
    p[0] = -dx; q[0] = x0 + 8.0f;
    p[1] = dx; q[1] = (float)FB_W + 8.0f - x0;
    p[2] = -dy; q[2] = y0 + 8.0f;
    p[3] = dy; q[3] = (float)FB_H + 8.0f - y0;
    for (k = 0; k < 4u; k++) {
        float r;
        if (p[k] == 0.0f) {
            if (q[k] < 0.0f)
                return;
            continue;
        }
        r = q[k] / p[k];
        if (p[k] < 0.0f) {
            if (r > t1)
                return;
            if (r > t0)
                t0 = r;
        } else {
            if (r < t0)
                return;
            if (r < t1)
                t1 = r;
        }
    }
    x1 = x0 + dx * t1;
    y1 = y0 + dy * t1;
    x0 += dx * t0;
    y0 += dy * t0;
    dx = x1 - x0;
    dy = y1 - y0;
    l = dx * dx + dy * dy;
    if (l < 0.01f) {                         /* a dot */
        x0 -= w * 0.5f;
        x1 = x0 + w;
        dx = w;
        dy = 0.0f;
        l = w * w;
    }
    l = fm_rsqrtf(l) * w * 0.5f;
    nx = -dy * l;
    ny = dx * l;
    tx[0] = x0 + nx; ty[0] = y0 + ny; tx[1] = x1 + nx; ty[1] = y1 + ny; tx[2] = x1 - nx; ty[2] = y1 - ny;
    pl_add(tx, ty, shade, hue, key);
    tx[1] = x0 - nx; ty[1] = y0 - ny;
    pl_add(tx, ty, shade, hue, key);
}

/* ------------------------------------------------------------- polyhedra --- */
/* the five regular solids (CRYSTAL, WIRE: FORM), their corners on the unit sphere; the faces found from them once (a
 * plane through three corners with all the others behind it), each face's corners in turn round its outward normal;
 * the edges from the faces */
#define PH_N 5u
#define PH_V 20u
#define PH_F 20u
#define PH_E 30u
typedef struct {
    uint32_t nv, nf, ne;
    float v[PH_V][3], c[PH_F][3];            /* the corners; the faces' centres */
    uint8_t fn[PH_F], f[PH_F][5], e[PH_E][2];
} poly_t;
static poly_t phd[PH_N];

static void ph_put(poly_t *P, float x, float y, float z)
{
    float l = fm_rsqrtf(x * x + y * y + z * z);
    P->v[P->nv][0] = x * l;
    P->v[P->nv][1] = y * l;
    P->v[P->nv][2] = z * l;
    P->nv++;
}

static void ph_signs(poly_t *P, float a, float b, float c, uint32_t turns)   /* (a, b, c) with each sign of its non-zero
                                                                             * parts, turned round 1 or 3 ways */
{
    uint32_t r, s;
    for (r = 0; r < turns; r++)
        for (s = 0; s < 8u; s++) {
            float x = s & 1u ? -a : a, y = s & 2u ? -b : b, z = s & 4u ? -c : c;
            if (((s & 1u) && a == 0.0f) || ((s & 2u) && b == 0.0f) || ((s & 4u) && c == 0.0f))
                continue;
            if (r == 0u)
                ph_put(P, x, y, z);
            else if (r == 1u)
                ph_put(P, z, x, y);
            else
                ph_put(P, y, z, x);
        }
}

static void ph_faces(poly_t *P)
{
    uint32_t i, j, k, m, q;
    for (i = 0; i < P->nv; i++)
        for (j = i + 1u; j < P->nv; j++)
            for (k = j + 1u; k < P->nv; k++) {
                const float *a = P->v[i], *b = P->v[j], *c = P->v[k];
                float ex = b[0] - a[0], ey = b[1] - a[1], ez = b[2] - a[2], gx = c[0] - a[0], gy = c[1] - a[1],
                      gz = c[2] - a[2], n[3], l, d, ctr[3], u[3], w[3], ang[5];
                uint8_t idx[5];
                uint32_t cnt = 0;
                n[0] = ey * gz - ez * gy;
                n[1] = ez * gx - ex * gz;
                n[2] = ex * gy - ey * gx;
                l = n[0] * n[0] + n[1] * n[1] + n[2] * n[2];
                if (l < 1e-6f)
                    continue;
                l = fm_rsqrtf(l);
                n[0] *= l; n[1] *= l; n[2] *= l;
                d = n[0] * a[0] + n[1] * a[1] + n[2] * a[2];
                if (d < 0.0f) {
                    n[0] = -n[0]; n[1] = -n[1]; n[2] = -n[2];
                    d = -d;
                }
                if (d < 1e-3f)
                    continue;
                for (m = 0; m < P->nv; m++)
                    if (n[0] * P->v[m][0] + n[1] * P->v[m][1] + n[2] * P->v[m][2] > d + 1e-3f)
                        break;
                if (m < P->nv)
                    continue;
                for (q = 0; q < P->nf; q++) {    /* (found already, from another three of its corners) */
                    const float *fc = P->c[q];
                    if ((n[0] * fc[0] + n[1] * fc[1] + n[2] * fc[2]) * fm_rsqrtf(fc[0] * fc[0] + fc[1] * fc[1]
                                                                                   + fc[2] * fc[2]) > 0.999f)
                        break;
                }
                if (q < P->nf || P->nf >= PH_F)
                    continue;
                ctr[0] = ctr[1] = ctr[2] = 0.0f;
                for (m = 0; m < P->nv && cnt < 5u; m++)
                    if (fm_fabsf(n[0] * P->v[m][0] + n[1] * P->v[m][1] + n[2] * P->v[m][2] - d) < 1e-3f) {
                        idx[cnt++] = (uint8_t)m;
                        ctr[0] += P->v[m][0]; ctr[1] += P->v[m][1]; ctr[2] += P->v[m][2];
                    }
                ctr[0] /= (float)cnt; ctr[1] /= (float)cnt; ctr[2] /= (float)cnt;
                u[0] = P->v[idx[0]][0] - ctr[0]; u[1] = P->v[idx[0]][1] - ctr[1]; u[2] = P->v[idx[0]][2] - ctr[2];
                w[0] = n[1] * u[2] - n[2] * u[1];
                w[1] = n[2] * u[0] - n[0] * u[2];
                w[2] = n[0] * u[1] - n[1] * u[0];
                for (m = 0; m < cnt; m++) {
                    const float *v = P->v[idx[m]];
                    float px = v[0] - ctr[0], py = v[1] - ctr[1], pz = v[2] - ctr[2];
                    ang[m] = atan2_approx(px * w[0] + py * w[1] + pz * w[2], px * u[0] + py * u[1] + pz * u[2]);
                }
                for (m = 1; m < cnt; m++)        /* in turn round the normal */
                    for (q = m; q > 0u && ang[q - 1u] > ang[q]; q--) {
                        float t = ang[q];
                        uint8_t ti = idx[q];
                        ang[q] = ang[q - 1u]; idx[q] = idx[q - 1u];
                        ang[q - 1u] = t; idx[q - 1u] = ti;
                    }
                P->fn[P->nf] = (uint8_t)cnt;
                for (m = 0; m < cnt; m++)
                    P->f[P->nf][m] = idx[m];
                P->c[P->nf][0] = ctr[0]; P->c[P->nf][1] = ctr[1]; P->c[P->nf][2] = ctr[2];
                P->nf++;
            }
    for (q = 0; q < P->nf; q++)
        for (m = 0; m < P->fn[q]; m++) {
            uint32_t e0 = P->f[q][m], e1 = P->f[q][(m + 1u) % P->fn[q]], lo = e0 < e1 ? e0 : e1, hi = e0 ^ e1 ^ lo;
            for (k = 0; k < P->ne; k++)
                if (P->e[k][0] == lo && P->e[k][1] == hi)
                    break;
            if (k == P->ne && P->ne < PH_E) {
                P->e[P->ne][0] = (uint8_t)lo;
                P->e[P->ne][1] = (uint8_t)hi;
                P->ne++;
            }
        }
}

static void poly_init(void)
{
    const float G1 = 1.6180340f, G0 = 0.6180340f;   /* the golden ratio, its inverse */
    uint32_t i;
    for (i = 0; i < PH_N; i++)
        phd[i].nv = phd[i].nf = phd[i].ne = 0;
    ph_put(&phd[0], 1.0f, 1.0f, 1.0f);       /* tetrahedron */
    ph_put(&phd[0], 1.0f, -1.0f, -1.0f);
    ph_put(&phd[0], -1.0f, 1.0f, -1.0f);
    ph_put(&phd[0], -1.0f, -1.0f, 1.0f);
    ph_signs(&phd[1], 1.0f, 1.0f, 1.0f, 1u); /* cube */
    ph_signs(&phd[2], 1.0f, 0.0f, 0.0f, 3u); /* octahedron */
    ph_signs(&phd[3], 1.0f, 1.0f, 1.0f, 1u); /* dodecahedron */
    ph_signs(&phd[3], 0.0f, G0, G1, 3u);
    ph_signs(&phd[4], 0.0f, 1.0f, G1, 3u);   /* icosahedron */
    for (i = 0; i < PH_N; i++)
        ph_faces(&phd[i]);
}

typedef struct {
    float x, y, z;
} v3_t;

static v3_t turn_xy(const float *v, float s, float cx, float sx, float cy, float sy, float dist)   /* scaled, turned
                                                                                     * about y then x, put at dist */
{
    float x = v[0] * s, y = v[1] * s, z = v[2] * s, x1 = x * cy + z * sy, z1 = z * cy - x * sy;
    v3_t r;
    r.x = x1;
    r.y = y * cx - z1 * sx;
    r.z = y * sx + z1 * cx + dist;
    return r;
}

/* --------------------------------------------------------------- crystal --- */
/* a regular solid (FORM: 4, 6, 8, 12, 20 faces) turning, each face a low pyramid that SPIKE draws out into a star; lit
 * as the solid's, a hue a face */
typedef struct {
    float ax, ay;
} cry_t;
static cry_t cr[2] = {{0.5f, 0.2f}, {0.5f, 0.2f}};

static void crystal_prepare(float dt)
{
    cry_t *T = &cr[LY];
    const poly_t *P = &phd[(uint32_t)SP[3] * PH_N / 128u];
    float R = 0.55f + (float)SP[1] * (0.75f / 127.0f), spike = (float)SP[2] * (0.9f / 127.0f);
    float focal = (float)FB_H * 1.1f, dist = 4.0f, cx, sx, cy, sy, px[PH_V], py[PH_V];
    v3_t p[PH_V];
    uint32_t i, k;
    T->ay = wrap(T->ay + dt * (float)SP[0] * 0.02f, TAU);
    T->ax = wrap(T->ax + dt * (float)SP[0] * 0.009f, TAU);
    cx = fm_cosf(T->ax); sx = fm_sinf(T->ax); cy = fm_cosf(T->ay); sy = fm_sinf(T->ay);
    for (i = 0; i < P->nv; i++) {
        p[i] = turn_xy(P->v[i], R, cx, sx, cy, sy, dist);
        px[i] = (float)CX + p[i].x * focal / p[i].z;
        py[i] = (float)CY - p[i].y * focal / p[i].z;
    }
    pl_n = 0;
    for (i = 0; i < P->nf; i++) {
        const float *c = P->c[i];
        float cl = fm_sqrtf(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]), ap[3], qx, qy;
        v3_t a;
        ap[0] = c[0] * (1.0f + spike / cl);
        ap[1] = c[1] * (1.0f + spike / cl);
        ap[2] = c[2] * (1.0f + spike / cl);
        a = turn_xy(ap, R, cx, sx, cy, sy, dist);
        qx = (float)CX + a.x * focal / a.z;
        qy = (float)CY - a.y * focal / a.z;
        for (k = 0; k < P->fn[i]; k++) {     /* the pyramid's sides, towards the eye */
            uint32_t i1 = P->f[i][k], i2 = P->f[i][(k + 1u) % P->fn[i]];
            float e1x = p[i1].x - a.x, e1y = p[i1].y - a.y, e1z = p[i1].z - a.z, e2x = p[i2].x - a.x,
                  e2y = p[i2].y - a.y, e2z = p[i2].z - a.z;
            float nx = e1y * e2z - e1z * e2y, ny = e1z * e2x - e1x * e2z, nz = e1x * e2y - e1y * e2x, l, zc;
            float tx[3], ty[3];
            if (nx * a.x + ny * a.y + nz * a.z >= 0.0f)
                continue;
            l = (-nx * 0.4f + ny * 0.5f - nz * 0.77f) * fm_rsqrtf(nx * nx + ny * ny + nz * nz + 1e-12f);
            zc = (a.z + p[i1].z + p[i2].z) * (1.0f / 3.0f);
            tx[0] = qx; ty[0] = qy; tx[1] = px[i1]; ty[1] = py[i1]; tx[2] = px[i2]; ty[2] = py[i2];
            pl_add(tx, ty, 2u + (uint32_t)(fm_fabsf(l) * 13.0f), i * 5u + 2u,
                   (uint32_t)fm_clampf((zc - 1.5f) * 12.0f, 0.0f, 63.0f));
        }
    }
    pl_sort();
}

/* ------------------------------------------------------------------ wire --- */
/* a regular solid's edges (FORM), up to six copies one inside the other (COPIES), each turning its own way: whole
 * turns of one phase, so the lot comes round together. Nearer edges brighter and wider */
typedef struct {
    float a;                                 /* round 2 turns: the copies' halves of it whole too */
} wir_t;
static wir_t wi[2];
static const int8_t WIRE_M[6] = {1, -1, 2, -2, 3, -3}, WIRE_K[6] = {1, 2, -1, 3, -2, 1};

static void wire_prepare(float dt)
{
    wir_t *T = &wi[LY];
    const poly_t *P = &phd[(uint32_t)SP[3] * PH_N / 128u];
    float R = 0.8f + (float)SP[1] * (1.0f / 127.0f), focal = (float)FB_H * 1.1f, dist = 4.0f, px[PH_V], py[PH_V];
    v3_t p[PH_V];
    uint32_t copies = 1u + (uint32_t)SP[2] * 6u / 128u, c, i;
    T->a = wrap(T->a + dt * (float)SP[0] * 0.012f, TAU * 2.0f);
    pl_n = 0;
    for (c = 0; c < copies; c++) {
        float ay = T->a * 0.5f * (float)WIRE_M[c], ax = T->a * 0.5f * (float)WIRE_K[c] + 0.4f;
        float s = R * (1.0f - 0.14f * (float)c);
        float cx = fm_cosf(ax), sx = fm_sinf(ax), cy = fm_cosf(ay), sy = fm_sinf(ay);
        for (i = 0; i < P->nv; i++) {
            p[i] = turn_xy(P->v[i], s, cx, sx, cy, sy, dist);
            px[i] = (float)CX + p[i].x * focal / p[i].z;
            py[i] = (float)CY - p[i].y * focal / p[i].z;
        }
        for (i = 0; i < P->ne; i++) {
            uint32_t e0 = P->e[i][0], e1 = P->e[i][1];
            float zc = (p[e0].z + p[e1].z) * 0.5f, fr = fm_clampf((dist - zc) / (2.0f * s) + 0.5f, 0.0f, 1.0f);
            pl_line(px[e0], py[e0], px[e1], py[e1], 1.3f + fr * 0.8f, 4u + (uint32_t)(fr * 11.0f + 0.5f),
                    c * 5u + 1u, (uint32_t)fm_clampf((zc - 2.0f) * 14.0f, 0.0f, 63.0f));
        }
    }
    pl_sort();
}

/* ----------------------------------------------------------------- stars --- */
/* stars streaming out of the middle at the eye: each at a fixed place in a long tube, its distance from the phase
 * (no state but the phase: backwards too), a new place a lap; a streak back along its way (STREAK), a spiral and a
 * spin (TWIST, 64 still). Far ones fade in; at the eye a star is off the screen. The lap is longer than the tube by
 * the longest streak: a star goes round only once its tail has passed the eye too */
#define NST 320u
#define ST_Z 6.0f
#define ST_LAP 8.2f
#define ST_NEAR 0.25f
typedef struct {
    float pos, roll;                         /* pos: round ST_LAP, a lap a turn of it */
    uint32_t lap;
} sta_t;
static sta_t sz_[2];
static float st_o[NST];                      /* each star's place along the tube, 0..1 */

static void stars_init(void)
{
    uint32_t i;
    for (i = 0; i < NST; i++)
        st_o[i] = frand(i, 4242u);
}

static void stars_prepare(float dt)
{
    sta_t *T = &sz_[LY];
    float tw = ((float)SP[1] - 64.0f) * (1.0f / 64.0f), L = 0.12f + (float)SP[3] * (2.0f / 127.0f);
    float focal = (float)FB_H * 1.1f;
    uint32_t n = 32u + (uint32_t)SP[2] * 288u / 127u, i;
    T->pos += dt * (float)SP[0] * 0.035f;
    while (T->pos >= ST_LAP) {
        T->pos -= ST_LAP;
        T->lap++;
    }
    while (T->pos < 0.0f) {
        T->pos += ST_LAP;
        T->lap--;
    }
    T->roll = wrap(T->roll + dt * tw * 1.2f, TAU);
    pl_n = 0;
    for (i = 0; i < n; i++) {
        float q = T->pos + st_o[i] * ST_LAP, z, zt, a, r, ah, at, b, w;
        uint32_t lap = T->lap, salt;
        if (q >= ST_LAP) {
            q -= ST_LAP;
            lap++;
        }
        z = ST_Z - q;                        /* (down to ST_Z - ST_LAP: past the eye, the tail following) */
        zt = z + L;
        if (zt < ST_NEAR)
            continue;
        if (z < ST_NEAR)                     /* (off the screen there: r at least 0.3) */
            z = ST_NEAR;
        salt = lap * 0x2545F491u + 77u;
        a = TAU * frand(i, salt);
        r = fm_sqrtf(0.09f + frand(i, salt + 1u) * 15.9f);
        ah = a + T->roll + tw * z * 0.35f;
        at = a + T->roll + tw * zt * 0.35f;
        b = 1.0f - z * (1.0f / ST_Z);
        w = 1.3f + 1.5f / z;
        pl_line((float)CX + r * fm_cosf(ah) * focal / z, (float)CY - r * fm_sinf(ah) * focal / z,
                (float)CX + r * fm_cosf(at) * focal / zt, (float)CY - r * fm_sinf(at) * focal / zt, w > 5.0f ? 5.0f : w,
                (uint32_t)(fm_minf(1.0f, b * 5.0f) * (3.0f + b * 12.0f) + 0.5f), hash32(i * 31u + lap * 7u),
                (uint32_t)(z * (63.0f / ST_Z)));   /* (the far fifth fading in) */
    }
    pl_sort();
}

/* ------------------------------------------------------------------ city --- */
/* low down an avenue between towers, at night: a grid of lots (avenues two cells wide every six, streets every six
 * along), a building on a lot by a fixed hash (DENSITY its share, HEIGHT their heights), lit windows. Column by
 * column, a ray through the grid near to far: the ground up to each cell's far side, a wall where a lot has a building
 * (its windows by the height of each row on it), its roof if under the eye; fading into the dark. TURN: where the
 * eye looks (64 ahead) */
#define CT_LEN 240                           /* the city's length in cells, round which it repeats (whole blocks) */
#define CT_FAR 28.0f
#define CT_EYE 0.45f
#define CT_HOR 46
typedef struct {
    float z, cy, sy, hs;
    uint32_t dens;
    uint8_t ground[FB_H];                    /* the ground's colour a row (by its distance) */
} cit_t;
static cit_t ct[2];

static void city_prepare(float dt)
{
    cit_t *T = &ct[LY];
    float yaw = ((float)SP[2] - 64.0f) * (0.8f / 64.0f);
    uint32_t y;
    T->z = wrap(T->z + dt * (float)SP[0] * 0.05f, (float)CT_LEN);
    T->cy = fm_cosf(yaw);
    T->sy = fm_sinf(yaw);
    T->hs = 0.2f + (float)SP[1] * (1.6f / 127.0f);
    T->dens = 40u + (uint32_t)SP[3] * 216u / 127u;
    for (y = 0; y < FB_H; y++) {
        T->ground[y] = (uint8_t)((int32_t)y < CT_HOR ? 0u : 1u << 4 | 10u);   /* (the street one shade: FLOOR 1
                                              * keys it whole) */
    }
}

static uint32_t city_lot(const cit_t *T, int32_t ix, int32_t iz, float *h)   /* the building there: its hash; 0 none */
{
    int32_t mx = ((ix % 6) + 6) % 6, mz = ((iz % CT_LEN) + CT_LEN) % CT_LEN;
    uint32_t k;
    if (mx < 2 || mz % 6 == 0)
        return 0;
    k = hash32((uint32_t)(ix & 1023) * 0x9E3779B1u ^ (uint32_t)mz * 0x85EBCA77u);
    if ((k & 255u) >= T->dens)
        return 0;
    *h = (0.35f + (float)(k >> 8 & 255u) * (2.4f / 255.0f)) * T->hs;
    return k | 1u;
}

static void city_cols(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    const cit_t *T = &ct[LY];
    const float focal = (float)FB_H * 1.1f, camx = 1.0f;
    uint32_t x;
    for (x = first_unit(a, part, n); x < b; x += n) {
        float k = ((float)x + 0.5f - (float)CX) / focal, dx = T->sy + T->cy * k, dz = T->cy - T->sy * k;
        float tdx = dx != 0.0f ? fm_fabsf(1.0f / dx) : 1e9f, tdz = dz != 0.0f ? fm_fabsf(1.0f / dz) : 1e9f;
        float camz = T->z, t = 0.0f, tmx, tmz;
        int32_t ix = 1, iz = (int32_t)fm_floorf(camz), sx = dx > 0.0f ? 1 : -1, sz = dz > 0.0f ? 1 : -1;
        int32_t cur = (int32_t)FB_H, y, side = 0;
        uint8_t *col = G + x;
        tmx = dx > 0.0f ? ((float)ix + 1.0f - camx) * tdx : (camx - (float)ix) * tdx;
        tmz = dz > 0.0f ? ((float)iz + 1.0f - camz) * tdz : (camz - (float)iz) * tdz;
        while (cur > 0) {
            float tn = tmx < tmz ? tmx : tmz, h = 0.0f, fog;
            uint32_t bh;
            if (tn > CT_FAR)
                tn = CT_FAR;
            bh = t > 0.05f ? city_lot(T, ix, iz, &h) : 0u;
            if (!bh && tn > 0.02f) {         /* the ground up to the cell's far side (none if the eye is on it) */
                int32_t yg = CT_HOR + (int32_t)(CT_EYE * focal / tn + 0.999f);
                for (y = cur - 1; y >= yg && y >= 0; y--)
                    col[(uint32_t)y * FB_W] = T->ground[y];
                if (yg < cur)
                    cur = yg < 0 ? 0 : yg;
            } else if (bh) {                 /* a wall where the ray comes in, then the roof if under the eye */
                float yt = (float)CT_HOR - (h - CT_EYE) * focal / t, u, rows = t / focal;
                int32_t top = yt < 0.0f ? 0 : (int32_t)(yt + 0.5f), v, dv, wcol, lit;
                uint32_t hue = bh >> 16 & 15u, wall, win, dark, inband;
                fog = 1.0f - t * (1.0f / CT_FAR);
                fog *= fog;
                u = side ? camz + dz * t : camx + dx * t;   /* (along the wall: a side's z, a front's x) */
                u = (u - fm_floorf(u)) * 3.0f;
                wcol = (int32_t)u;
                inband = u - (float)wcol > 0.22f && u - (float)wcol < 0.78f && t < 10.0f;
                {                            /* far off, one even shade; the windows coming in from 10 to 7. The walls
                                              * 2..7, fading to 2 (the far ones FLOOR 2 keys), the lit windows 9..15
                                              * (a FLOOR under 9 keeps them alone) */
                    float wl = 2.0f + fog * (side ? 2.0f : 4.0f), av = wl + fog * 1.5f;
                    float k = fm_clampf((10.0f - t) * (1.0f / 3.0f), 0.0f, 1.0f);
                    wall = (uint32_t)(av + (wl - av) * k + 0.5f);
                    win = (uint32_t)(av + (9.0f + fog * 6.0f - av) * k + 0.5f);
                    dark = (uint32_t)(av + (wl + 1.0f - av) * k + 0.5f);
                }
                v = (int32_t)((CT_EYE + ((float)CT_HOR - ((float)cur - 0.5f)) * rows) * 4.0f * 65536.0f);
                dv = (int32_t)(rows * 4.0f * 65536.0f);
                for (y = cur - 1; y >= top; y--, v += dv) {   /* (up the wall: v, the floors from the ground, Q16) */
                    uint32_t s = wall;
                    if (inband && (v & 0xFFFF) > 0x4000 && (v & 0xFFFF) < 0xC000) {
                        lit = (int32_t)(hash32(bh + (uint32_t)(v >> 16) * 0x632BE5ABu + (uint32_t)wcol * 0x9E3779B9u)
                                        & 3u);
                        s = lit ? win : dark;
                    }
                    col[(uint32_t)y * FB_W] = (uint8_t)((s > 15u ? 15u : s) << 4 | hue);
                }
                if (top < cur)
                    cur = top;
                if (h < CT_EYE && cur > 0) {
                    int32_t yr = CT_HOR + (int32_t)((CT_EYE - h) * focal / tn + 0.999f);
                    uint8_t rc = (uint8_t)((uint32_t)(2.0f + fog * 3.0f + 0.5f) << 4 | hue);
                    for (y = cur - 1; y >= yr && y >= 0; y--)
                        col[(uint32_t)y * FB_W] = rc;
                    if (yr < cur)
                        cur = yr < 0 ? 0 : yr;
                }
            }
            if (tn >= CT_FAR)
                break;
            t = tn;
            if (tmx < tmz) {
                ix += sx;
                tmx += tdx;
                side = 1;
            } else {
                iz += sz;
                tmz += tdz;
                side = 0;
            }
        }
        for (y = 0; y < cur; y++)            /* the sky: dark */
            col[(uint32_t)y * FB_W] = 0;
    }
}

/* --------------------------------------------------------------- contour --- */
/* the level lines of a slowly moving field (three waves across each other, slowly turning, the first bent by the
 * third), on black. LINES how many levels, WIDTH how wide a line (pixels, whatever the slope: where the field is flat
 * no wider), SCALE the waves' size. The higher levels brighter (6..15: a FLOOR takes the lower ones first), each its
 * hue. Per pixel the field here, left of it and above it (the line: how near a level, over how fast the field moves) */
#define CN_MAX 19                            /* (the levels' edges: LINES' most + 1) */
typedef struct {
    float ph[3], rot;
    int32_t ax[3], ay[3], p[3];              /* the waves' table places a pixel across, down (Q8); at pixel 0 */
    int32_t L, w32;                          /* the levels a field unit (Q16); the line's width (1/32 pixels) */
    uint8_t col[CN_MAX + 1];                 /* each level's edge: its shade and hue (0: none) */
} ctr_t;
static ctr_t ctl[2];

static void contour_prepare(float dt)
{
    static const float DIR[3] = {0.0f, 2.1f, 4.2f}, FK[3] = {1.0f, 1.31f, 0.77f}, FS[3] = {1.0f, -0.83f, 0.61f};
    ctr_t *T = &ctl[LY];
    float k = (0.6f + (float)SP[1] * (2.4f / 127.0f)) * (256.0f / (float)FB_W) * 256.0f;   /* 0.6..3 waves across */
    uint32_t i, lines = 3u + (uint32_t)SP[2] * 16u / 128u;   /* 3..18 */
    T->rot = wrap(T->rot + dt * (float)SP[0] * 0.0012f, TAU);
    for (i = 0; i < 3u; i++) {
        float th = DIR[i] + (i == 1u ? -T->rot : T->rot);
        T->ph[i] = wrap(T->ph[i] + dt * (float)SP[0] * 0.25f * FS[i], 256.0f);
        T->ax[i] = (int32_t)(fm_cosf(th) * k * FK[i]);
        T->ay[i] = (int32_t)(fm_sinf(th) * k * FK[i]);
        T->p[i] = (int32_t)(T->ph[i] * 256.0f) - (int32_t)CX * T->ax[i] - (int32_t)CY * T->ay[i];
    }
    T->L = (int32_t)((float)lines * (65536.0f / 768.0f));
    T->w32 = (int32_t)((0.7f + (float)SP[3] * (4.3f / 127.0f)) * 32.0f);
    for (i = 0; i <= CN_MAX; i++)            /* (the edges inside: 1..lines - 1) */
        T->col[i] = i && i < lines ? (uint8_t)((6u + i * 9u / (lines - 1u)) << 4 | (i * 3u & 15u)) : 0u;
}

static inline int32_t sin_q8(int32_t q)     /* the sine at a table place (Q8), 127 a unit (Q8): between the table's
                                              * points (the slope from pixel to pixel smooth) */
{
    uint32_t i = (uint32_t)(q >> 8) & 255u;
    int32_t a = SINT[i], f = q & 255;
    return a * 256 + (SINT[(i + 1u) & 255u] - a) * f;
}

static inline int32_t ctr_v(const int32_t q[3])   /* the field (-381..381, Q8) at the waves' places (Q8) */
{
    int32_t s2 = sin_q8(q[2]);
    return sin_q8(q[0] + (s2 >> 2)) + sin_q8(q[1]) + s2;
}

static int32_t ctr_up[2][FB_W];              /* each part's row above (the field; in RAM, not the pool: read and
                                              * written each pixel) */

static void contour_rows(uint32_t a, uint32_t b, uint32_t part, uint32_t n)   /* (not every n-th row: a part's rows
                                              * together, so the row above is the one before, kept) */
{
    const ctr_t *T = &ctl[LY];
    int32_t *up = ctr_up[part & 1u];
    uint32_t y, x, i, y0 = a + (b - a) * part / n, y1 = a + (b - a) * (part + 1u) / n;
    int32_t q[3];
    if (y0 >= y1)
        return;
    for (i = 0; i < 3u; i++)                 /* (the row above the first: from pixel -1) */
        q[i] = T->p[i] + ((int32_t)y0 - 1) * T->ay[i] - T->ax[i];
    for (x = 0; x < FB_W; x++) {
        for (i = 0; i < 3u; i++)
            q[i] += T->ax[i];
        up[x] = ctr_v(q);
    }
    for (y = y0; y < y1; y++) {
        uint8_t *o = G + y * FB_W;
        int32_t vl;
        for (i = 0; i < 3u; i++)             /* (from pixel -1: the first one's left) */
            q[i] = T->p[i] + (int32_t)y * T->ay[i] - T->ax[i];
        vl = ctr_v(q);
        for (x = 0; x < FB_W; x++) {
            int32_t v, vu, g;
            uint32_t w, r, d;
            for (i = 0; i < 3u; i++)
                q[i] += T->ax[i];
            v = ctr_v(q);
            vu = up[x];
            up[x] = v;
            g = (v > vl ? v - vl : vl - v) + (v > vu ? v - vu : vu - v);   /* (how fast it moves here, a pixel) */
            vl = v;
            w = (uint32_t)(v + 384 * 256) * (uint32_t)T->L >> 8;   /* the levels (Q16) */
            r = w & 0xFFFFu;
            d = r < 32768u ? r : 65536u - r;            /* to the nearest edge */
            o[x] = (int32_t)(d * 64u) < (g * T->L >> 8) * T->w32 ?   /* (nearer than half the width) */
                    T->col[(w >> 16) + (r >= 32768u)] : 0u;
        }
    }
}

/* ----------------------------------------------------------------- cells --- */
/* cells drifting: a point in each square of a grid (SCATTER how far from its middle: 0, the grid itself), circling
 * there; each pixel the nearest point's cell, bright round the point (15 down to 3), black where two cells meet (GAP:
 * the two points about as near). SIZE the squares (zoomed round the middle), each cell its own hue. Per row, the
 * points of the three rows of squares round it; per pixel, the nine round its square */
#define CL_C 20                              /* the squares, across and down (SIZE's smallest: 12 pixels) */
#define CL_R 12
typedef struct {
    float ou, ov, ph;                        /* the drift (squares, round 256); the circling */
    float s;                                 /* the square (pixels) */
    int32_t u0, inv, gap, kq, r0;            /* pixel 0's square (Q16), the squares a pixel (Q16); GAP as the
                                              * squared distances' difference; the shade's fall (Q16); the first
                                              * row's square, as the frame's */
    float v0;                                /* pixel 0's square down */
    uint8_t ns, sx[CL_C + 1], scc[CL_C];     /* the spans across of one column of squares: their first pixels (and
                                              * the end), their columns (the same every row) */
} cel_t;
static cel_t ce[2];
static int16_t cl_px[2][CL_R][CL_C] PLAT_POOL, cl_py[2][CL_R][CL_C] PLAT_POOL;   /* the points (1/16 pixels) */
static uint8_t cl_hue[2][CL_R][CL_C] PLAT_POOL;

static void cells_prepare(float dt)
{
    cel_t *T = &ce[LY];
    float S = 12.0f + (float)SP[1] * (28.0f / 127.0f), sc = (float)SP[3] * (0.72f / 127.0f), u0, v0;
    int32_t c0, r0, r, c;
    T->ou = wrap(T->ou + dt * (float)SP[0] * 0.0045f, 256.0f);
    T->ov = wrap(T->ov + dt * (float)SP[0] * 0.0028f, 256.0f);
    T->ph = wrap(T->ph + dt * (float)SP[0] * 0.02f, TAU * 5.0f);   /* (5 turns: the 0.8 times a turn
                                              * down whole too) */
    T->s = S;
    u0 = T->ou - (float)CX / S;
    v0 = T->ov - (float)CY / S;
    c0 = (int32_t)fm_floorf(u0) - 1;
    r0 = (int32_t)fm_floorf(v0) - 1;
    T->u0 = (int32_t)((u0 - (float)c0) * 65536.0f);   /* (from the first column) */
    T->v0 = v0 - (float)r0;
    T->r0 = r0;
    T->inv = (int32_t)(65536.0f / S);
    T->gap = (int32_t)(2.0f * S * 16.0f * ((float)SP[2] * (4.0f / 127.0f)) * 16.0f);
    T->kq = (int32_t)(12.0f * 65536.0f / (0.25f * S * S * 256.0f));   /* (3 half a square out) */
    {
        int32_t u = T->u0 + T->inv / 2, prev = -1;
        uint32_t x, ns = 0;
        for (x = 0; x < FB_W; x++, u += T->inv) {
            c = u >> 16;
            c = c < 1 ? 1 : c > CL_C - 2 ? CL_C - 2 : c;
            if (c != prev) {
                T->sx[ns] = (uint8_t)x;
                T->scc[ns++] = (uint8_t)c;
                prev = c;
            }
        }
        T->sx[ns] = FB_W;
        T->ns = (uint8_t)ns;
    }
    for (r = 0; r < CL_R; r++)
        for (c = 0; c < CL_C; c++) {
            uint32_t gi = (uint32_t)(c0 + c) & 255u, gj = (uint32_t)(r0 + r) & 255u;
            uint32_t h = hash32(gi * 0x9E3779B1u ^ gj * 0x85EBCA77u);
            float a = T->ph + (float)(h >> 20 & 255u) * (TAU / 256.0f);
            float px = (float)(c0 + c) + 0.5f + sc * ((float)(h & 255u) * (1.0f / 256.0f) - 0.5f)
                       + 0.12f * fm_cosf(a);
            float py = (float)(r0 + r) + 0.5f + sc * ((float)(h >> 8 & 255u) * (1.0f / 256.0f) - 0.5f)
                       + 0.12f * fm_sinf(a * 0.8f + 1.0f);
            cl_px[LY][r][c] = (int16_t)(((px - T->ou) * S + (float)CX) * 16.0f);
            cl_py[LY][r][c] = (int16_t)(((py - T->ov) * S + (float)CY) * 16.0f);
            cl_hue[LY][r][c] = (uint8_t)(h >> 28);
        }
}

static void cells_rows(uint32_t a, uint32_t b, uint32_t part, uint32_t n)   /* each pixel the nearest of the 9
                                              * points round its square, as far from the next as GAP: over a span
                                              * (one column of squares) only those that can be (a point at least GAP
                                              * farther than the middle one at both its ends is all across it: the
                                              * squares' difference is straight in x) */
{
    const cel_t *T = &ce[LY];
    const int16_t(*PX)[CL_C] = cl_px[LY], (*PY)[CL_C] = cl_py[LY];
    int32_t marg = T->gap > 0 ? T->gap : 1;
    uint32_t y, x;
    for (y = first_unit(a, part, n); y < b; y += n) {
        uint8_t *o = G + y * FB_W;
        int32_t r = (int32_t)(T->v0 + ((float)y + 0.5f) / T->s), y16 = (int32_t)y * 16 + 8;
        int32_t dy2[3][CL_C], k, c;
        uint32_t sp;
        if (r < 1)
            r = 1;
        if (r > CL_R - 2)
            r = CL_R - 2;
        for (k = 0; k < 3; k++)              /* (the three rows' points: how far down from here, squared) */
            for (c = 0; c < CL_C; c++) {
                int32_t d = PY[r - 1 + k][c] - y16;
                dy2[k][c] = d * d;
            }
        for (sp = 0; sp < T->ns; sp++) {
            int32_t cc = T->scc[sp], X0 = (int32_t)T->sx[sp] * 16 + 8, X1 = (int32_t)T->sx[sp + 1] * 16 - 8;
            int32_t cx[9], cd[9], e0 = PX[r][cc] - X0, e1 = PX[r][cc] - X1;
            uint32_t R0 = (uint32_t)(e0 * e0 + dy2[1][cc]), R1 = (uint32_t)(e1 * e1 + dy2[1][cc]), m = 0, j;
            uint8_t ch[9];
            for (k = 0; k < 3; k++)          /* (the order kept: of two as near, the first) */
                for (c = cc - 1; c <= cc + 1; c++) {
                    int32_t p = PX[r - 1 + k][c], f0 = p - X0, f1 = p - X1;
                    if ((int32_t)((uint32_t)(f0 * f0 + dy2[k][c]) - R0) < marg ||
                        (int32_t)((uint32_t)(f1 * f1 + dy2[k][c]) - R1) < marg) {
                        cx[m] = p;
                        cd[m] = dy2[k][c];
                        ch[m++] = cl_hue[LY][r - 1 + k][c];
                    }
                }
            for (x = T->sx[sp]; x < T->sx[sp + 1]; x++) {
                int32_t x16 = (int32_t)x * 16 + 8, s;
                uint32_t d1 = 0x7FFFFFFFu, d2 = 0x7FFFFFFFu, bi = 0;   /* (one left: the second far) */
                if (T->gap > 0) {
                    for (j = 0; j < m; j++) {
                        int32_t dx = cx[j] - x16;
                        uint32_t d = (uint32_t)(dx * dx + cd[j]);
                        if (d < d1) {
                            d2 = d1;
                            d1 = d;
                            bi = j;
                        } else if (d < d2)
                            d2 = d;
                    }
                    if ((int32_t)(d2 - d1) < T->gap) {
                        o[x] = 0u;
                        continue;
                    }
                } else                       /* (GAP 0: never a gap, the nearest only) */
                    for (j = 0; j < m; j++) {
                        int32_t dx = cx[j] - x16;
                        uint32_t d = (uint32_t)(dx * dx + cd[j]);
                        if (d < d1) {
                            d1 = d;
                            bi = j;
                        }
                    }
                s = 15 - (int32_t)(d1 * (uint32_t)T->kq >> 16);
                o[x] = (uint8_t)((uint32_t)(s < 3 ? 3 : s) << 4 | ch[bi]);
            }
        }
    }
}

/* ----------------------------------------------------------------- polar --- */
/* a quarter of the picture's pixels (their centres lie even about the middle), each one's angle from across towards
 * down (65536 a turn: 0..16383 here) and its distance (1/16 pixels): SPIRAL. The other quarters by mirror */
#define PQ_W (FB_W / 2u)
#define PQ_H (FB_H / 2u)
static uint16_t pq_ang[PQ_H][PQ_W] PLAT_POOL, pq_r[PQ_H][PQ_W] PLAT_POOL;

static void polar_init(void)
{
    uint32_t x, y;
    for (y = 0; y < PQ_H; y++)
        for (x = 0; x < PQ_W; x++) {
            float dx = (float)x + 0.5f, dy = (float)y + 0.5f, a = atan2_approx(dy, dx) * (65536.0f / TAU);
            pq_ang[y][x] = (uint16_t)(a > 16383.0f ? 16383.0f : a + 0.5f);
            pq_r[y][x] = (uint16_t)(fm_sqrtf(dx * dx + dy * dy) * 16.0f + 0.5f);
        }
}

#include "shapes.c"
#include "more.c"
#include "depth.c"

/* ------------------------------------------------------------------- post --- */
static uint8_t colmap[FB_W * 2u], rowmap[FB_H];   /* out -> POST_IN (colmap twice: a torn row wraps) */
static uint8_t col_id[FB_W];                 /* (a line's: as it is) */
static float rp_ph;                          /* the ripple's wave, round 256 */
#define PO_KV 4608u                          /* POLAR: a distance (1/16 pixels) -> rows, Q16 (80 pixels out: all 90) */
static uint8_t pq_v[PQ_H][PQ_W];             /* POLAR: a quarter's pixels' rows up from the foot (pq_r through PO_KV,
                                              * at most the last: rb_init; not in the pool, which keeps its 8 KB) */
static struct {
    uint32_t on, dec_int, dec_frac, glitch, ripple, rph, edge, polar, pinv;
    uint8_t walk[16];                        /* the trails' hue walk this frame: a hue -> the next (split: in its
                                              * layer's) */
    int32_t ax, ay;                          /* the feedback's warp, Q16: cos / zoom, sin / zoom */
    uint8_t ext[16];                         /* the fraction dithered this frame: a Bayer place fades one more */
} po;
static const uint8_t BAYER[16] = {0, 128, 32, 160, 192, 64, 224, 96, 48, 176, 16, 144, 240, 112, 208, 80};
static uint8_t po_fade[2][256];              /* the trails: a pixel of the last frame as it comes back (faded, its hue
                                              * walked), by the dither's one more or not */
static int32_t mx_c = 256, mx_s;              /* WARP's push turned (ANGLE): cos, sin, Q8 */
static uint8_t mix_ha[16], mix_hb[16];       /* rb_mix: a hue of A's, of B's, as drawn (B's turned by B HUE; split:
                                              * A's into 0..11, B's into 12..15) */
/* split (B in its own palette): A keeps 12 of its 16 colours, B has 4. A's 2, 6, 10, 14 left out, drawn as the
 * colour two before (a palette of twos, alternate colours, still exact); B's 0, 5, 10, 15 (two of each alternate),
 * each hue drawn as the nearest of them of its own alternate (round the ends) */
const uint8_t RB_SPLIT_HUE[16] = {0, 1, 3, 4, 5, 7, 8, 9, 11, 12, 13, 15, 0, 5, 10, 15};
const uint8_t RB_SPLIT_OF_A[16] = {0, 1, 0, 2, 3, 4, 3, 5, 6, 7, 6, 8, 9, 10, 9, 11};
static const uint8_t SPLIT_OF_B[16] = {12, 15, 12, 13, 12, 13, 14, 13, 14, 13, 14, 15, 14, 15, 12, 15};

static uint32_t walk_step(uint32_t m, uint32_t n, uint32_t f)   /* hues of n stepped in frame f (of 16) at m 16ths a
                                                                * frame: as far round as 16 would go */
{
    return (m * n * (f + 1u)) / 16u - (m * n * f) / 16u;
}

static void axis_map(uint8_t *m, uint32_t len, uint32_t mir, uint32_t blk, int32_t zq, int32_t off, uint32_t tiles)
{                                            /* one axis: tiles, mirror, mosaic, punch (zq Q12, >= 4096), moved by off
                                              * (round the edge, |off| < len) */
    uint32_t i, c = len / 2u;
    for (i = 0; i < len; i++) {
        uint32_t t = i * tiles % len, s = mir && t >= c ? len - 1u - t : t;
        int32_t z;
        if (blk > 1u)
            s -= s % blk;
        z = (int32_t)c + (((int32_t)s - (int32_t)c) * 4096) / zq;
        z = (z < 0 ? 0 : z >= (int32_t)len ? (int32_t)len - 1 : z) + off;
        m[i] = (uint8_t)(z < 0 ? z + (int32_t)len : z >= (int32_t)len ? z - (int32_t)len : z);
    }
}

static void src_prepare(float dt)
{
    switch (CUR) {
    case SRC_TUNNEL: tunnel_prepare(dt); break;
    case SRC_PLASMA: plasma_prepare(dt); break;
    case SRC_TERRAIN: terrain_prepare(dt); break;
    case SRC_SOLID: solid_prepare(dt); break;
    case SRC_GRID: grid_prepare(dt); break;
    case SRC_SHARDS: shards_prepare(dt); break;
    case SRC_GATES: gates_prepare(dt); break;
    case SRC_TILES: tiles_prepare(dt); break;
    case SRC_CITY: city_prepare(dt); break;
    case SRC_RASTER: raster_prepare(dt); break;
    case SRC_STARS: stars_prepare(dt); break;
    case SRC_CONTOUR: contour_prepare(dt); break;
    case SRC_CELLS: cells_prepare(dt); break;
    case SRC_CRYSTAL: crystal_prepare(dt); break;
    case SRC_WIRE: wire_prepare(dt); break;
    case SRC_WAVES: waves_prepare(dt); break;
    case SRC_ROAD: road_prepare(dt); break;
    case SRC_SEA: sea_prepare(dt); break;
    case SRC_CHECKER: checker_prepare(dt); break;
    case SRC_PILLARS: pillars_prepare(dt); break;
    case SRC_DEBRIS: debris_prepare(dt); break;
    case SRC_RIBBON: ribbon_prepare(dt); break;
    case SRC_SLABS: slabs_prepare(dt); break;
    case SRC_DOTS: dots_prepare(dt); break;
    case SRC_KNOT: knot_prepare(dt); break;
    case SRC_BLOB: blob_prepare(dt); break;
    case SRC_CUBES: cubes_prepare(dt); break;
    case SRC_HELIX: helix_prepare(dt); break;
    case SRC_BARS: bars_prepare(dt); break;
    case SRC_SCOPE: scope_prepare(dt); break;
    case SRC_PULSE: pulse_prepare(dt); break;
    case SRC_LASER: laser_prepare(dt); break;
    case SRC_SPIRAL: spiral_prepare(dt); break;
    case SRC_MANDALA: mandala_prepare(dt); break;
    case SRC_BLOCKS: blocks_prepare(dt); break;
    case SRC_CONFETTI: confetti_prepare(dt); break;
    default: break;
    }
}

static void layer(uint32_t ly, uint32_t src, const uint8_t *sp, uint8_t *buf)   /* the next rb_gen's layer */
{
    LY = ly;
    CUR = src;
    SP = sp;
    G = buf;
    src_prepare(DT);
}

void rb_prepare(const rb_frame_t *f, uint8_t *out, const uint8_t *prev)
{
    float dt = f->dt, zf, rf;
    uint32_t blk, i;
    int32_t zq;
    if (dt > 0.5f)                           /* (a long frame: no leap) */
        dt = 0.5f;
    if (dt < -0.5f)
        dt = -0.5f;
    F = *f;
    OUT = out;
    PREV = prev;
    DT = dt;
    POST_IN = rb_genbuf;
    layer(0u, F.src, F.sp, rb_genbuf);
    blk = F.mosaic ? 1u + F.mosaic / 16u : 1u;
    zq = 4096 + F.punch * 48;                /* up to 2.5 x */
    {
        uint32_t tl = 1u + (F.tile < 3u ? F.tile : 3u);
        axis_map(colmap, FB_W, F.mirror & 1u, blk, zq, F.shake_x, tl);
        axis_map(rowmap, FB_H, F.mirror & 2u, blk, zq, F.shake_y, tl);
    }
    for (i = 0; i < FB_W; i++)
        colmap[FB_W + i] = colmap[i];
    po.glitch = F.glitch;
    rp_ph = wrap(rp_ph + dt * 60.0f, 256.0f);   /* (a slow wave: a turn in 4 s at SPEED's 1) */
    po.ripple = F.ripple * 20u / 127u;       /* (as far as 20 pixels) */
    po.rph = (uint32_t)rp_ph & 255u;
    po.edge = F.edge + (F.edge >> 6);        /* (0..128) */
    {                                        /* (0..128 either way: under 64 the top in the middle) */
        uint32_t a = F.polar < 64u ? 64u - F.polar : F.polar - 64u;
        po.polar = a * 128u / 63u > 128u ? 128u : a * 128u / 63u;
        po.pinv = F.polar < 64u;
    }
    po.on = F.fb_amt != 0;
    {                                        /* the fade a frame, in 1/256 shade: long trails at 127 */
        uint32_t d = (128u - F.fb_amt) * 1024u / 128u;
        po.dec_int = d >> 8;
        po.dec_frac = d & 255u;
    }
    {                                        /* the trails' hue walk: -3..3 hues a frame (split: as far round A's
                                              * 12 and B's 4 as over 16, the frame's share) */
        int32_t hs = ((int32_t)F.fb_hue - 64) / 21;
        uint32_t m = (uint32_t)(hs < 0 ? -hs : hs), f = F.frame & 15u, sa = walk_step(m, RB_SPLIT_A, f) % RB_SPLIT_A,
                 sb = walk_step(m, 16u - RB_SPLIT_A, f) % (16u - RB_SPLIT_A);
        if (hs < 0)
            sa = (RB_SPLIT_A - sa) % RB_SPLIT_A, sb = (16u - RB_SPLIT_A - sb) % (16u - RB_SPLIT_A);
        for (i = 0; i < 16u; i++)
            po.walk[i] = (uint8_t)(!F.split ? (i + (uint32_t)hs) & 15u
                                   : i < RB_SPLIT_A ? (i + sa) % RB_SPLIT_A
                                                    : RB_SPLIT_A + (i - RB_SPLIT_A + sb) % (16u - RB_SPLIT_A));
    }
    if (po.on) {                             /* (the trails' fade and walk for each pixel value, once a frame) */
        uint32_t off = F.frame * 37u & 255u, e, v;
        for (i = 0; i < 16u; i++)
            po.ext[i] = ((BAYER[i] + off) & 255u) < po.dec_frac;
        for (e = 0; e < 2u; e++)
            for (v = 0; v < 256u; v++) {
                uint32_t s = v >> 4, d = po.dec_int + e;
                po_fade[e][v] = (uint8_t)(s > d ? (s - d) << 4 | po.walk[v & 15u] : 0u);
            }
    }
    {                                        /* WARP: ANGLE, a turn over 0..127 (0: as it was, exactly) */
        float an = (float)F.angle * (6.2831853f / 128.0f);
        mx_c = F.angle ? (int32_t)(fm_cosf(an) * 256.0f + (fm_cosf(an) < 0.0f ? -0.5f : 0.5f)) : 256;
        mx_s = F.angle ? (int32_t)(fm_sinf(an) * 256.0f + (fm_sinf(an) < 0.0f ? -0.5f : 0.5f)) : 0;
    }
    for (i = 0; i < 16u; i++) {              /* rb_mix's hues: A's, B's (turned) */
        mix_ha[i] = (uint8_t)(F.split ? RB_SPLIT_OF_A[i] : i);
        mix_hb[i] = (uint8_t)(F.split ? SPLIT_OF_B[(i + F.hue_b) & 15u] : (i + F.hue_b) & 15u);
    }
    zf = 1.0f + ((float)F.fb_zoom - 64.0f) * (0.06f / 64.0f);
    rf = ((float)F.fb_rot - 64.0f) * (0.05f / 64.0f);
    po.ax = (int32_t)(fm_cosf(rf) / zf * 65536.0f);
    po.ay = (int32_t)(fm_sinf(rf) / zf * 65536.0f);
}

int rb_layer_b(void)
{
    if (F.src_b >= SRC_N || !F.mix)          /* (no amount: A alone, B not drawn) */
        return 0;
    layer(1u, F.src_b, F.sp_b, genbuf_b);
    POST_IN = genbuf_b;
    return 1;
}

void rb_peek(uint32_t layer, uint8_t *out, uint32_t w, uint32_t h)
{
    const uint8_t *src = layer ? genbuf_b : rb_genbuf, *hm = layer ? mix_hb : mix_ha;
    uint32_t x, y;
    for (y = 0; y < h; y++) {                /* (each its place's middle pixel) */
        const uint8_t *r = src + (2u * y + 1u) * FB_H / (2u * h) * FB_W;
        for (x = 0; x < w; x++) {
            uint32_t v = r[(2u * x + 1u) * FB_W / (2u * w)];
            *out++ = (uint8_t)((v & 0xF0u) | hm[v & 15u]);
        }
    }
}

const uint8_t *rb_hue_map(uint32_t layer) { return layer ? mix_hb : mix_ha; }

uint32_t rb_units(void) { return CUR == SRC_TERRAIN || CUR == SRC_CITY || CUR == SRC_RASTER ? FB_W : FB_H; }
uint32_t rb_round(void) { return CUR == SRC_TERRAIN || CUR == SRC_CITY || CUR == SRC_RASTER ? 40u : 15u; }

void rb_gen(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    switch (CUR) {
    case SRC_TUNNEL: tunnel_rows(a, b, part, n); break;
    case SRC_PLASMA: plasma_rows(a, b, part, n); break;
    case SRC_TERRAIN: terrain_cols(a, b, part, n); break;
    case SRC_SOLID: solid_rows(a, b, part, n); break;
    case SRC_GRID: grid_rows(a, b, part, n); break;
    case SRC_SHARDS:
    case SRC_GATES:
    case SRC_TILES:
    case SRC_STARS:
    case SRC_CRYSTAL:
    case SRC_WIRE:
    case SRC_KNOT:
    case SRC_BLOB:
    case SRC_CUBES:
    case SRC_HELIX:
    case SRC_BARS:
    case SRC_SCOPE:
    case SRC_PULSE:
    case SRC_LASER:
    case SRC_MANDALA:
    case SRC_CONFETTI:
    case SRC_PILLARS:
    case SRC_DEBRIS:
    case SRC_RIBBON:
    case SRC_SLABS: poly_rows(a, b, part, n); break;
    case SRC_CITY: city_cols(a, b, part, n); break;
    case SRC_RASTER: raster_cols(a, b, part, n); break;
    case SRC_CONTOUR: contour_rows(a, b, part, n); break;
    case SRC_CELLS: cells_rows(a, b, part, n); break;
    case SRC_WAVES: waves_rows(a, b, part, n); break;
    case SRC_ROAD: road_rows(a, b, part, n); break;
    case SRC_SEA: sea_rows(a, b, part, n); break;
    case SRC_CHECKER: checker_rows(a, b, part, n); break;
    case SRC_DOTS: dots_rows(a, b, part, n); break;
    case SRC_SPIRAL: spiral_rows(a, b, part, n); break;
    case SRC_BLOCKS: blocks_rows(a, b, part, n); break;
    default: break;
    }
}

/* A and B together, into B's buffer (each pixel reads B only there, A anywhere: rows on both cores at once are safe).
 * A in front, B behind: the amount how much of B comes in (0: A alone); FLOOR the shades taken as black (B's, but
 * KEY's: A's dark its holes, B in them; OVER: B in front, its dark the holes, A in them). BAND (KEY, OVER): B only in
 * so many shades from FLOOR (KEY: A's FLOOR and down, OVER: B's over FLOOR and up; 0 all) */
void rb_mix(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    uint32_t y, x, amt = F.mix + 1u, hb = F.hue_b & 15u, fl = F.floor, am = 128u - amt;   /* 1..128 */
    uint32_t lo = F.band && F.band <= fl ? fl + 1u - F.band : 0u, hi = F.band ? fl + F.band : 15u;   /* (KEY's holes
                                              * lo..FLOOR; OVER's B over FLOOR..hi) */
    const uint8_t *ha = mix_ha, *hbt = mix_hb;
#define B_SH(vb) ((vb) >> 4 > fl ? (vb) >> 4 : 0u)   /* (B's shade, FLOOR's black) */
    for (y = first_unit(a, part, n); y < b; y += n) {
        const uint8_t *ra = rb_genbuf + y * FB_W;
        uint8_t *rv = genbuf_b + y * FB_W;
        switch (F.blend) {
        case BL_LIGHTEN:                     /* the brighter wins */
            for (x = 0; x < FB_W; x++) {
                uint32_t va = ra[x], vb = rv[x], sb = B_SH(vb) * amt >> 7;
                rv[x] = (uint8_t)(sb > va >> 4 ? sb << 4 | hbt[vb & 15u] : (va & 0xF0u) | ha[va & 15u]);
            }
            break;
        case BL_ADD:                         /* the shades added; the hue the brighter's */
            for (x = 0; x < FB_W; x++) {
                uint32_t va = ra[x], vb = rv[x], sa = va >> 4, sb = B_SH(vb) * amt >> 7, s = sa + sb;
                rv[x] = (uint8_t)((s > 15u ? 15u : s) << 4 | (sb > sa ? hbt[vb & 15u] : ha[va & 15u]));
            }
            break;
        case BL_DIFF:                        /* the shades apart: where they match, black */
            for (x = 0; x < FB_W; x++) {
                uint32_t va = ra[x], vb = rv[x], sa = va >> 4, sb = B_SH(vb) * amt >> 7;
                rv[x] = (uint8_t)((sa > sb ? sa - sb : sb - sa) << 4 | (sb > sa ? hbt[vb & 15u] : ha[va & 15u]));
            }
            break;
        case BL_KEY:                         /* A's dark (FLOOR) its holes: B comes up in them as A's dark goes */
            for (x = 0; x < FB_W; x++) {
                uint32_t va = ra[x], vb = rv[x], sa = va >> 4, sb, s2;
                if (sa > fl || sa < lo) {
                    rv[x] = (uint8_t)((va & 0xF0u) | ha[va & 15u]);
                    continue;
                }
                sb = (vb >> 4) * amt >> 7;
                s2 = sa * am >> 7;
                rv[x] = (uint8_t)(sb >= s2 ? sb << 4 | hbt[vb & 15u] : s2 << 4 | ha[va & 15u]);
            }
            break;
        case BL_OVER:                        /* B in front, its dark (FLOOR) holes showing A: the rest of it comes
                                              * up over A as A there goes */
            for (x = 0; x < FB_W; x++) {
                uint32_t va = ra[x], vb = rv[x], sb = vb >> 4, s2;
                if (sb <= fl || sb > hi) {
                    rv[x] = (uint8_t)((va & 0xF0u) | ha[va & 15u]);
                    continue;
                }
                sb = sb * amt >> 7;
                s2 = (va >> 4) * am >> 7;
                rv[x] = (uint8_t)(sb >= s2 ? sb << 4 | hbt[vb & 15u] : s2 << 4 | ha[va & 15u]);
            }
            break;
        case BL_MASK:                        /* B's dark parts darken A */
            for (x = 0; x < FB_W; x++) {
                uint32_t va = ra[x], m = 15u - ((15u - B_SH(rv[x])) * amt >> 7);
                rv[x] = (uint8_t)(((va >> 4) * m * 17u + 128u) >> 8 << 4 | (va & 15u));
            }
            break;
        case BL_WARP:                        /* A pushed by B's brightness: across by it, up or down by B's hue (that
                                              * turned by ANGLE) */
            for (x = 0; x < FB_W; x++) {
                uint32_t vb = rv[x], d = B_SH(vb) * amt;
                int32_t px = (int32_t)(d >> 6), py = ((int32_t)d * ((int32_t)((vb + hb) & 15u) - 8)) >> 10;   /* 0..30
                                              * across, -15..14 down */
                int32_t ax = (int32_t)x + ((px * mx_c - py * mx_s) >> 8), ay = (int32_t)y + ((px * mx_s + py * mx_c) >> 8);
                ax += ax < 0 ? (int32_t)FB_W : ax >= (int32_t)FB_W ? -(int32_t)FB_W : 0;   /* (a push under a
                                              * screen: once round) */
                ay += ay < 0 ? (int32_t)FB_H : ay >= (int32_t)FB_H ? -(int32_t)FB_H : 0;
                rv[x] = rb_genbuf[(uint32_t)ay * FB_W + (uint32_t)ax];
            }
            break;
        default:                             /* BL_TINT: A's shades, its hues turned by B's brightness (SPREAD how far) */
            for (x = 0; x < FB_W; x++) {
                uint32_t va = ra[x];
                rv[x] = (uint8_t)((va & 0xF0u) | ((va + (B_SH(rv[x]) * amt * (F.spread + 1u) >> 12)) & 15u));
            }
            break;
        }
    }
#undef B_SH
}

/* a row of the picture through POLAR and EDGE: each pixel where it comes from (round the ring: the angle across, the
 * distance up from the foot (inside out: down from the top); across it down the right side and back up the left, mirrored, so no seam; some of the
 * way: as much of the way), then through the axes' maps; its outline the
 * difference from the pixels right of it and under it there, the brighter one's hue */
static void post_line(uint32_t y, const uint8_t *cm, uint8_t *line)
{
    uint32_t x, lower = y >= CY, j = lower ? y - CY : CY - 1u - y, pinv = po.pinv;
    uint32_t neg = lower ? 0u : ~0u;         /* (the angle's part from the row: added under the middle, taken away
                                              * above it) */
    const uint16_t *ra = pq_ang[j];
    const uint8_t *rv = pq_v[j];
    int32_t pa = (int32_t)po.polar, ea = (int32_t)po.edge;
    for (x = 0; x < FB_W; x++) {
        int32_t u = (int32_t)x, v = (int32_t)y;
        uint32_t row, col, idx, gv;
        if (pa) {
            /* the angle across the picture, half a turn each way (0..32767): from the top down the right side,
             * up the left one back to it */
            uint32_t h = x >= CX, i = h ? x - CX : CX - 1u - x;
            uint32_t half = (h ? 16384u : 16383u) + (((uint32_t)ra[i] ^ neg) - neg);
            int32_t pu = (int32_t)(half * FB_W >> 15), pv = rv[i];
            if (!pinv)                       /* (the foot in the middle; inside out, the top) */
                pv = (int32_t)FB_H - 1 - pv;
            if (pa == 128) {                 /* (all the way: no part of where it was) */
                u = pu;
                v = pv;
            } else {
                u += (pu - u) * pa / 128;
                v += (pv - v) * pa / 128;
            }
        }
        row = rowmap[v];
        col = cm[u];
        idx = row * FB_W + col;
        gv = POST_IN[idx];
        if (ea) {
            uint32_t g1 = POST_IN[col + 1u < FB_W ? idx + 1u : idx], g2 = POST_IN[row + 1u < FB_H ? idx + FB_W : idx];
            int32_t s0 = (int32_t)(gv >> 4), s1 = (int32_t)(g1 >> 4), s2 = (int32_t)(g2 >> 4);
            int32_t e = (s0 > s1 ? s0 - s1 : s1 - s0) + (s0 > s2 ? s0 - s2 : s2 - s0), so;
            uint32_t hue = s1 > s0 && s1 >= s2 ? g1 & 15u : s2 > s0 ? g2 & 15u : gv & 15u;
            e = e * 2 > 15 ? 15 : e * 2;
            so = ea == 128 ? e : s0 + (e - s0) * ea / 128;
            gv = (uint32_t)so << 4 | hue;
        }
        line[x] = (uint8_t)gv;
    }
}

void rb_post(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    uint32_t y, x;
    uint8_t line[FB_W];
    for (y = first_unit(a, part, n); y < b; y += n) {
        const uint8_t *g = POST_IN + rowmap[y] * FB_W, *cm = colmap;
        uint8_t *o = OUT + y * FB_W;
        uint32_t slide = 0;
        if (po.glitch) {                     /* torn: this row slid sideways, more rows and further with more */
            uint32_t h = hash32(y / 3u * 977u + F.frame / 2u * 131u);
            if ((h & 127u) < po.glitch)
                slide = (h >> 8) % (po.glitch / 2u + 2u) * 2u % FB_W;
        }
        if (po.ripple) {                     /* bent: a slow wave down the rows */
            int32_t r = (int32_t)SINT[(y * 5u + po.rph) & 255u] * (int32_t)po.ripple / 127;
            slide = (slide + (uint32_t)(r + (int32_t)FB_W)) % FB_W;
        }
        cm += slide;
        if (po.polar || po.edge) {           /* (then as it is; no trails: straight into the frame) */
            if (!po.on) {
                post_line(y, cm, o);
                continue;
            }
            post_line(y, cm, line);
            g = line;
            cm = col_id;
        }
        if (!po.on) {
            for (x = 0; x < FB_W; x++)
                o[x] = g[cm[x]];
            continue;
        }
        {
            int32_t ry = (int32_t)y - (int32_t)CY, rx = -(int32_t)CX;
            int32_t qx = ((int32_t)CX << 16) + rx * po.ax - ry * po.ay + 32768;
            int32_t qy = ((int32_t)CY << 16) + rx * po.ay + ry * po.ax + 32768;
            const uint8_t *e = po.ext + (y & 3u) * 4u, *fd[4];
            fd[0] = po_fade[e[0]];
            fd[1] = po_fade[e[1]];
            fd[2] = po_fade[e[2]];
            fd[3] = po_fade[e[3]];
            if (po.ax == 65536 && po.ay == 0) {   /* (not zoomed nor turned: the same pixel of the last frame) */
                const uint8_t *pr = PREV + y * FB_W;
                for (x = 0; x < FB_W; x++) {
                    uint32_t gv = g[cm[x]], fv = fd[x & 3u][pr[x]];
                    o[x] = (uint8_t)((gv >> 4) >= (fv >> 4) ? gv : fv);
                }
                continue;
            }
            for (x = 0; x < FB_W; x++) {
                uint32_t gv = g[cm[x]], px = (uint32_t)(qx >> 16), py = (uint32_t)(qy >> 16), fv = 0;
                if (px < FB_W && py < FB_H)
                    fv = fd[x & 3u][PREV[py * FB_W + px]];
                o[x] = (uint8_t)((gv >> 4) >= (fv >> 4) ? gv : fv);
                qx += po.ax;
                qy += po.ay;
            }
        }
    }
}

void rb_init(void)
{
    uint32_t i;
    for (i = 0; i < 256u; i++)
        SINT[i] = (int8_t)(fm_sinf((float)i * (6.2831853f / 256.0f)) * 127.0f);
    for (i = 0; i < FB_W; i++)
        col_id[i] = (uint8_t)i;
    tunnel_init();
    terrain_init();
    solid_init();
    shards_init();
    poly_init();
    stars_init();
    polar_init();
    {
        uint32_t x, y;
        for (y = 0; y < PQ_H; y++)
            for (x = 0; x < PQ_W; x++) {
                uint32_t r = pq_r[y][x] * PO_KV >> 16;
                pq_v[y][x] = (uint8_t)(r > FB_H - 1u ? FB_H - 1u : r);
            }
    }
    spiral_init();
    blob_init();
}
