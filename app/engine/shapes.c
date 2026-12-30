/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 hacha */
/* The shapes (the sources' fourth kind, rb.h): flat figures and lines on black. Most are triangles made once a frame
 * (gen.c's polygons: pl_add, pl_line, poly_rows); SPIRAL and BLOCKS are per pixel. Part of gen.c (included there: its
 * statics, its -O2). Every phase wraps at a whole turn of everything drawn from it */

static void rect_add(float x0, float y0, float x1, float y1, uint32_t shade, uint32_t hue, uint32_t key)
{
    float tx[3] = {x0, x1, x1}, ty[3] = {y0, y0, y1};
    pl_add(tx, ty, shade, hue, key);
    tx[1] = x0;
    ty[1] = y1;
    pl_add(tx, ty, shade, hue, key);
}

static inline float frac1(float v) { return v - fm_floorf(v); }

/* ------------------------------------------------------------------ bars --- */
/* bars side by side rising and falling like a level meter's, each on two slow waves of its own (whole turns a turn of
 * the phase: the lot comes round together), a bright cap on each; GAP the black between, COUNT how many (4..32),
 * FORM: up from the bottom, out from the middle, across from the middle (rows), in blocks (the top one coming in). A
 * hue a bar, along the row */
typedef struct {
    float ph;                                /* turns, round 1 */
} bar_t;
static bar_t ba[2];

static void bars_prepare(float dt)
{
    bar_t *T = &ba[LY];
    uint32_t form = (uint32_t)SP[3] * 4u / 128u, n = 4u + (uint32_t)SP[2] * 28u / 127u, i, k;
    float gap = (float)SP[1] * (0.8f / 127.0f), across, w;
    if (form == 3u && n > 24u)
        n = 24u;
    T->ph = wrap(T->ph + dt * (float)SP[0] * 0.006f, 1.0f);
    across = form == 2u ? (float)FB_H : (float)FB_W;
    w = across / (float)n;
    pl_n = 0;
    for (i = 0; i < n; i++) {
        uint32_t h = hash32(i * 0x9E3779B9u + 71u), hue = i * 16u / n;
        float r1 = (float)(1u + (h & 3u)), r2 = (float)(3u + (h >> 2 & 3u));
        float v = 0.55f + 0.27f * fm_sinf(TAU * (T->ph * r1 + frand(i, 73u)))
                + 0.18f * fm_sinf(TAU * (T->ph * r2 + frand(i, 79u)));   /* 0.1 .. 1 */
        float lo = (float)i * w + w * gap * 0.5f, hi = lo + fm_maxf(1.0f, w * (1.0f - gap)), cap = 2.5f, e;
        switch (form) {
        case 0:                              /* up from the bottom */
            e = (float)FB_H - v * (float)FB_H;
            rect_add(lo, e + cap, hi, (float)FB_H, 9u, hue, 0u);
            rect_add(lo, e, hi, e + cap, 15u, hue, 0u);
            break;
        case 1:                              /* out from the middle, up and down */
            e = v * (float)CY;
            rect_add(lo, (float)CY - e + cap, hi, (float)CY + e - cap, 9u, hue, 0u);
            rect_add(lo, (float)CY - e, hi, (float)CY - e + cap, 15u, hue, 0u);
            rect_add(lo, (float)CY + e - cap, hi, (float)CY + e, 15u, hue, 0u);
            break;
        case 2:                              /* rows, out from the middle, left and right */
            e = v * (float)CX;
            rect_add((float)CX - e + cap, lo, (float)CX + e - cap, hi, 9u, hue, 0u);
            rect_add((float)CX - e, lo, (float)CX - e + cap, hi, 15u, hue, 0u);
            rect_add((float)CX + e - cap, lo, (float)CX + e, hi, 15u, hue, 0u);
            break;
        default: {                           /* blocks, 8 to the height, the top one's shade its share */
            float bh = (float)FB_H / 8.0f, lit = v * 8.0f;
            for (k = 0; k < 8u && lit > (float)k; k++) {
                float amt = fm_minf(1.0f, lit - (float)k);
                rect_add(lo, (float)FB_H - (float)(k + 1u) * bh + 1.0f, hi, (float)FB_H - (float)k * bh,
                         (uint32_t)((5.0f + (float)k * (10.0f / 7.0f)) * amt + 0.5f), hue, 0u);
            }
            break;
        }
        }
    }
    pl_sort();
}

