/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 hacha */
/* More sources of the first three kinds: spaces (ROAD, SEA), patterns (CHECKER, KALEIDO, DOTS), objects (KNOT, BLOB,
 * CUBES, HELIX). Part of gen.c (included there: its statics, its -O2). Per pixel, integers only: no division, no
 * float (a division is slow on the device) */

/* ------------------------------------------------------------------ road --- */
/* low over a road to the horizon at night: lanes (LANES 1..4) dashed between, solid lines at its edges and a striped
 * kerb, bands across the ground going by; bends come and go (CURVE how winding; 0 straight), WIDTH the road's. Per
 * row, where it falls on the ground (float); per pixel, a step across (Q16). Far off, a stripe finer than the rows
 * evens out into its mean, then the dark */
#define RD_HOR 38
#define RD_FAR 70.0f
#define RD_LEN 120.0f                        /* round which it repeats: whole bends, dashes, kerbs and bands */
typedef struct {
    float w, c, hw, x0, sl;                  /* along the road; how winding; the half width; the middle at the eye
                                              * and its slope */
    uint32_t lanes;
} rod_t;
static rod_t rd[2];

static float road_x(float w, float c, float *slope)   /* the road's middle across at w (its slope there) */
{
    float a1 = w * (TAU / 40.0f), a2 = w * (TAU / 24.0f) + 1.3f;
    if (slope)
        *slope = c * (2.2f * (TAU / 40.0f) * fm_cosf(a1) + 1.3f * (TAU / 24.0f) * fm_cosf(a2));
    return c * (2.2f * fm_sinf(a1) + 1.3f * fm_sinf(a2));
}

static void road_prepare(float dt)
{
    rod_t *T = &rd[LY];
    T->w = wrap(T->w + dt * (float)SP[0] * 0.12f, RD_LEN);
    T->c = (float)SP[1] * (1.4f / 127.0f);
    T->hw = 1.0f + (float)SP[2] * (2.0f / 127.0f);
    T->lanes = 1u + (uint32_t)SP[3] * 4u / 128u;
    T->x0 = road_x(T->w, T->c, &T->sl);
}

static inline uint8_t pcol(float shade, uint32_t hue)
{
    uint32_t s = shade <= 0.0f ? 0u : (uint32_t)(shade + 0.5f);
    return s ? (uint8_t)((s > 15u ? 15u : s) << 4 | (hue & 15u)) : 0u;
}

static void road_rows(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    const rod_t *T = &rd[LY];
    const float focal = (float)FB_H * 1.1f;
    uint32_t y, x;
    for (y = first_unit(a, part, n); y < b; y += n) {
        uint8_t *o = G + y * FB_W;
        float dyr = (float)y + 0.5f - (float)RD_HOR, z, dz, fog, w, cx, fu, half = (float)T->lanes * 0.5f;
        uint8_t c_road, c_line, c_edge, c_kerb, c_gnd;
        int32_t U, dU, e0, k1;
        uint32_t lw;
        int dash;
        z = dyr > 0.0f ? focal / dyr : RD_FAR + 1.0f;
        if (z > RD_FAR) {                    /* the sky dark, a glow just over the horizon */
            uint8_t g = dyr > -3.0f ? pcol(dyr > 0.0f ? 1.0f : 3.0f + dyr, 12u) : 0u;
            for (x = 0; x < FB_W; x++)
                o[x] = g;
            continue;
        }
        dz = z - focal / (dyr + 1.0f);       /* to the next row's */
        fog = 1.0f - z * (1.0f / RD_FAR);
        fog *= fog;
        w = T->w + z;
        cx = (float)CX + (road_x(w, T->c, 0) - T->x0 - T->sl * z) * focal / z;
        fu = z / focal / T->hw;              /* a pixel, in half widths */
        U = (int32_t)((0.5f - cx) * fu * 65536.0f);
        dU = (int32_t)(fu * 65536.0f);
        e0 = (int32_t)(fm_maxf(0.07f / T->hw, 0.8f * fu) * 65536.0f);
        k1 = 65536 + (int32_t)(fm_maxf(0.25f / T->hw, fu) * 65536.0f);
        lw = (uint32_t)(fm_maxf(0.05f / T->hw, 0.6f * fu) * half * 65536.0f);
        dash = frac1(w * (1.0f / 3.0f)) < 0.5f;
        c_road = pcol(1.0f + 2.0f * fog, 13u);
        c_line = pcol(dz > 1.2f ? 7.0f * fog : 15.0f * fog, 3u);
        if (dz > 1.2f)
            dash = 1;
        c_edge = pcol(14.0f * fog, 3u);
        c_kerb = dz > 0.6f ? pcol(7.0f * fog, 0u) : frac1(w * (1.0f / 1.5f)) < 0.5f ? pcol(12.0f * fog, 0u)
                                                                                  : pcol(12.0f * fog, 8u);
        c_gnd = dz > 1.6f ? pcol(1.5f * fog, 10u) : pcol((frac1(w * 0.25f) < 0.5f ? 2.6f : 1.2f) * fog, 10u);
        for (x = 0; x < FB_W; x++, U += dU) {
            int32_t au = U < 0 ? -U : U;
            uint8_t c = c_gnd;
            if (au < 65536 - e0) {
                c = c_road;
                if (T->lanes > 1u && dash) { /* the lines between the lanes */
                    uint32_t l = (uint32_t)(U + 65536) * T->lanes >> 1, f = l & 0xFFFFu, d = f < 32768u ? f : 65536u - f;
                    if (d < lw)
                        c = c_line;
                }
            } else if (au < 65536)
                c = c_edge;
            else if (au < k1)
                c = c_kerb;
            o[x] = c;
        }
    }
}

