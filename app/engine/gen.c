/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 hacha */
/* Rasterbloom's sources, the layers and the post pass (rb.h). The sources draw into rb_genbuf (layer B into its own
 * buffer, then the two mixed there); the post pass reads that through a column map and a row map (mirror, mosaic and
 * the punch's zoom are each one axis at a time), tears rows sideways (glitch) and lays the result over the last frame,
 * warped and fading (feedback): the brighter of the two wins, so trails stay behind what moves. Float for the frame's set-up (the FPU, single precision: fastmath.h), integers per
 * pixel; no 64-bit products (base/bsp/docs/CPU.md), no libc (the device has none). */
#include <stdint.h>
#include "plat.h"
#include "fastmath.h"
#include "rb.h"

const char *const SRC_NAME[SRC_N] = {"TUNNEL", "PLASMA", "TERRAIN", "SOLID", "GRID", "WAVES"};
const char *const SRC_KNOB[SRC_N][4] = {
    {"SPEED", "TWIST", "DENSITY", "PATTERN"},
    {"SPEED", "SCALE", "WARP", "BANDS"},
    {"SPEED", "HEIGHT", "TURN", "HAZE"},
    {"SPIN", "SIZE", "WOBBLE", "TILT"},
    {"SPEED", "TURN", "DENSITY", "HEIGHT"},
    {"SPEED", "ACROSS", "DOWN", "BEND"},
};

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
    T->um = 1u + SP[2] / 32u;              /* 1..4 repeats around */
    T->vm = 1u + SP[2] / 48u;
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
            if (sy < ybuf) {                 /* lit, fading into the distance */
                uint8_t c = (uint8_t)(((c0 >> 4) * (zmax - z) / zmax) << 4 | (c0 & 15));
                for (y = sy; y < ybuf; y++)
                    col[(uint32_t)y * FB_W] = c;
                ybuf = sy;
            }
            z += 1 + (z >> 4);
        }
        for (y = 0; y < ybuf; y++)           /* the sky: dark, a band near the horizon */
            col[(uint32_t)y * FB_W] = (uint8_t)((y >= horizon ? 5 : y * 5 / horizon) << 4 | 9);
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
        if (tu > 26000 || tv > 26000) {
            for (x = 0; x < FB_W; x++)
                o[x] = (uint8_t)((fade / 3) << 4 | hue);
            continue;
        }
        for (x = 0; x < FB_W; x++) {
            uint32_t line = (int32_t)((uint32_t)U & 0xFFFFu) < tu || (int32_t)((uint32_t)V & 0xFFFFu) < tv;
            o[x] = (uint8_t)((line ? fade : fade / 5) << 4 | ((hue + (line ? ((uint32_t)V >> 16) & 3u : 0u)) & 15u));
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

/* ------------------------------------------------------------------- post --- */
static uint8_t colmap[FB_W * 2u], rowmap[FB_H];   /* out -> POST_IN (colmap twice: a torn row wraps) */
static struct {
    uint32_t on, dec_int, dec_frac, glitch;
    uint8_t walk[16];                        /* the trails' hue walk this frame: a hue -> the next (split: in its
                                              * layer's) */
    int32_t ax, ay;                          /* the feedback's warp, Q16: cos / zoom, sin / zoom */
} po;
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

static void axis_map(uint8_t *m, uint32_t len, uint32_t mir, uint32_t blk, int32_t zq, int32_t off)
{                                            /* one axis: mirror, mosaic, punch (zq Q12, >= 4096), moved by off (round
                                              * the edge, |off| < len) */
    uint32_t i, c = len / 2u;
    for (i = 0; i < len; i++) {
        uint32_t s = mir && i >= c ? len - 1u - i : i;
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
    default: waves_prepare(dt); break;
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
    axis_map(colmap, FB_W, F.mirror & 1u, blk, zq, F.shake_x);
    axis_map(rowmap, FB_H, F.mirror & 2u, blk, zq, F.shake_y);
    for (i = 0; i < FB_W; i++)
        colmap[FB_W + i] = colmap[i];
    po.glitch = F.glitch;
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

uint32_t rb_units(void) { return CUR == SRC_TERRAIN ? FB_W : FB_H; }
uint32_t rb_round(void) { return CUR == SRC_TERRAIN ? 40u : 15u; }

void rb_gen(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    switch (CUR) {
    case SRC_TUNNEL: tunnel_rows(a, b, part, n); break;
    case SRC_PLASMA: plasma_rows(a, b, part, n); break;
    case SRC_TERRAIN: terrain_cols(a, b, part, n); break;
    case SRC_SOLID: solid_rows(a, b, part, n); break;
    case SRC_GRID: grid_rows(a, b, part, n); break;
    default: waves_rows(a, b, part, n); break;
    }
}

/* A and B together, into B's buffer (each pixel reads B only there, A anywhere: rows on both cores at once are safe).
 * The amount scales what B does; black in B leaves A as it is (but for KEY, where A's dark lets B through) */
void rb_mix(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    uint32_t y, x, amt = F.mix + 1u, hb = F.hue_b & 15u;   /* 1..128 */
    const uint8_t *ha = mix_ha, *hbt = mix_hb;
    for (y = first_unit(a, part, n); y < b; y += n) {
        const uint8_t *ra = rb_genbuf + y * FB_W;
        uint8_t *rv = genbuf_b + y * FB_W;
        switch (F.blend) {
        case BL_LIGHTEN:                     /* the brighter wins */
            for (x = 0; x < FB_W; x++) {
                uint32_t va = ra[x], vb = rv[x], sb = (vb >> 4) * amt >> 7;
                rv[x] = (uint8_t)(sb > va >> 4 ? sb << 4 | hbt[vb & 15u] : (va & 0xF0u) | ha[va & 15u]);
            }
            break;
        case BL_ADD:                         /* the shades added; the hue the brighter's */
            for (x = 0; x < FB_W; x++) {
                uint32_t va = ra[x], vb = rv[x], sa = va >> 4, sb = (vb >> 4) * amt >> 7, s = sa + sb;
                rv[x] = (uint8_t)((s > 15u ? 15u : s) << 4 | (sb > sa ? hbt[vb & 15u] : ha[va & 15u]));
            }
            break;
        case BL_DIFF:                        /* the shades apart: where they match, black */
            for (x = 0; x < FB_W; x++) {
                uint32_t va = ra[x], vb = rv[x], sa = va >> 4, sb = (vb >> 4) * amt >> 7;
                rv[x] = (uint8_t)((sa > sb ? sa - sb : sb - sa) << 4 | (sb > sa ? hbt[vb & 15u] : ha[va & 15u]));
            }
            break;
        case BL_KEY: {                       /* A's dark parts show B: more amount, brighter parts too */
            uint32_t thr = amt >> 3;         /* 0..16 shades */
            for (x = 0; x < FB_W; x++) {
                uint32_t va = ra[x], vb = rv[x];
                rv[x] = (uint8_t)((va >> 4) < thr ? (vb & 0xF0u) | hbt[vb & 15u] : (va & 0xF0u) | ha[va & 15u]);
            }
            break;
        }
        case BL_MASK:                        /* B's dark parts darken A */
            for (x = 0; x < FB_W; x++) {
                uint32_t va = ra[x], m = 15u - ((15u - (rv[x] >> 4)) * amt >> 7);
                rv[x] = (uint8_t)(((va >> 4) * m * 17u + 128u) >> 8 << 4 | (va & 15u));
            }
            break;
        case BL_WARP:                        /* A pushed by B's brightness: across by it, up or down by B's hue */
            for (x = 0; x < FB_W; x++) {
                uint32_t vb = rv[x], d = (vb >> 4) * amt, ax = x + (d >> 6);   /* 0..30 across */
                int32_t ay = (int32_t)y + (((int32_t)d * ((int32_t)((vb + hb) & 15u) - 8)) >> 10);   /* -15..14 */
                if (ax >= FB_W)
                    ax -= FB_W;
                ay = ay < 0 ? ay + (int32_t)FB_H : ay >= (int32_t)FB_H ? ay - (int32_t)FB_H : ay;
                rv[x] = rb_genbuf[(uint32_t)ay * FB_W + ax];
            }
            break;
        default:                             /* BL_TINT: A's shades, its hues turned by B's brightness */
            for (x = 0; x < FB_W; x++) {
                uint32_t va = ra[x];
                rv[x] = (uint8_t)((va & 0xF0u) | ((va + ((rv[x] >> 4) * amt >> 6)) & 15u));
            }
            break;
        }
    }
}

static const uint8_t BAYER[16] = {0, 128, 32, 160, 192, 64, 224, 96, 48, 176, 16, 144, 240, 112, 208, 80};

void rb_post(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    uint32_t y, x;
    for (y = first_unit(a, part, n); y < b; y += n) {
        const uint8_t *g = POST_IN + rowmap[y] * FB_W, *cm = colmap;
        uint8_t *o = OUT + y * FB_W;
        if (po.glitch) {                     /* torn: this row slid sideways, more rows and further with more */
            uint32_t h = hash32(y / 3u * 977u + F.frame / 2u * 131u);
            if ((h & 127u) < po.glitch)
                cm += (h >> 8) % (po.glitch / 2u + 2u) * 2u % FB_W;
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
            const uint8_t *bay = BAYER + (y & 3u) * 4u;
            uint32_t off = F.frame * 37u & 255u, fr = po.dec_frac;   /* the fraction: dithered */
            for (x = 0; x < FB_W; x++) {
                uint32_t gv = g[cm[x]], px = (uint32_t)(qx >> 16), py = (uint32_t)(qy >> 16), fv = 0;
                if (px < FB_W && py < FB_H) {
                    uint32_t p = PREV[py * FB_W + px], s = p >> 4, d = po.dec_int + (((bay[x & 3u] + off) & 255u) < fr);
                    if (s > d)
                        fv = (s - d) << 4 | po.walk[p & 15u];
                }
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
    tunnel_init();
    terrain_init();
    solid_init();
}