/* ----------------------------------------------------------------- scope --- */
/* an oscilloscope's trace: one bright line round a figure (FORM: two waves at right angles, a rose, a wheel rolling
 * round a wheel, a wave across), its second wave sliding against the first so the figure keeps changing, turning
 * slowly; RATIO the two waves' (1:1 .. 5:6), WIDTH the line's. The hue runs along it */
#define SC_N 120u
typedef struct {
    float ph, rot;
} sco_t;
static sco_t sco[2];
static const uint8_t SC_RATIO[8][2] = {{1, 1}, {1, 2}, {2, 3}, {3, 4}, {2, 5}, {3, 5}, {4, 5}, {5, 6}};

static void scope_prepare(float dt)
{
    sco_t *T = &sco[LY];
    uint32_t form = (uint32_t)SP[3] * 4u / 128u, ri = (uint32_t)SP[1] * 8u / 128u, i, h0;
    float a = (float)SC_RATIO[ri][0], b = (float)SC_RATIO[ri][1], w = 1.0f + (float)SP[2] * (4.0f / 127.0f);
    float cr, sr, px[SC_N + 1u], py[SC_N + 1u];
    uint32_t np = form == 3u ? SC_N : SC_N + 1u;
    T->ph = wrap(T->ph + dt * (float)SP[0] * 0.012f, TAU);
    T->rot = wrap(T->rot + dt * (float)SP[0] * 0.003f, TAU);
    cr = fm_cosf(T->rot);
    sr = fm_sinf(T->rot);
    for (i = 0; i < np; i++) {
        float t = TAU * (float)i / (float)SC_N, x, y;
        if (form == 0u) {                    /* waves at right angles: the classic figure, wide */
            px[i] = (float)CX + 64.0f * fm_sinf(a * t + T->ph);
            py[i] = (float)CY - 38.0f * fm_sinf(b * t);
            continue;
        }
        if (form == 3u) {                    /* a wave across, past both edges */
            float u = (float)i / (float)(SC_N - 1u) * 2.0f - 1.0f;
            px[i] = (float)CX + u * 86.0f;
            py[i] = (float)CY - 24.0f * fm_sinf(a * 3.14159265f * u + T->ph)
                    - 13.0f * fm_sinf(b * 6.2831853f * u - 2.0f * T->ph);
            continue;
        }
        if (form == 1u) {                    /* a rose: the distance out on two waves */
            float r = 0.62f * fm_cosf(a * t + T->ph) + 0.38f * fm_cosf(b * t - T->ph);
            x = r * fm_cosf(t);
            y = r * fm_sinf(t);
        } else {                             /* a wheel round a wheel */
            float c = (a + b) * t - T->ph;
            x = 0.6f * fm_cosf(a * t) + 0.4f * fm_cosf(-c);
            y = 0.6f * fm_sinf(a * t) + 0.4f * fm_sinf(-c);
        }
        px[i] = (float)CX + 41.0f * (x * cr - y * sr);
        py[i] = (float)CY - 41.0f * (x * sr + y * cr);
    }
    pl_n = 0;
    h0 = (uint32_t)(T->ph * (16.0f / TAU));
    for (i = 0; i + 1u < np; i++)
        pl_line(px[i], py[i], px[i + 1u], py[i + 1u], w, 15u, (i * 32u / SC_N + h0) & 15u, 0u);
    pl_sort();
}

/* ----------------------------------------------------------------- pulse --- */
/* outlines (FORM: circle, triangle, square, hexagon) born in the middle one after another and growing out past the
 * corners, dimmer as they go (gone only once they are past them), each turned a little more than the last; WIDTH the
 * lines', GAP the space between them */
typedef struct {
    float pos, rot;                          /* pos: in outlines (round 16: their hues and turns come round) */
} pul_t;
static pul_t pu[2];