/* ------------------------------------------------------------------- sea --- */
/* the sea at night under a moon: three trains of waves crossing (SCALE finer) catch its light in a path down from it,
 * glints where the waves rise highest (GLOW: the path wider, more of them); far off, where the waves are finer than
 * the rows, a shimmer instead; faint crests elsewhere; HEIGHT the eye over the water. Per row, where it falls on the
 * water; per pixel, three steps (Q8 table places) and three sines */
#define SE_HOR 40
#define SE_MX 112
#define SE_MY 15
typedef struct {
    float t[3];                              /* the waves' phases, table places (round 256) */
    float k, eye, pw;                        /* waves a unit; the eye's height; the path's width (px, near) */
    int32_t gl;                              /* the glints' threshold lowered on the path */
    float sg;                                /* the far shimmer's brightest */
} sea_t;
static sea_t se[2];
static const float SE_DIR[3][2] = {{1.0f, 0.18f}, {0.83f, -0.3f}, {0.45f, 0.95f}};   /* along, across */

static void sea_prepare(float dt)
{
    sea_t *T = &se[LY];
    T->t[0] = wrap(T->t[0] + dt * (float)SP[0] * 1.3f, 256.0f);
    T->t[1] = wrap(T->t[1] + dt * (float)SP[0] * 0.9f, 256.0f);
    T->t[2] = wrap(T->t[2] - dt * (float)SP[0] * 0.7f, 256.0f);
    T->k = 10.0f + (float)SP[1] * (30.0f / 127.0f);
    T->eye = 0.3f + (float)SP[3] * (1.5f / 127.0f);
    T->pw = 8.0f + (float)SP[2] * (40.0f / 127.0f);
    T->gl = 90 + (int32_t)SP[2] * 150 / 127;
    T->sg = 4.0f + (float)SP[2] * (6.0f / 127.0f);
}

static void sea_rows(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    const sea_t *T = &se[LY];
    const float focal = (float)FB_H * 1.1f, q = 256.0f / TAU * 256.0f;   /* radians -> Q8 table places */
    uint32_t y, x, k;
    for (y = first_unit(a, part, n); y < b; y += n) {
        uint8_t *o = G + y * FB_W;
        float dyr = (float)y + 0.5f - (float)SE_HOR, z, dz, fog, near, wr, du;
        int32_t ph[3], st[3], inv, gain, sh16;
        uint8_t base, mid, crest;
        if (dyr <= 0.0f) {                   /* the sky: the moon, its halo, a glow on the horizon */
            int32_t dy = (int32_t)y - SE_MY, rh = 12 + T->gl / 30;
            uint8_t hz = dyr > -2.0f ? pcol(1.0f, 12u) : 0u;
            for (x = 0; x < FB_W; x++) {
                int32_t dx = (int32_t)x - SE_MX, d2 = dx * dx + dy * dy;
                o[x] = d2 < 30 ? (uint8_t)(15u << 4 | 0u) : d2 < 56 ? (uint8_t)(6u << 4 | 2u)
                     : d2 < 110 ? (uint8_t)(2u << 4 | 2u) : d2 < rh * rh ? (uint8_t)(1u << 4 | 2u) : hz;
            }
            continue;
        }
        z = T->eye * focal / dyr;
        dz = z - T->eye * focal / (dyr + 1.0f);
        du = z / focal;                      /* a pixel across, on the water */
        fog = 1.0f - fm_minf(1.0f, z * (1.0f / 60.0f));
        near = fm_clampf(3.0f - dz * T->k, 0.0f, 1.0f);   /* the waves rows apart: glints; finer: a shimmer */
        for (k = 0; k < 3u; k++) {
            float ka = T->k * SE_DIR[k][0], kc = T->k * SE_DIR[k][1];
            ph[k] = (int32_t)((z * ka + (0.5f - (float)CX) * du * kc) * q) - (int32_t)(T->t[k] * 256.0f);
            st[k] = (int32_t)(du * kc * q);
        }
        wr = T->pw * (0.12f + 0.88f * fm_minf(1.0f, dyr * (1.0f / 45.0f)));
        inv = (int32_t)(256.0f / wr);
        gain = (int32_t)(near * 256.0f);
        sh16 = (int32_t)((1.0f - 0.5f * near) * fog * T->sg * 16.0f);
        base = pcol(0.4f + 0.7f * fog, 9u);
        mid = pcol(0.4f + (0.7f + 0.6f * near) * fog, 9u);   /* (the texture only where the waves are rows apart) */
        crest = pcol(0.4f + (0.7f + 1.8f * near) * fog, 9u);
        for (x = 0; x < FB_W; x++) {
            int32_t h = SINT[(uint32_t)(ph[0] >> 8) & 255u] + SINT[(uint32_t)(ph[1] >> 8) & 255u]
                      + SINT[(uint32_t)(ph[2] >> 8) & 255u];   /* -381..381 */
            int32_t dx = (int32_t)x - SE_MX, w = 256 - (dx < 0 ? -dx : dx) * inv, s = 0;
            uint8_t c = h > 260 ? crest : h > 110 ? mid : base;
            ph[0] += st[0];
            ph[1] += st[1];
            ph[2] += st[2];
            if (w > 0) {
                int32_t e = h - 330 + (w * T->gl >> 8);
                if (e > 0)
                    s = (e * gain >> 8) >> 2;
                s += ((w * sh16 >> 8) * (h + 381)) >> 14;
                if (s > 0)
                    c = (uint8_t)((uint32_t)(s > 15 ? 15 : s) << 4 | 2u);
            }
            o[x] = c;
        }
    }
}

/* --------------------------------------------------------------- checker --- */
/* a checkerboard on black turning (TURN, 64 still) and drifting, its squares breathing larger and smaller, each one
 * raised to a ridge (brightest in the middle); SCALE finer, WARP bends it in waves. Per row, where it starts and its
 * steps (Q16); per pixel, a sine to the bend */
typedef struct {
    float rot, zph, ou, ov, wph;             /* the turn; the breath; the drift (round 16 squares); the bend's */
    int32_t u0, v0, du, dv, dvy, amp;        /* (per frame: the rows from these) */
    float c, s, inv;
} chk_t;
static chk_t chk[2];

static void checker_prepare(float dt)
{
    chk_t *T = &chk[LY];
    float S;
    T->rot = wrap(T->rot + dt * ((float)SP[2] - 64.0f) * 0.01f, TAU);
    T->zph = wrap(T->zph + dt * (float)SP[0] * 0.02f, TAU);
    T->ou = wrap(T->ou + dt * (float)SP[0] * 0.011f, 16.0f);
    T->ov = wrap(T->ov + dt * (float)SP[0] * 0.007f, 16.0f);
    T->wph = wrap(T->wph + dt * (float)SP[0] * 1.5f, 256.0f);
    S = (36.0f - (float)SP[1] * (28.0f / 127.0f)) * (1.0f + 0.18f * fm_sinf(T->zph));
    T->inv = 1.0f / S;
    T->c = fm_cosf(T->rot) * T->inv;
    T->s = fm_sinf(T->rot) * T->inv;
    T->du = (int32_t)(T->c * 65536.0f);
    T->dv = (int32_t)(-T->s * 65536.0f);
    T->amp = (int32_t)SP[3] * 48 / 127;      /* the bend: up to 0.37 squares (x 4 x a sine, Q16) */
}

static void checker_rows(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    const chk_t *T = &chk[LY];
    uint32_t y, x, wp = (uint32_t)T->wph;
    for (y = first_unit(a, part, n); y < b; y += n) {
        uint8_t *o = G + y * FB_W;
        float dy = (float)y + 0.5f - (float)CY, dx = 0.5f - (float)CX;
        int32_t U = (int32_t)((dx * T->c + dy * T->s + T->ou) * 65536.0f);
        int32_t V = (int32_t)((-dx * T->s + dy * T->c + T->ov) * 65536.0f) + (SINT[(y * 3u + wp) & 255u] * T->amp << 2);
        for (x = 0; x < FB_W; x++, U += T->du, V += T->dv) {
            int32_t u = U + (SINT[((uint32_t)V >> 10) & 255u] * T->amp << 2), i = u >> 16, j = V >> 16;
            int32_t fu = (u >> 12 & 15) - 8, fv = (V >> 12 & 15) - 8;
            uint32_t m;
            fu = fu < 0 ? -fu - 1 : fu;
            fv = fv < 0 ? -fv - 1 : fv;
            m = (uint32_t)(fu > fv ? fu : fv);   /* 0..7: out from the middle */
            o[x] = (i ^ j) & 1 ? (uint8_t)((15u - m) << 4 | ((uint32_t)(i + j * 3) & 15u)) : 0u;
        }
    }
}

/* --------------------------------------------------------------- kaleido --- */
/* a kaleidoscope: a slow coloured field (four sines, banded as PLASMA's) seen through MIRRORS mirrors (3..12 times
 * round), the whole turning (TURN, 64 still); SCALE finer. Per pixel: its angle and distance (the polar tables),
 * folded into the first half wedge, that place's across and up from a table made for the wedge, the field there */
typedef struct {
    float rot, p[4];                         /* the turn (65536 a turn); the field's phases (round 256) */
    uint32_t mir, r16, p0, p1, p2, p3;
    int32_t f;                               /* the field's waves a 1/16 pixel, Q12 table places */
} kal_t;
static kal_t kal[2];
static int16_t kl_c[256], kl_s[256];         /* the wedge's cos and sin (Q12), 256 along it (one layer at a time) */

static void kaleido_prepare(float dt)
{
    kal_t *T = &kal[LY];
    float sp = (float)SP[0] * 0.7f, half;
    uint32_t i;
    T->mir = 3u + (uint32_t)SP[3] * 10u / 128u;
    T->rot = wrap(T->rot + dt * ((float)SP[2] - 64.0f) * 60.0f, 65536.0f);
    T->p[0] = wrap(T->p[0] + dt * sp, 256.0f);
    T->p[1] = wrap(T->p[1] - dt * sp * 1.37f, 256.0f);
    T->p[2] = wrap(T->p[2] + dt * sp * 0.71f, 256.0f);
    T->p[3] = wrap(T->p[3] - dt * sp * 1.93f, 256.0f);
    T->p0 = (uint32_t)T->p[0];
    T->p1 = (uint32_t)T->p[1];
    T->p2 = (uint32_t)T->p[2];
    T->p3 = (uint32_t)T->p[3];
    T->r16 = (uint32_t)T->rot;
    T->f = (int32_t)((0.35f + (float)SP[1] * (2.2f / 127.0f)) * (256.0f / 40.0f / 16.0f) * 4096.0f);
    half = 3.14159265f / (float)T->mir;      /* the half wedge's angle */
    for (i = 0; i < 256u; i++) {
        float t = ((float)i + 0.5f) * (half / 256.0f);
        kl_c[i] = (int16_t)(fm_cosf(t) * 4096.0f);
        kl_s[i] = (int16_t)(fm_sinf(t) * 4096.0f);
    }
}