static void pulse_prepare(float dt)
{
    static const uint8_t SIDES[4] = {0, 3, 4, 6};   /* (0: a circle, its sides by its size) */
    pul_t *T = &pu[LY];
    uint32_t form = (uint32_t)SP[3] * 4u / 128u, sides = SIDES[form], g0, j;
    float wid = 1.0f + (float)SP[1] * (7.0f / 127.0f), gap = 8.0f + (float)SP[2] * (40.0f / 127.0f), fr, rend;
    int32_t k, nk;
    rend = (sides ? 92.0f / fm_cosf(3.14159265f / (float)sides) : 92.0f) + wid;   /* its inside past the corners */
    T->pos = wrap(T->pos + dt * (float)SP[0] * 0.6f / gap, 16.0f);
    T->rot = wrap(T->rot + dt * (float)SP[0] * 0.003f, TAU);
    g0 = (uint32_t)T->pos;
    fr = T->pos - (float)g0;
    nk = (int32_t)(rend / gap) + 1;
    pl_n = 0;
    for (k = 0; k <= nk; k++) {
        float r = gap * ((float)k + fr), ri = fm_maxf(0.0f, r - wid), b = 1.0f - r / rend, step, a0;
        uint32_t id = (g0 - (uint32_t)k) & 15u, ns = sides ? sides : 8u + (uint32_t)(r * 0.28f);
        if (b <= 0.0f)
            continue;
        step = TAU / (float)ns;
        a0 = T->rot + (float)id * (TAU / 16.0f) - 1.5707963f;   /* (a whole turn as id comes round) */
        for (j = 0; j < ns; j++) {
            float c0 = fm_cosf(a0 + (float)j * step), s0 = fm_sinf(a0 + (float)j * step);
            float c1 = fm_cosf(a0 + (float)(j + 1u) * step), s1 = fm_sinf(a0 + (float)(j + 1u) * step);
            float tx[3], ty[3];
            uint32_t sh = (uint32_t)(b * 15.0f + 0.5f), hue = id * 3u;
            tx[0] = (float)CX + r * c0; ty[0] = (float)CY + r * s0;
            tx[1] = (float)CX + r * c1; ty[1] = (float)CY + r * s1;
            tx[2] = (float)CX + ri * c1; ty[2] = (float)CY + ri * s1;
            pl_add(tx, ty, sh, hue, 0u);
            tx[1] = (float)CX + ri * c0; ty[1] = (float)CY + ri * s0;
            pl_add(tx, ty, sh, hue, 0u);
        }
    }
    pl_sort();
}

/* ----------------------------------------------------------------- laser --- */
/* beams of light, thin and bright over a dimmer glow, fanned out and sweeping to and fro (each its own way); SPREAD
 * how wide the fan, COUNT how many (1..16), FORM: up from below, across from the lower corners, out from the middle
 * (turning), down from above and up from below */
typedef struct {
    float ph;                                /* turns, round 1 */
} las_t;
static las_t la[2];

static void laser_prepare(float dt)
{
    las_t *T = &la[LY];
    uint32_t form = (uint32_t)SP[3] * 4u / 128u, n = 1u + (uint32_t)SP[2] * 16u / 128u, i;
    float spread = 0.15f + (float)SP[1] * (1.25f / 127.0f);
    T->ph = wrap(T->ph + dt * (float)SP[0] * 0.004f, 1.0f);
    pl_n = 0;
    for (i = 0; i < n; i++) {
        uint32_t h = hash32(i * 0x9E3779B9u + 131u), hue = (i * 5u + 1u) & 15u;
        float u = n > 1u ? (float)i / (float)(n - 1u) - 0.5f : 0.0f;
        float sw = fm_sinf(TAU * (T->ph * (float)(1u + (h & 3u)) + frand(i, 133u)));
        float ox = (float)CX, oy = (float)FB_H + 4.0f, ang;
        switch (form) {
        case 0:
            ang = -1.5707963f + spread * (u + 0.3f * sw);
            break;
        case 1:
            if (i & 1u) {
                ox = -4.0f;
                ang = -0.7853982f + spread * 0.6f * (u + 0.3f * sw);
            } else {
                ox = (float)FB_W + 4.0f;
                ang = -2.3561945f - spread * 0.6f * (u + 0.3f * sw);
            }
            break;
        case 2:
            oy = (float)CY;
            ang = TAU * ((float)i / (float)n + T->ph) + spread * 0.5f * sw;
            break;
        default:
            if (i & 1u) {
                oy = -4.0f;
                ang = 1.5707963f + spread * (u + 0.3f * sw);
            } else
                ang = -1.5707963f + spread * (u + 0.3f * sw);
            break;
        }
        {
            float ex = ox + fm_cosf(ang) * 260.0f, ey = oy + fm_sinf(ang) * 260.0f;
            pl_line(ox, oy, ex, ey, 5.0f, 3u, hue, 1u);   /* the glow first (the bigger key) */
            pl_line(ox, oy, ex, ey, 1.4f, 15u, hue, 0u);
        }
    }
    pl_sort();
}