static void kaleido_rows(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    const kal_t *T = &kal[LY];
    uint32_t y, h;
    for (y = first_unit(a, part, n); y < b; y += n) {
        uint8_t *o = G + y * FB_W;
        uint32_t lower = y >= CY, j = lower ? y - CY : CY - 1u - y;
        const uint16_t *ra = pq_ang[j], *rr = pq_r[j];
        for (h = 0; h < 2u; h++) {
            uint32_t base = (h ? 0u : 32768u) + T->r16, x;
            int32_t sg = (h != 0u) == lower ? 1 : -1;
            for (x = 0; x < PQ_W; x++) {
                uint32_t i = h ? x : PQ_W - 1u - x, r = rr[i];
                uint32_t q = ((base + (uint32_t)(sg * (int32_t)ra[i])) * T->mir) & 0xFFFFu, k, s;
                int32_t u, v, w;
                if (q & 0x8000u)             /* the mirror */
                    q = 0xFFFFu - q;
                k = q >> 7;
                u = (int32_t)r * kl_c[k] >> 12;
                v = (int32_t)r * kl_s[k] >> 12;
                w = SINT[(uint32_t)((u * T->f >> 12) + (int32_t)T->p0) & 255u]
                  + SINT[(uint32_t)((v * T->f >> 11) + (int32_t)T->p1) & 255u]
                  + SINT[(uint32_t)(((u + v) * T->f >> 12) + (int32_t)T->p2) & 255u]
                  + SINT[(uint32_t)(((int32_t)r * T->f >> 13) + (int32_t)T->p3) & 255u];
                s = ((uint32_t)(w + 512) * 3u >> 5) & 31u;
                s = s > 15u ? 31u - s : s;
                o[h * PQ_W + x] = (uint8_t)(s << 4 | ((uint32_t)(w + 512) >> 6 & 15u));
            }
        }
    }
}

/* ------------------------------------------------------------------ dots --- */
/* a halftone: a grid of dots (FORM: circles, squares, diamonds, lines) on black, each as big as a slow field at its
 * cell says (rings from the middle and a wave across, WAVE how much they vary: 0, all the same), drifting; SCALE
 * finer. Per pixel, its place in its cell (Q8) against the cell's size, worked out as the row reaches the cell */
typedef struct {
    float ph, ph2, ou, ov;                   /* the field's phases (round 256); the drift (cells, round 256) */
    int32_t inv, u0, v0;                     /* cells a pixel (Q16); the cell at pixel 0 (Q16) */
    uint32_t form, wave, p, p2;
} dot_t;
static dot_t dts[2];

static void dots_prepare(float dt)
{
    dot_t *T = &dts[LY];
    float S = 18.0f - (float)SP[1] * (11.0f / 127.0f);
    T->ph = wrap(T->ph + dt * (float)SP[0] * 1.2f, 256.0f);
    T->ph2 = wrap(T->ph2 + dt * (float)SP[0] * 0.5f, 256.0f);
    T->ou = wrap(T->ou + dt * (float)SP[0] * 0.006f, 256.0f);
    T->ov = wrap(T->ov + dt * (float)SP[0] * 0.004f, 256.0f);
    T->inv = (int32_t)(65536.0f / S);
    T->u0 = (int32_t)(T->ou * 65536.0f) - (int32_t)CX * T->inv;
    T->v0 = (int32_t)(T->ov * 65536.0f) - (int32_t)CY * T->inv;
    T->form = (uint32_t)SP[3] * 4u / 128u;
    T->wave = SP[2];
    T->p = (uint32_t)T->ph;
    T->p2 = (uint32_t)T->ph2;
}

static void dots_rows(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    const dot_t *T = &dts[LY];
    uint32_t y, x;
    int32_t uc = T->u0 + (int32_t)CX * T->inv, vc = T->v0 + (int32_t)CY * T->inv;   /* the middle (Q16 cells) */
    for (y = first_unit(a, part, n); y < b; y += n) {
        uint8_t *o = G + y * FB_W;
        int32_t V = T->v0 + (int32_t)y * T->inv + T->inv / 2, j = V >> 16, fv = (V >> 8 & 255) - 128, av = fv < 0 ? -fv : fv;
        int32_t U = T->u0 + T->inv / 2, ci = 0x7FFFFFFF, lim = 0, fv2 = fv * fv, dj = j * 65536 + 32768 - vc;
        uint32_t rj = ((uint32_t)(dj < 0 ? -dj : dj) >> 8) * 27u >> 8;   /* the cell's middle from the picture's,
                                                                       * smoothly as they drift (27 a cell) */
        uint8_t c = 0;
        for (x = 0; x < FB_W; x++, U += T->inv) {
            int32_t i = U >> 16, fu = (U >> 8 & 255) - 128, au = fu < 0 ? -fu : fu, in;
            if (i != ci) {                   /* a new cell: its size (0..120 of 128) and colour */
                int32_t di = i * 65536 + 32768 - uc, f;
                uint32_t d = (((uint32_t)(di < 0 ? -di : di) >> 8) * 27u >> 8) + rj;
                f = SINT[(d - T->p) & 255u] + SINT[((uint32_t)i * 11u + (uint32_t)j * 5u + T->p2) & 255u];   /* +-254 */
                lim = 64 + (f * (int32_t)T->wave >> 9);                 /* 4 .. 124 */
                c = (uint8_t)(14u << 4 | ((uint32_t)(f + 256) >> 5 & 15u));
                ci = i;
            }
            switch (T->form) {
            case 0: in = fu * fu + fv2 < lim * lim; break;
            case 1: in = au < lim && av < lim; break;
            case 2: in = au + av < lim + (lim >> 1); break;
            default: in = av < lim; break;
            }
            o[x] = in ? c : 0u;
        }
    }
}

/* ------------------------------------------------------------- the solids --- */
/* KNOT's, BLOB's, HELIX's points, turned and on the screen: made and used in their prepare only (one layer at a
 * time), so one place for them all */
#define BB_LAT 10u
#define BB_LON 20u
#define BB_N ((BB_LAT + 1u) * BB_LON)
#define KN_U 64u
#define KN_V 6u
#define HX_SEG 44u
static union {
    struct {
        v3_t P[KN_U * KN_V], C[KN_U];
        float sx[KN_U * KN_V], sy[KN_U * KN_V];
    } kn;
    struct {
        v3_t P[BB_N];
        float sx[BB_N], sy[BB_N], rad[BB_N];
    } bb;
    struct {
        v3_t P[4][HX_SEG + 1u];
        float sx[4][HX_SEG + 1u], sy[4][HX_SEG + 1u];
    } hx;
} vs PLAT_POOL;

/* ------------------------------------------------------------------ knot --- */
/* a knotted tube (FORM: the knots that wind 2 and 3, 2 and 5, 3 and 4, 3 and 5 times round a ring), turning, lit as
 * the solid's, the hue running along it; THICK the tube's, SIZE the whole. 64 x 6 quads, the back ones left out */
typedef struct {
    float ax, ay;
} kno_t;
static kno_t kno[2] = {{0.5f, 0.0f}, {0.5f, 0.0f}};

static void knot_prepare(float dt)
{
    static const uint8_t PQ[4][2] = {{2, 3}, {2, 5}, {3, 4}, {3, 5}};
    v3_t *P = vs.kn.P, *C = vs.kn.C;
    float *sx = vs.kn.sx, *sy = vs.kn.sy;
    kno_t *T = &kno[LY];
    uint32_t f = (uint32_t)SP[3] * 4u / 128u, i, j;
    float p = (float)PQ[f][0], q = (float)PQ[f][1], R = 0.3f + (float)SP[1] * (0.25f / 127.0f);
    float th = 0.12f + (float)SP[2] * (0.38f / 127.0f), focal = (float)FB_H * 1.1f, dist = 4.0f;
    float cx, sxx, cy, syy, cv[KN_V], sv[KN_V];
    T->ay = wrap(T->ay + dt * (float)SP[0] * 0.02f, TAU);
    T->ax = wrap(T->ax + dt * (float)SP[0] * 0.007f, TAU);
    cx = fm_cosf(T->ax); sxx = fm_sinf(T->ax); cy = fm_cosf(T->ay); syy = fm_sinf(T->ay);
    for (j = 0; j < KN_V; j++) {
        cv[j] = fm_cosf(TAU * (float)j / (float)KN_V);
        sv[j] = fm_sinf(TAU * (float)j / (float)KN_V);
    }
    for (i = 0; i < KN_U; i++) {             /* the knot's line, a frame round it (out from the ring; across) */
        float t = TAU * (float)i / (float)KN_U, cp = fm_cosf(p * t), sp = fm_sinf(p * t), cq = fm_cosf(q * t),
              sq = fm_sinf(q * t), r = 2.0f + cq;
        float c[3] = {r * cp, r * sp, sq}, tg[3] = {-q * sq * cp - r * p * sp, -q * sq * sp + r * p * cp, q * cq};
        float nn[3] = {cq * cp, cq * sp, sq}, bn[3], l;
        bn[0] = tg[1] * nn[2] - tg[2] * nn[1];
        bn[1] = tg[2] * nn[0] - tg[0] * nn[2];
        bn[2] = tg[0] * nn[1] - tg[1] * nn[0];
        l = fm_rsqrtf(bn[0] * bn[0] + bn[1] * bn[1] + bn[2] * bn[2] + 1e-12f);
        bn[0] *= l; bn[1] *= l; bn[2] *= l;
        nn[0] = bn[1] * tg[2] - bn[2] * tg[1];   /* (square to the line again) */
        nn[1] = bn[2] * tg[0] - bn[0] * tg[2];
        nn[2] = bn[0] * tg[1] - bn[1] * tg[0];
        l = fm_rsqrtf(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2] + 1e-12f);
        nn[0] *= l; nn[1] *= l; nn[2] *= l;
        C[i] = turn_xy(c, R, cx, sxx, cy, syy, dist);
        for (j = 0; j < KN_V; j++) {
            float v[3], k = th;
            v[0] = c[0] + k * (cv[j] * nn[0] + sv[j] * bn[0]);
            v[1] = c[1] + k * (cv[j] * nn[1] + sv[j] * bn[1]);
            v[2] = c[2] + k * (cv[j] * nn[2] + sv[j] * bn[2]);
            P[i * KN_V + j] = turn_xy(v, R, cx, sxx, cy, syy, dist);
            sx[i * KN_V + j] = (float)CX + P[i * KN_V + j].x * focal / P[i * KN_V + j].z;
            sy[i * KN_V + j] = (float)CY - P[i * KN_V + j].y * focal / P[i * KN_V + j].z;
        }
    }
    pl_n = 0;
    for (i = 0; i < KN_U; i++)
        for (j = 0; j < KN_V; j++) {
            uint32_t i1 = (i + 1u) % KN_U, j1 = (j + 1u) % KN_V, q0 = i * KN_V + j, q1 = i1 * KN_V + j,
                     q2 = i1 * KN_V + j1, q3 = i * KN_V + j1;
            const v3_t *a = &P[q0], *b = &P[q1], *d = &P[q3];
            float e1x = b->x - a->x, e1y = b->y - a->y, e1z = b->z - a->z, e2x = d->x - a->x, e2y = d->y - a->y,
                  e2z = d->z - a->z;
            float nx = e1y * e2z - e1z * e2y, ny = e1z * e2x - e1x * e2z, nz = e1x * e2y - e1y * e2x, l, zc;
            float mx = (a->x + P[q2].x) * 0.5f, my = (a->y + P[q2].y) * 0.5f, mz = (a->z + P[q2].z) * 0.5f;
            float tx[3], ty[3];
            uint32_t sh, key;
            if (nx * (mx - C[i].x) + ny * (my - C[i].y) + nz * (mz - C[i].z) < 0.0f) {   /* outward */
                nx = -nx; ny = -ny; nz = -nz;
            }
            if (nx * mx + ny * my + nz * mz >= 0.0f)   /* away from the eye */
                continue;
            l = (-nx * 0.4f + ny * 0.5f - nz * 0.77f) * fm_rsqrtf(nx * nx + ny * ny + nz * nz + 1e-12f);
            sh = 2u + (uint32_t)(fm_fabsf(l) * 13.0f);
            zc = mz;
            key = (uint32_t)fm_clampf((zc - (dist - 1.8f)) * 17.0f, 0.0f, 63.0f);
            tx[0] = sx[q0]; ty[0] = sy[q0]; tx[1] = sx[q1]; ty[1] = sy[q1]; tx[2] = sx[q2]; ty[2] = sy[q2];
            pl_add(tx, ty, sh, (i * 32u / KN_U) & 15u, key);
            tx[1] = sx[q3]; ty[1] = sy[q3];
            pl_add(tx, ty, sh, (i * 32u / KN_U) & 15u, key);
        }
    pl_sort();
}