/* ---------------------------------------------------------------- spiral --- */
/* arms winding out of the middle on black (ARMS 1..8), turning; WIDTH how much of the turn they fill, CURL how tightly
 * they wind (0: straight spokes). Per pixel: its angle and distance (gen.c's polar tables), the arm's place from
 * them (a logarithmic spiral: the same at every size), a pixel's soft edge; dimmed into the middle where the arms
 * crowd closer than pixels. The hue goes out along the arms */
#define SPI_LOG 372u
static uint16_t spi_log[SPI_LOG];            /* log2 of a distance (1/4 pixels), Q8, + 512 (.bss: the pool's room
                                              * kept) */
typedef struct {
    float ph;                                /* 65536 a turn */
    uint32_t arms, w16, curl, p;
    uint16_t k[96];                          /* a pixel out (px): the edge's steepness (shade a unit, Q16) */
    uint8_t top[96];                         /* and the brightest it may be there */
} spi_t;
static spi_t spi[2];

static void spiral_init(void)
{
    uint32_t i;
    for (i = 0; i < SPI_LOG; i++)
        spi_log[i] = (uint16_t)fm_maxf(0.0f, fm_log2f(((float)i + 0.5f) * 0.25f) * 256.0f + 512.0f);   /* (under 0:
                                                                                    * nearer than any pixel) */
}

static void spiral_prepare(float dt)
{
    spi_t *T = &spi[LY];
    float curl = (float)SP[3] * (1.6f / 127.0f), K, a;
    uint32_t r;
    T->arms = 1u + (uint32_t)SP[1] * 8u / 128u;
    T->w16 = 6554u + (uint32_t)SP[2] * 52428u / 127u;
    T->curl = (uint32_t)(curl * 65536.0f);
    T->ph = wrap(T->ph + dt * (float)SP[0] * 400.0f, 65536.0f);
    T->p = (uint32_t)T->ph;
    a = (float)T->arms * (65536.0f / TAU);
    K = fm_sqrtf(a * a + (curl * 65536.0f / 0.6931472f) * (curl * 65536.0f / 0.6931472f));   /* the arms' pace a
                                                                                          * pixel, times out */
    for (r = 0; r < 96u; r++) {
        float rr = (float)r + 0.5f, k = 13.0f * rr / K * 65536.0f, f = (rr * 65536.0f / K - 3.0f) * 0.5f;
        T->k[r] = (uint16_t)(k > 65535.0f ? 65535.0f : k);
        T->top[r] = (uint8_t)(13.0f * fm_clampf(f, 0.0f, 1.0f) + 0.5f);   /* (13: the colour, not yet white) */
    }
}

static void spiral_rows(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    const spi_t *T = &spi[LY];
    uint32_t y, h;
    for (y = first_unit(a, part, n); y < b; y += n) {
        uint8_t *o = G + y * FB_W;
        uint32_t lower = y >= CY, j = lower ? y - CY : CY - 1u - y;
        const uint16_t *ra = pq_ang[j], *rr = pq_r[j];
        for (h = 0; h < 2u; h++) {           /* the left half, the right half */
            uint32_t base = h ? 0u : 32768u, x;
            int32_t sg = (h != 0u) == lower ? 1 : -1;
            for (x = 0; x < PQ_W; x++) {
                uint32_t i = h ? x : PQ_W - 1u - x, r16 = rr[i], rp = r16 >> 4;
                uint32_t ang = (base + (uint32_t)(sg * (int32_t)ra[i])) & 0xFFFFu, lg = spi_log[r16 >> 2];
                uint32_t s = (T->arms * ang + (T->curl * lg >> 8) - T->p) & 0xFFFFu, sh = 0;
                if (s < T->w16) {
                    uint32_t e = s < T->w16 - s ? s : T->w16 - s, v = e * T->k[rp] >> 16;
                    sh = v < T->top[rp] ? v : T->top[rp];
                }
                o[h * PQ_W + x] = sh ? (uint8_t)(sh << 4 | ((lg >> 6) & 15u)) : 0u;
            }
        }
    }
}

/* --------------------------------------------------------------- mandala --- */
/* rings of petals round a bright middle, each ring turning its own way (whole turns of one phase) and breathing;
 * LAYERS how many rings (1..6), POINTS the petals a ring (3..12), SIZE how far out. The petals' shapes go diamond,
 * spike, leaf from the middle out; a hue a ring */
typedef struct {
    float a;
} man_t;
static man_t mnd[2];
static const int8_t MAN_M[6] = {1, -1, 2, -1, 1, -2};

static void mandala_prepare(float dt)
{
    man_t *T = &mnd[LY];
    uint32_t layers = 1u + (uint32_t)SP[2] * 6u / 128u, pts = 3u + (uint32_t)SP[3] * 10u / 128u, l, k;
    float R = 20.0f + (float)SP[1] * (28.0f / 127.0f), step = TAU / (float)pts, dl = R / (float)layers;
    T->a = wrap(T->a + dt * (float)SP[0] * 0.01f, TAU);
    pl_n = 0;
    for (l = 0; l < layers; l++) {
        float rl = dl * ((float)l + 0.9f) * (1.0f + 0.08f * fm_sinf(2.0f * T->a + (float)l * 1.1f));
        float ri = rl - dl * 0.55f, ro = rl + dl * 0.75f, hw = step * 0.42f;
        float rot = T->a * (float)MAN_M[l] + ((l & 1u) ? step * 0.5f : 0.0f);
        uint32_t shape = l % 3u, hue = l * 3u + 1u, sh = 15u - l;
        for (k = 0; k < pts; k++) {
            float th = rot + (float)k * step, rm = shape == 2u ? ri + (ro - ri) * 0.68f : (ri + ro) * 0.5f;
            float tx[3], ty[3];
            if (shape == 1u) {               /* a spike out */
                tx[0] = (float)CX + ri * fm_cosf(th - hw); ty[0] = (float)CY + ri * fm_sinf(th - hw);
                tx[1] = (float)CX + ri * fm_cosf(th + hw); ty[1] = (float)CY + ri * fm_sinf(th + hw);
                tx[2] = (float)CX + ro * fm_cosf(th); ty[2] = (float)CY + ro * fm_sinf(th);
                pl_add(tx, ty, sh, hue, l * 8u + 4u);
                continue;
            }
            tx[0] = (float)CX + fm_maxf(ri, 0.0f) * fm_cosf(th); ty[0] = (float)CY + fm_maxf(ri, 0.0f) * fm_sinf(th);
            tx[1] = (float)CX + rm * fm_cosf(th - hw); ty[1] = (float)CY + rm * fm_sinf(th - hw);
            tx[2] = (float)CX + ro * fm_cosf(th); ty[2] = (float)CY + ro * fm_sinf(th);
            pl_add(tx, ty, sh, hue, l * 8u + 4u);
            tx[1] = (float)CX + rm * fm_cosf(th + hw); ty[1] = (float)CY + rm * fm_sinf(th + hw);
            pl_add(tx, ty, sh, hue, l * 8u + 4u);
        }
    }
    {                                        /* the middle */
        float rc = dl * 0.35f;
        for (k = 0; k < 10u; k++) {
            float t0 = TAU * (float)k / 10.0f, t1 = TAU * (float)(k + 1u) / 10.0f;
            float tx[3] = {(float)CX, (float)CX + rc * fm_cosf(t0), (float)CX + rc * fm_cosf(t1)};
            float ty[3] = {(float)CY, (float)CY + rc * fm_sinf(t0), (float)CY + rc * fm_sinf(t1)};
            pl_add(tx, ty, 15u, 0u, 0u);
        }
    }
    pl_sort();
}