/* ------------------------------------------------------------------ blob --- */
/* a soft ball whose skin swells and sinks in slow waves (BUMPS how far, LOBES how many), turning, lit as the solid's,
 * its hue by how far out the skin is. 10 x 20 quads round it, the back ones left out */
static float bb_d[BB_N][3] PLAT_POOL;       /* the points' directions */
typedef struct {
    float ax, ay, ph;
} blb_t;
static blb_t blb[2] = {{0.3f, 0.0f, 0.0f}, {0.3f, 0.0f, 0.0f}};

static void blob_init(void)
{
    uint32_t k, l;
    for (k = 0; k <= BB_LAT; k++)
        for (l = 0; l < BB_LON; l++) {
            float th = 3.14159265f * (float)k / (float)BB_LAT, ph = TAU * (float)l / (float)BB_LON;
            float *d = bb_d[k * BB_LON + l];
            d[0] = fm_sinf(th) * fm_cosf(ph);
            d[1] = fm_cosf(th);
            d[2] = fm_sinf(th) * fm_sinf(ph);
        }
}

static void blob_prepare(float dt)
{
    v3_t *P = vs.bb.P;
    float *sx = vs.bb.sx, *sy = vs.bb.sy, *rad = vs.bb.rad;
    blb_t *T = &blb[LY];
    float R = 0.8f + (float)SP[1] * (0.7f / 127.0f), A = (float)SP[2] * (0.36f / 127.0f);
    float L = 1.5f + (float)SP[3] * (3.5f / 127.0f), focal = (float)FB_H * 1.1f, dist = 4.0f, cx, sxx, cy, syy;
    uint32_t i, k, l;
    T->ay = wrap(T->ay + dt * (float)SP[0] * 0.012f, TAU);
    T->ax = wrap(T->ax + dt * (float)SP[0] * 0.005f, TAU);
    T->ph = wrap(T->ph + dt * (float)SP[0] * 0.03f, TAU);
    cx = fm_cosf(T->ax); sxx = fm_sinf(T->ax); cy = fm_cosf(T->ay); syy = fm_sinf(T->ay);
    for (i = 0; i < BB_N; i++) {
        const float *d = bb_d[i];
        float r = 1.0f + A * (0.6f * fm_sinf(L * d[0] + T->ph) * fm_sinf(L * d[1] + 2.0f * T->ph)
                              + 0.4f * fm_sinf(L * 1.3f * d[2] - T->ph + 1.0f));
        rad[i] = r;
        P[i] = turn_xy(d, R * r, cx, sxx, cy, syy, dist);
        sx[i] = (float)CX + P[i].x * focal / P[i].z;
        sy[i] = (float)CY - P[i].y * focal / P[i].z;
    }
    pl_n = 0;
    for (k = 0; k < BB_LAT; k++)
        for (l = 0; l < BB_LON; l++) {
            uint32_t l1 = (l + 1u) % BB_LON, q[4] = {k * BB_LON + l, (k + 1u) * BB_LON + l, (k + 1u) * BB_LON + l1,
                                                     k * BB_LON + l1}, t;
            for (t = 0; t < 2u; t++) {       /* two triangles (at the poles, one of each pair has no size) */
                const v3_t *a = &P[q[0]], *b = &P[q[t + 1u]], *d = &P[q[t + 2u]];
                float e1x = b->x - a->x, e1y = b->y - a->y, e1z = b->z - a->z, e2x = d->x - a->x, e2y = d->y - a->y,
                      e2z = d->z - a->z;
                float nx = e1y * e2z - e1z * e2y, ny = e1z * e2x - e1x * e2z, nz = e1x * e2y - e1y * e2x, nl, lt;
                float mx = (a->x + b->x + d->x) * (1.0f / 3.0f), my = (a->y + b->y + d->y) * (1.0f / 3.0f),
                      mz = (a->z + b->z + d->z) * (1.0f / 3.0f), tx[3], ty[3], hr;
                nl = nx * nx + ny * ny + nz * nz;
                if (nl < 1e-10f)
                    continue;
                if (nx * mx + ny * my + nz * (mz - dist) < 0.0f) {   /* outward (from the ball's middle) */
                    nx = -nx; ny = -ny; nz = -nz;
                }
                if (nx * mx + ny * my + nz * mz >= 0.0f)
                    continue;
                lt = (-nx * 0.4f + ny * 0.5f - nz * 0.77f) * fm_rsqrtf(nl);
                hr = (rad[q[0]] + rad[q[t + 1u]] + rad[q[t + 2u]]) * (1.0f / 3.0f) - 1.0f;
                tx[0] = sx[q[0]]; ty[0] = sy[q[0]];
                tx[1] = sx[q[t + 1u]]; ty[1] = sy[q[t + 1u]];
                tx[2] = sx[q[t + 2u]]; ty[2] = sy[q[t + 2u]];
                pl_add(tx, ty, 2u + (uint32_t)(fm_fabsf(lt) * 13.0f), (uint32_t)(int32_t)(8.0f + hr * 14.0f) & 15u,
                       (uint32_t)fm_clampf((mz - (dist - 2.2f)) * 14.0f, 0.0f, 63.0f));
            }
        }
    pl_sort();
}

/* ----------------------------------------------------------------- cubes --- */
/* a cluster of cubes (COUNT: 2, 3 or 4 a side) turning as one; BREATH sends a wave out through them (each smaller and
 * larger in turn) and the cluster apart and together (0: still, a gap between each). Drawn cube by cube, far to
 * near (sorted here: the polygons' key alone would mix near neighbours), each its faces towards the eye, lit */
typedef struct {
    float ax, ay, ph;
} cub_t;
static cub_t cub[2] = {{0.6f, 0.4f, 0.0f}, {0.6f, 0.4f, 0.0f}};

static void cubes_prepare(float dt)
{
    cub_t *T = &cub[LY];
    uint32_t N = 2u + (uint32_t)SP[2] * 3u / 128u, nc = N * N * N, i, f, k;
    float sp = 2.0f / (float)N, R = 0.7f + (float)SP[1] * (0.6f / 127.0f), B = (float)SP[3] * (1.0f / 127.0f);
    float focal = (float)FB_H * 1.1f, dist = 4.2f, cx, sxx, cy, syy, ex[3][3], spread, cz[64];
    v3_t cc[64];
    float cs[64];
    uint8_t ord[64];
    static const float L[3] = {-0.4f, 0.5f, -0.77f};
    T->ay = wrap(T->ay + dt * (float)SP[0] * 0.015f, TAU);
    T->ax = wrap(T->ax + dt * (float)SP[0] * 0.006f, TAU);
    T->ph = wrap(T->ph + dt * (float)SP[0] * 0.04f, TAU);
    cx = fm_cosf(T->ax); sxx = fm_sinf(T->ax); cy = fm_cosf(T->ay); syy = fm_sinf(T->ay);
    for (k = 0; k < 3u; k++) {               /* the cluster's axes, turned */
        float u[3] = {k == 0u ? 1.0f : 0.0f, k == 1u ? 1.0f : 0.0f, k == 2u ? 1.0f : 0.0f};
        v3_t e = turn_xy(u, 1.0f, cx, sxx, cy, syy, 0.0f);
        ex[k][0] = e.x; ex[k][1] = e.y; ex[k][2] = e.z;
    }
    spread = 1.0f + B * 0.3f * fm_sinf(T->ph);
    for (i = 0; i < nc; i++) {
        float p[3] = {((float)(i % N) - (float)(N - 1u) * 0.5f) * sp, ((float)(i / N % N) - (float)(N - 1u) * 0.5f) * sp,
                      ((float)(i / (N * N)) - (float)(N - 1u) * 0.5f) * sp};
        float d = fm_sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]), pulse = 0.5f + 0.5f * fm_sinf(T->ph * 2.0f - d * 3.0f);
        p[0] *= spread; p[1] *= spread; p[2] *= spread;
        cc[i] = turn_xy(p, R, cx, sxx, cy, syy, dist);
        cs[i] = R * sp * 0.5f * (0.78f - B * 0.45f * pulse);
        cz[i] = cc[i].z;
        ord[i] = (uint8_t)i;
    }
    for (i = 1; i < nc; i++)                 /* far first */
        for (k = i; k > 0u && cz[ord[k - 1u]] < cz[ord[k]]; k--) {
            uint8_t t = ord[k];
            ord[k] = ord[k - 1u];
            ord[k - 1u] = t;
        }
    pl_n = 0;
    for (i = 0; i < nc; i++) {
        uint32_t c = ord[i], hue = (c % N + c / N % N * 2u + c / (N * N) * 3u) * 2u + 1u;
        for (f = 0; f < 6u; f++) {           /* the faces: +-x, +-y, +-z */
            uint32_t ax = f >> 1, a1 = (ax + 1u) % 3u, a2 = (ax + 2u) % 3u, m;
            float sg = (f & 1u) ? -1.0f : 1.0f, s = cs[c], n[3], fc[3], tx[4], ty[4], lt;
            for (k = 0; k < 3u; k++) {
                n[k] = ex[ax][k] * sg;
                fc[k] = (k == 0u ? cc[c].x : k == 1u ? cc[c].y : cc[c].z) + n[k] * s;
            }
            if (n[0] * fc[0] + n[1] * fc[1] + n[2] * fc[2] >= 0.0f)
                continue;
            for (m = 0; m < 4u; m++) {       /* round the face */
                float u = (m == 1u || m == 2u) ? s : -s, v = m >= 2u ? s : -s, p[3];
                for (k = 0; k < 3u; k++)
                    p[k] = fc[k] + ex[a1][k] * u + ex[a2][k] * v;
                tx[m] = (float)CX + p[0] * focal / p[2];
                ty[m] = (float)CY - p[1] * focal / p[2];
            }
            lt = fm_fabsf(n[0] * L[0] + n[1] * L[1] + n[2] * L[2]);
            {
                float t0[3] = {tx[0], tx[1], tx[2]}, u0[3] = {ty[0], ty[1], ty[2]};
                float t1[3] = {tx[0], tx[2], tx[3]}, u1[3] = {ty[0], ty[2], ty[3]};
                pl_add(t0, u0, 3u + (uint32_t)(lt * 12.0f), hue, 0u);
                pl_add(t1, u1, 3u + (uint32_t)(lt * 12.0f), hue, 0u);
            }
        }
    }
    pl_sort();
}