/* ---------------------------------------------------------------- blocks --- */
/* a grid of blocks on black, lit and put out (each coming in and going out quickly, not at once), as FORM says: at
 * random, in a sweep across, in rings out from the middle, falling down the columns; AMOUNT how many are lit (0: a
 * few, 127: all), SCALE finer. The cells' shades made once a frame; per pixel, two tables say which cell (or the gap) */
#define BK_C 24u
#define BK_R 14u
static uint8_t bk_cell[BK_R][BK_C], bk_x[FB_W], bk_y[FB_H];   /* (one layer at a time: its prepare, then its rows) */
typedef struct {
    float t;                                 /* round 1 */
} blk_t;
static blk_t bkl[2];

static void blocks_prepare(float dt)
{
    blk_t *T = &bkl[LY];
    uint32_t form = (uint32_t)SP[3] * 4u / 128u, cs = 24u - (uint32_t)SP[1] * 16u / 127u, gw = cs >= 14u ? 2u : 1u;
    uint32_t nc = FB_W / cs + 2u, nr = FB_H / cs + 2u, i, j;
    int32_t x0 = (int32_t)CX - (int32_t)(nc * cs) / 2, y0 = (int32_t)CY - (int32_t)(nr * cs) / 2;
    float amt = 0.06f + (float)SP[2] * (0.94f / 127.0f), att = fm_minf(0.05f, amt * 0.5f);
    T->t = wrap(T->t + dt * (float)SP[0] * 0.006f, 1.0f);
    for (i = 0; i < FB_W; i++) {
        uint32_t u = (uint32_t)((int32_t)i - x0);
        bk_x[i] = (uint8_t)(u % cs < gw ? 255u : u / cs);
    }
    for (j = 0; j < FB_H; j++) {
        uint32_t u = (uint32_t)((int32_t)j - y0);
        bk_y[j] = (uint8_t)(u % cs < gw ? 255u : u / cs);
    }
    for (j = 0; j < nr; j++)
        for (i = 0; i < nc; i++) {
            uint32_t h = hash32(i * 0x9E3779B1u ^ j * 0x85EBCA77u ^ 0x5bd1e995u), hc = hash32(i * 0x632BE5ABu + 17u);
            float v, e;
            switch (form) {
            case 0: v = T->t * (float)(1u + (h & 1u)) + (float)(h >> 8) * (1.0f / 16777216.0f); break;
            case 1: v = 2.0f * T->t - (float)i * 0.08f + (float)(h >> 8) * (0.03f / 16777216.0f); break;
            case 2: {
                float di = (float)i - (float)(nc - 1u) * 0.5f, dj = (float)j - (float)(nr - 1u) * 0.5f;
                v = 2.0f * T->t - fm_sqrtf(di * di + dj * dj) * 0.16f;
                break;
            }
            default: v = T->t * (float)(1u + (hc & 1u)) + (float)(hc >> 8) * (1.0f / 16777216.0f) - (float)j * 0.07f;
            }
            v = frac1(v);
            if (amt >= 0.99f)
                e = 1.0f;
            else if (v >= amt || att <= 0.0f)
                e = 0.0f;
            else
                e = fm_minf(1.0f, fm_minf(v, amt - v) / att);
            bk_cell[j][i] = (uint8_t)((uint32_t)(e * 13.0f + 0.5f) << 4 | (h >> 4 & 15u));
        }
}