/* ----------------------------------------------------------------- helix --- */
/* strands wound round an axis across the picture (STRANDS 1..4; two: the double helix, with rungs between them, each
 * rung two colours), turning about it (SPIN), the axis swaying; TURNS how many turns across, SIZE how wide. Nearer
 * parts brighter and wider */
typedef struct {
    float rot, sway;
} hel_t;
static hel_t hel[2];

static void helix_prepare(float dt)
{
    v3_t (*P)[HX_SEG + 1u] = vs.hx.P;
    float (*sx)[HX_SEG + 1u] = vs.hx.sx, (*sy)[HX_SEG + 1u] = vs.hx.sy;
    hel_t *T = &hel[LY];
    uint32_t K = 1u + (uint32_t)SP[3] * 4u / 128u, k, i;
    float turns = 1.0f + (float)SP[2] * (4.0f / 127.0f), Rr = 0.3f + (float)SP[1] * (0.45f / 127.0f), Lh = 7.5f;
    float focal = (float)FB_H * 1.1f, dist = 4.0f, yaw, roll, cyw, syw, crl, srl;
    T->rot = wrap(T->rot + dt * (float)SP[0] * 0.03f, TAU);
    T->sway = wrap(T->sway + dt * (float)SP[0] * 0.004f, TAU);
    yaw = 0.45f * fm_sinf(T->sway);
    roll = 0.25f * fm_sinf(2.0f * T->sway + 1.0f);
    cyw = fm_cosf(yaw); syw = fm_sinf(yaw); crl = fm_cosf(roll); srl = fm_sinf(roll);
    for (k = 0; k < K; k++)
        for (i = 0; i <= HX_SEG; i++) {
            float s = Lh * ((float)i / (float)HX_SEG - 0.5f), a = TAU * turns * s / Lh + T->rot + TAU * (float)k / (float)K;
            float x = s, y = Rr * fm_cosf(a), z = Rr * fm_sinf(a), x1, y1, z1;
            x1 = x * crl - y * srl;          /* rolled in the picture's plane, then turned about the up */
            y1 = x * srl + y * crl;
            z1 = z;
            P[k][i].x = x1 * cyw + z1 * syw;
            P[k][i].y = y1;
            P[k][i].z = z1 * cyw - x1 * syw + dist;
            sx[k][i] = (float)CX + P[k][i].x * focal / P[k][i].z;
            sy[k][i] = (float)CY - P[k][i].y * focal / P[k][i].z;
        }
    pl_n = 0;
    for (k = 0; k < K; k++)
        for (i = 0; i < HX_SEG; i++) {
            float zc = (P[k][i].z + P[k][i + 1u].z) * 0.5f, nr = fm_clampf((dist + Rr - zc) / (2.0f * Rr), 0.0f, 1.0f);
            pl_line(sx[k][i], sy[k][i], sx[k][i + 1u], sy[k][i + 1u], 1.4f + 2.4f * nr, 5u + (uint32_t)(nr * 10.0f + 0.5f),
                    k * 4u + 2u, (uint32_t)fm_clampf((zc - (dist - Rr)) * 30.0f / Rr, 0.0f, 63.0f));
        }
    for (k = 0; k + 1u < K; k += 2u)         /* the rungs: 0 to 1, 2 to 3 */
        for (i = 1; i < HX_SEG; i += 3u) {
            float mx = (sx[k][i] + sx[k + 1u][i]) * 0.5f, my = (sy[k][i] + sy[k + 1u][i]) * 0.5f;
            float za = P[k][i].z, zb = P[k + 1u][i].z, zm = (za + zb) * 0.5f;
            float nr = fm_clampf((dist + Rr - zm) / (2.0f * Rr), 0.0f, 1.0f);
            uint32_t sh = 4u + (uint32_t)(nr * 8.0f + 0.5f);
            pl_line(sx[k][i], sy[k][i], mx, my, 1.2f + nr, sh, 9u, (uint32_t)fm_clampf(((za + zm) * 0.5f - (dist - Rr)) * 30.0f / Rr, 0.0f, 63.0f));
            pl_line(mx, my, sx[k + 1u][i], sy[k + 1u][i], 1.2f + nr, sh, 13u,
                    (uint32_t)fm_clampf(((zb + zm) * 0.5f - (dist - Rr)) * 30.0f / Rr, 0.0f, 63.0f));
        }
    pl_sort();
}