static void blocks_rows(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    uint32_t y, x;
    for (y = first_unit(a, part, n); y < b; y += n) {
        uint8_t *o = G + y * FB_W;
        uint32_t r = bk_y[y];
        if (r == 255u) {
            for (x = 0; x < FB_W; x++)
                o[x] = 0;
            continue;
        }
        for (x = 0; x < FB_W; x++) {
            uint32_t c = bk_x[x];
            o[x] = c == 255u ? 0u : bk_cell[r][c];
        }
    }
}

/* -------------------------------------------------------------- confetti --- */
/* flat pieces (FORM: squares, triangles, strips, all three) fluttering down past the bottom, round to above the top
 * while out of sight (a margin bigger than any piece and its sway), each turning and flipping over (its back the
 * other hue); SIZE how big, COUNT how many (24..160) */
#define CF_N 160u
typedef struct {
    float t;                                 /* round 1 */
} con_t;
static con_t cfe[2];

static void confetti_prepare(float dt)
{
    con_t *T = &cfe[LY];
    uint32_t form = (uint32_t)SP[3] * 4u / 128u, n = 24u + (uint32_t)SP[2] * 136u / 127u, i, k;
    float size = 4.0f + (float)SP[1] * (10.0f / 127.0f), M = size * 1.4f + 8.0f;
    T->t = wrap(T->t + dt * (float)SP[0] * 0.0025f, 1.0f);
    pl_n = 0;
    for (i = 0; i < n; i++) {
        uint32_t h = hash32(i * 0x9E3779B9u + 313u), kind = form < 3u ? form : (h >> 20) % 3u;
        float fall = (float)(1u + (h & 1u) + (h >> 1 & 1u)), spin = (float)(1u + (h >> 2 & 3u)) * ((h >> 4 & 1u) ? 1.0f : -1.0f);
        float flip = (float)(1u + (h >> 5 & 3u)), s = size * (0.6f + 0.8f * frand(i, 317u));
        float y = frac1(T->t * fall + frand(i, 331u)) * ((float)FB_H + 2.0f * M) - M;
        float x = frand(i, 337u) * ((float)FB_W + 20.0f) - 10.0f + 6.0f * fm_sinf(TAU * (T->t * 2.0f + frand(i, 341u)));
        float th = TAU * (T->t * spin + frand(i, 347u)), fl = fm_cosf(TAU * (T->t * flip + frand(i, 349u)));
        float c = fm_cosf(th), sn = fm_sinf(th), lx[4], ly[4], tx[3], ty[3];
        uint32_t nv, hue = (h >> 8 & 15u) + (fl < 0.0f ? 8u : 0u), sh = 4u + (uint32_t)(fm_fabsf(fl) * 11.0f + 0.5f);
        if (kind == 1u) {                    /* a triangle */
            lx[0] = 0.0f; ly[0] = -0.6f * s; lx[1] = -0.5f * s; ly[1] = 0.4f * s; lx[2] = 0.5f * s; ly[2] = 0.4f * s;
            nv = 3u;
        } else {                             /* a square, a strip */
            float hx = kind == 2u ? s : 0.5f * s, hy = kind == 2u ? 0.2f * s : 0.5f * s;
            lx[0] = -hx; ly[0] = -hy; lx[1] = hx; ly[1] = -hy; lx[2] = hx; ly[2] = hy; lx[3] = -hx; ly[3] = hy;
            nv = 4u;
        }
        for (k = 0; k < nv; k++) {           /* flipped (across squashed), turned, put in place */
            float qx = lx[k] * fl, qy = ly[k];
            lx[k] = x + qx * c - qy * sn;
            ly[k] = y + qx * sn + qy * c;
        }
        tx[0] = lx[0]; ty[0] = ly[0]; tx[1] = lx[1]; ty[1] = ly[1]; tx[2] = lx[2]; ty[2] = ly[2];
        pl_add(tx, ty, sh, hue, h & 63u);
        if (nv == 4u) {
            tx[1] = lx[2]; ty[1] = ly[2]; tx[2] = lx[3]; ty[2] = ly[3];
            pl_add(tx, ty, sh, hue, h & 63u);
        }
    }
    pl_sort();
}
