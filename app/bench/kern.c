/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 hacha */
/* Rasterbloom's bench kernels (bench.h). Each draws frame t into bench_idx, W x W, index = shade << 4 | hue. The
 * fixed-point code keeps to 32-bit products (no 64-bit multiply: base/bsp/docs/CPU.md); the float code uses the FPU
 * (single precision, fastmath.h). Tables are built in bench_setup, outside the timed frames. */
#include <stdint.h>
#include "plat.h"
#include "fastmath.h"
#include "bench.h"

const char *const KERN_NAME[K_N] = {"BASE", "TUNNEL", "VOXEL", "POLY", "MARCH-F", "MARCH-Q"};
const char *const MICRO_NAME[M_N] = {"FMAC", "IMAC", "FDIV", "IDIV", "FSQRT", "ISQRT"};

uint8_t bench_idx[BENCH_MAXW * BENCH_MAXW] PLAT_POOL;

static uint32_t K, W;                       /* the kernel and the resolution set up */
static uint32_t T;                          /* the frame bench_prepare set up */

static float atan2_approx(float y, float x)  /* to 1e-3 rad: for the tables only */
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

static inline uint32_t first_line(uint32_t a, uint32_t part, uint32_t n)   /* the first i >= a with i % n == part */
{
    return a + (part + n - a % n) % n;
}

static uint32_t isqrt32(uint32_t v)          /* floor(sqrt(v)): bit by bit, 16 rounds */
{
    uint32_t r = 0, b = 1u << 30;
    while (b > v)
        b >>= 2;
    while (b) {
        if (v >= r + b) {
            v -= r + b;
            r = (r >> 1) + b;
        } else {
            r >>= 1;
        }
        b >>= 2;
    }
    return r;
}

/* ------------------------------------------------------------------ base --- */
static void base_part(uint32_t r0, uint32_t r1, uint32_t part, uint32_t n)
{
    uint32_t x, y;
    for (y = first_line(r0, part, n); y < r1; y += n) {
        uint8_t *o = bench_idx + y * W;
        uint32_t sh = ((y + T) >> 3) & 15u;
        for (x = 0; x < W; x++)
            o[x] = (uint8_t)(sh << 4 | ((x + T) >> 2 & 15u));
    }
}

/* ---------------------------------------------------------------- tunnel --- */
/* per pixel: its angle (256 a turn) and its depth (K / r), from tables; the texture an XOR of the two, moved by t */
static uint8_t tun_ang[BENCH_MAXW * BENCH_MAXW] PLAT_POOL, tun_dep[BENCH_MAXW * BENCH_MAXW] PLAT_POOL;
static uint8_t tun_shade[256];

static void tunnel_setup(void)
{
    uint32_t x, y, i;
    float c = (float)W * 0.5f;
    for (y = 0; y < W; y++)
        for (x = 0; x < W; x++) {
            float dx = (float)x + 0.5f - c, dy = (float)y + 0.5f - c;
            float r = fm_sqrtf(dx * dx + dy * dy), d = 24.0f * (float)W / (r + 0.5f);
            float a = atan2_approx(dy, dx) * (256.0f / 6.2831853f);
            tun_ang[y * W + x] = (uint8_t)((int32_t)(a + 256.0f) & 255);
            tun_dep[y * W + x] = (uint8_t)(d > 255.0f ? 255 : (int32_t)d);
        }
    for (i = 0; i < 256u; i++)               /* deeper, darker */
        tun_shade[i] = (uint8_t)((15u - (i >> 4)) << 4);
}

static void tunnel_part(uint32_t r0, uint32_t r1, uint32_t part, uint32_t n)
{
    uint32_t i, y, u0 = T, v0 = 3u * T;
    for (y = first_line(r0, part, n); y < r1; y += n)
        for (i = y * W; i < (y + 1u) * W; i++) {
            uint32_t d = tun_dep[i], u = (tun_ang[i] + u0) & 255u, v = (d + v0) & 255u;
            bench_idx[i] = (uint8_t)(tun_shade[d] | ((u ^ v) >> 3 & 15u));
        }
}

/* ----------------------------------------------------------------- voxel --- */
/* a height map (256 x 256, wrapping), drawn column by column from near to far: each sample higher on the screen than
 * the column's top so far fills the rows between */
#define VX_ZMAX 192
static uint8_t vx_map[256 * 256] PLAT_POOL;
static int32_t vx_inv[VX_ZMAX + 64];         /* (W * 180) / z: the projection's scale at distance z */
static int32_t vx_px, vx_py, vx_cosa, vx_sina, vx_camh;   /* the camera: Q8 position, Q12 heading, height */

static void voxel_init(void)
{
    uint32_t x, y;
    for (y = 0; y < 256u; y++)
        for (x = 0; x < 256u; x++) {
            float fx = (float)x * (6.2831853f / 256.0f), fy = (float)y * (6.2831853f / 256.0f);
            float h = 110.0f + 48.0f * fm_sinf(fx * 2.0f) * fm_cosf(fy * 3.0f) + 30.0f * fm_sinf((fx + fy) * 5.0f)
                    + 14.0f * fm_sinf(fx * 11.0f + fm_sinf(fy * 7.0f) * 2.0f) + 8.0f * fm_cosf(fy * 17.0f + fx * 3.0f);
            vx_map[y * 256u + x] = (uint8_t)(h < 0.0f ? 0 : h > 255.0f ? 255 : (int32_t)h);
        }
}

static void voxel_setup(void)
{
    int32_t z;
    for (z = 1; z < VX_ZMAX + 64; z++)
        vx_inv[z] = (int32_t)(W * 180u) / z;
}

static void voxel_prepare(void)
{
    float a = (float)T * 0.006f;
    int32_t h;
    vx_cosa = (int32_t)(fm_cosf(a) * 4096.0f);
    vx_sina = (int32_t)(fm_sinf(a) * 4096.0f);
    vx_px = (int32_t)(T * 180u) + ((vx_cosa * 40) >> 4);   /* forward along a drifting line (Q8) */
    vx_py = (int32_t)(T * 70u) + ((vx_sina * 40) >> 4);
    h = vx_map[((uint32_t)vx_py >> 8 & 255u) * 256u + ((uint32_t)vx_px >> 8 & 255u)];
    vx_camh = h + 60;
}

static void voxel_part(uint32_t c0, uint32_t c1, uint32_t part, uint32_t n)   /* columns c0 .. c1-1 */
{
    uint32_t x;
    int32_t horizon = (int32_t)W * 2 / 5;
    for (x = first_line(c0, part, n); x < c1; x += n) {
        int32_t k = (int32_t)((2 * x + 1) * 2867u / W) - 2867;   /* -0.7 .. 0.7 in Q12 */
        int32_t dx = vx_cosa - ((vx_sina * k) >> 12), dy = vx_sina + ((vx_cosa * k) >> 12);
        int32_t ybuf = (int32_t)W, z = 1, y;
        uint8_t *col = bench_idx + x;
        while (z < VX_ZMAX && ybuf > 0) {
            uint32_t mx = (uint32_t)(vx_px + ((dx * z) >> 4)) >> 8 & 255u, my = (uint32_t)(vx_py + ((dy * z) >> 4)) >> 8 & 255u;
            int32_t h = vx_map[my * 256u + mx];
            int32_t sy = horizon + (((vx_camh - h) * vx_inv[z]) >> 8);
            if (sy < 0)
                sy = 0;
            if (sy < ybuf) {
                uint8_t c = (uint8_t)((15 - z * 13 / VX_ZMAX) << 4 | (h >> 4));
                for (y = sy; y < ybuf; y++)
                    col[(uint32_t)y * W] = c;
                ybuf = sy;
            }
            z += 1 + (z >> 5);
        }
        for (y = 0; y < ybuf; y++)           /* the sky */
            col[(uint32_t)y * W] = (uint8_t)((4 + y * 8 / (int32_t)W) << 4 | 9);
    }
}

/* ------------------------------------------------------------------ poly --- */
/* a torus of 16 x 10 quads (320 triangles), turned and projected once a frame (bench_prepare), its facing triangles
 * sorted far to near and filled flat, each core its own rows */
#define TU 16
#define TV 10
#define NVERT (TU * TV)
#define NTRI (TU * TV * 2)
static int16_t mv[NVERT][3];                 /* the mesh, Q12 */
static int16_t mn[NTRI][3];                  /* each triangle's normal, Q12 */
static uint16_t mt[NTRI][3];
static int32_t pv[NVERT][3];                 /* turned: x, y in Q4 screen pixels, z in Q12 */
typedef struct { int32_t x[3], y[3]; uint8_t c; } tri_t;
static tri_t vis[NTRI];
static uint32_t nvis;

static void poly_init(void)
{
    uint32_t i, j, n = 0;
    for (i = 0; i < TU; i++)
        for (j = 0; j < TV; j++) {
            float u = (float)i * (6.2831853f / TU), v = (float)j * (6.2831853f / TV);
            float r = 1.0f + 0.42f * fm_cosf(v);
            mv[i * TV + j][0] = (int16_t)(r * fm_cosf(u) * 4096.0f);
            mv[i * TV + j][1] = (int16_t)(0.42f * fm_sinf(v) * 4096.0f);
            mv[i * TV + j][2] = (int16_t)(r * fm_sinf(u) * 4096.0f);
        }
    for (i = 0; i < TU; i++)
        for (j = 0; j < TV; j++) {
            uint16_t a = (uint16_t)(i * TV + j), b = (uint16_t)(((i + 1) % TU) * TV + j);
            uint16_t c = (uint16_t)(((i + 1) % TU) * TV + (j + 1) % TV), d = (uint16_t)(i * TV + (j + 1) % TV);
            uint16_t q[2][3] = {{a, b, c}, {a, c, d}};
            uint32_t s;
            for (s = 0; s < 2u; s++, n++) {
                float e1[3], e2[3], nn[3], l;
                uint32_t k;
                for (k = 0; k < 3u; k++) {
                    mt[n][k] = q[s][k];
                    e1[k] = (float)(mv[q[s][1]][k] - mv[q[s][0]][k]);
                    e2[k] = (float)(mv[q[s][2]][k] - mv[q[s][0]][k]);
                }
                nn[0] = e1[1] * e2[2] - e1[2] * e2[1];
                nn[1] = e1[2] * e2[0] - e1[0] * e2[2];
                nn[2] = e1[0] * e2[1] - e1[1] * e2[0];
                l = fm_rsqrtf(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2] + 1e-12f) * 4096.0f;
                for (k = 0; k < 3u; k++)
                    mn[n][k] = (int16_t)(nn[k] * l);
            }
        }
}

static void poly_prepare(void)
{
    static uint16_t order[NTRI], bucket[64];
    static int32_t key[NTRI];
    float ax = (float)T * 0.021f, ay = (float)T * 0.013f;
    float cx = fm_cosf(ax), sx = fm_sinf(ax), cy = fm_cosf(ay), sy = fm_sinf(ay);
    int32_t m[3][3], focal = (int32_t)W * 15 / 16, half = (int32_t)W * 8;   /* half: the centre, Q4 */
    uint32_t i, k, n;
    /* turn about y, then about x (Q12) */
    m[0][0] = (int32_t)(cy * 4096.0f);       m[0][1] = 0;                        m[0][2] = (int32_t)(sy * 4096.0f);
    m[1][0] = (int32_t)(sx * sy * 4096.0f);  m[1][1] = (int32_t)(cx * 4096.0f);  m[1][2] = (int32_t)(-sx * cy * 4096.0f);
    m[2][0] = (int32_t)(-cx * sy * 4096.0f); m[2][1] = (int32_t)(sx * 4096.0f);  m[2][2] = (int32_t)(cx * cy * 4096.0f);
    for (i = 0; i < NVERT; i++) {
        int32_t v[3], z;
        for (k = 0; k < 3u; k++)
            v[k] = (m[k][0] * mv[i][0] + m[k][1] * mv[i][1] + m[k][2] * mv[i][2]) >> 12;
        z = v[2] + 13107;                    /* 3.2 away */
        pv[i][0] = half + v[0] * focal * 16 / z;
        pv[i][1] = half - v[1] * focal * 16 / z;
        pv[i][2] = z;
    }
    for (k = 0; k < 64u; k++)
        bucket[k] = 0;
    n = 0;
    for (i = 0; i < NTRI; i++) {             /* the facing triangles, by depth */
        const uint16_t *t = mt[i];
        int32_t ex1 = pv[t[1]][0] - pv[t[0]][0], ey1 = pv[t[1]][1] - pv[t[0]][1];
        int32_t ex2 = pv[t[2]][0] - pv[t[0]][0], ey2 = pv[t[2]][1] - pv[t[0]][1];
        int32_t z = pv[t[0]][2] + pv[t[1]][2] + pv[t[2]][2], b;
        if (ex1 * ey2 - ey1 * ex2 >= 0)
            continue;
        b = (z - 3 * 7000) * 64 / (3 * 12600);
        key[i] = b < 0 ? 0 : b > 63 ? 63 : b;
        order[n++] = (uint16_t)i;
        bucket[key[i]]++;
    }
    {                                        /* far to near: a counting sort on the buckets */
        static uint16_t sorted[NTRI];
        uint32_t start[64], acc = 0;
        int32_t b;
        for (b = 63; b >= 0; b--) {
            start[b] = acc;
            acc += bucket[b];
        }
        for (i = 0; i < n; i++)
            sorted[start[key[order[i]]]++] = order[i];
        nvis = n;
        for (i = 0; i < n; i++) {
            uint32_t ti = sorted[i];
            const uint16_t *t = mt[ti];
            /* the light from the upper left, in front: the turned normal's dot with it */
            int32_t nx = (m[0][0] * mn[ti][0] + m[0][1] * mn[ti][1] + m[0][2] * mn[ti][2]) >> 12;
            int32_t ny = (m[1][0] * mn[ti][0] + m[1][1] * mn[ti][1] + m[1][2] * mn[ti][2]) >> 12;
            int32_t nz = (m[2][0] * mn[ti][0] + m[2][1] * mn[ti][1] + m[2][2] * mn[ti][2]) >> 12;
            int32_t l = (-nx * 1638 + ny * 2048 - nz * 3154) >> 12, s = 2 + (l < 0 ? -l : l) * 13 / 4096;
            for (k = 0; k < 3u; k++) {
                vis[i].x[k] = pv[t[k]][0];
                vis[i].y[k] = pv[t[k]][1];
            }
            vis[i].c = (uint8_t)((s > 15 ? 15 : s) << 4 | (((ti >> 1) / TV) & 7u) | 8u);
        }
    }
}

static void tri_fill(const tri_t *t, int32_t r0, int32_t r1, uint32_t part, uint32_t n)   /* rows r0 .. r1-1, i % n ==
                                                                                            * part (Q4 vertices,
                                                                                            * pixel centres) */
{
    int32_t x0 = t->x[0], y0 = t->y[0], x1 = t->x[1], y1 = t->y[1], x2 = t->x[2], y2 = t->y[2], s, y;
    int32_t ya, yb;
    if (y0 > y1) { s = y0; y0 = y1; y1 = s; s = x0; x0 = x1; x1 = s; }
    if (y1 > y2) { s = y1; y1 = y2; y2 = s; s = x1; x1 = x2; x2 = s; }
    if (y0 > y1) { s = y0; y0 = y1; y1 = s; s = x0; x0 = x1; x1 = s; }
    if (y2 == y0)
        return;
    ya = (y0 + 7) >> 4;                      /* the first row whose centre (y * 16 + 8) is at or below y0 */
    yb = (y2 + 7) >> 4;
    if (ya < r0)
        ya = r0;
    if (yb > r1)
        yb = r1;
    if (ya >= yb)
        return;
    for (y = (int32_t)first_line((uint32_t)ya, part, n); y < yb; y += (int32_t)n) {
        int32_t yc = y * 16 + 8, xl, xr, xa, xb;
        uint8_t *o;
        xl = x0 + (x2 - x0) * (yc - y0) / (y2 - y0);   /* the long edge */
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
        if (xb > (int32_t)W)
            xb = (int32_t)W;
        o = bench_idx + (uint32_t)y * W;
        for (; xa < xb; xa++)
            o[xa] = t->c;
    }
}

static void poly_part(uint32_t r0, uint32_t r1, uint32_t part, uint32_t n)
{
    uint32_t i, x, y;
    for (y = first_line(r0, part, n); y < r1; y += n) {              /* the background: a dim gradient */
        uint8_t c = (uint8_t)((1 + y * 3 / W) << 4 | 2);
        for (x = 0; x < W; x++)
            bench_idx[y * W + x] = c;
    }
    for (i = 0; i < nvis; i++)
        tri_fill(&vis[i], (int32_t)r0, (int32_t)r1, part, n);
}

/* ----------------------------------------------------------------- march --- */
/* a torus turning over a floor, by sphere tracing; the shade from the steps taken (no normals), the hue from what
 * was hit. Float and Q12 versions of the same scene */
#define MSTEPS 32
static float mf_c1, mf_s1, mf_c2, mf_s2;
static int32_t mq_c1, mq_s1, mq_c2, mq_s2;

static void march_prepare(void)
{
    float a = (float)T * 0.019f, b = (float)T * 0.031f;
    mf_c1 = fm_cosf(a); mf_s1 = fm_sinf(a); mf_c2 = fm_cosf(b); mf_s2 = fm_sinf(b);
    mq_c1 = (int32_t)(mf_c1 * 4096.0f); mq_s1 = (int32_t)(mf_s1 * 4096.0f);
    mq_c2 = (int32_t)(mf_c2 * 4096.0f); mq_s2 = (int32_t)(mf_s2 * 4096.0f);
}

static void marchf_part(uint32_t r0, uint32_t r1, uint32_t part, uint32_t n)
{
    uint32_t x, y;
    float inv = 2.0f / (float)W;
    for (y = first_line(r0, part, n); y < r1; y += n)
        for (x = 0; x < W; x++) {
            float u = ((float)x + 0.5f) * inv - 1.0f, v = 1.0f - ((float)y + 0.5f) * inv;
            float l = fm_rsqrtf(u * u + v * v + 1.96f), dx = u * l, dy = v * l, dz = 1.4f * l, t = 0.0f;
            uint32_t i, hit = 0;
            for (i = 0; i < MSTEPS; i++) {
                float px = dx * t, py = dy * t, pz = dz * t - 3.2f, q, qx, dt, df;
                float y1 = py * mf_c1 - pz * mf_s1, z1 = py * mf_s1 + pz * mf_c1;   /* turned about x, then y */
                float x2 = px * mf_c2 + z1 * mf_s2, z2 = z1 * mf_c2 - px * mf_s2;
                qx = fm_sqrtf(x2 * x2 + z2 * z2) - 1.0f;
                dt = fm_sqrtf(qx * qx + y1 * y1) - 0.38f;
                df = py + 1.3f;
                q = dt < df ? dt : df;
                if (q < 0.004f) {
                    hit = dt < df ? 1u : 2u;
                    break;
                }
                t += q;
                if (t > 7.0f)
                    break;
            }
            bench_idx[y * W + x] = hit ? (uint8_t)((15u - i * 13u / MSTEPS) << 4 | (hit == 1u ? 12u : 4u))
                                       : (uint8_t)((2u + y * 4u / W) << 4 | 9u);
        }
}

static void marchq_part(uint32_t r0, uint32_t r1, uint32_t part, uint32_t n)
{
    uint32_t x, y;
    for (y = first_line(r0, part, n); y < r1; y += n)
        for (x = 0; x < W; x++) {
            int32_t u = (int32_t)((2 * x + 1) * 4096u / W) - 4096, v = 4096 - (int32_t)((2 * y + 1) * 4096u / W);
            int32_t l = (int32_t)isqrt32((uint32_t)(u * u + v * v + 5734 * 5734));   /* |(u, v, 1.4)|, Q12 */
            int32_t dx = u * 4096 / l, dy = v * 4096 / l, dz = 5734 * 4096 / l, t = 0;
            uint32_t i, hit = 0;
            for (i = 0; i < MSTEPS; i++) {
                int32_t px = (dx * t) >> 12, py = (dy * t) >> 12, pz = ((dz * t) >> 12) - 13107, q, qx, dt, df;
                int32_t y1 = (py * mq_c1 - pz * mq_s1) >> 12, z1 = (py * mq_s1 + pz * mq_c1) >> 12;
                int32_t x2 = (px * mq_c2 + z1 * mq_s2) >> 12, z2 = (z1 * mq_c2 - px * mq_s2) >> 12;
                if (x2 > 24576 || x2 < -24576 || z2 > 24576 || z2 < -24576 || y1 > 24576 || y1 < -24576)
                    break;
                qx = (int32_t)isqrt32((uint32_t)(x2 * x2 + z2 * z2)) - 4096;
                dt = (int32_t)isqrt32((uint32_t)(qx * qx + y1 * y1)) - 1556;
                df = py + 5325;
                q = dt < df ? dt : df;
                if (q < 16) {
                    hit = dt < df ? 1u : 2u;
                    break;
                }
                t += q;
                if (t > 28672)
                    break;
            }
            bench_idx[y * W + x] = hit ? (uint8_t)((15u - i * 13u / MSTEPS) << 4 | (hit == 1u ? 12u : 4u))
                                       : (uint8_t)((2u + y * 4u / W) << 4 | 9u);
        }
}

/* ------------------------------------------------------------------ frame --- */
void bench_init(void)
{
    voxel_init();
    poly_init();
}

void bench_setup(uint32_t k, uint32_t w)
{
    K = k;
    W = w > BENCH_MAXW ? BENCH_MAXW : w;
    if (K == K_TUNNEL)
        tunnel_setup();
    else if (K == K_VOXEL)
        voxel_setup();
}

void bench_prepare(uint32_t t)
{
    T = t;
    if (K == K_VOXEL)
        voxel_prepare();
    else if (K == K_POLY)
        poly_prepare();
    else if (K == K_MARCH_F || K == K_MARCH_Q)
        march_prepare();
}

void bench_part(uint32_t a, uint32_t b, uint32_t part, uint32_t n)
{
    if (b > W)
        b = W;
    switch (K) {
    case K_BASE: base_part(a, b, part, n); break;
    case K_TUNNEL: tunnel_part(a, b, part, n); break;
    case K_VOXEL: voxel_part(a, b, part, n); break;
    case K_POLY: poly_part(a, b, part, n); break;
    case K_MARCH_F: marchf_part(a, b, part, n); break;
    case K_MARCH_Q: marchq_part(a, b, part, n); break;
    default: break;
    }
}

uint32_t bench_round(void)                   /* lines a round: the frames whose lines are heavy go in rounds */
{
    return K == K_MARCH_F || K == K_MARCH_Q ? 8u : W;
}

uint32_t bench_sum(void)
{
    uint32_t i, h = 2166136261u;
    for (i = 0; i < W * W; i++)
        h = (h ^ bench_idx[i]) * 16777619u;
    return h;
}

/* ------------------------------------------------------------------ micro --- */
static volatile uint32_t micro_sink;
static volatile float micro_fsink;

uint32_t bench_micro(uint32_t m, uint32_t (*ticks)(void))
{
    uint32_t i, t0, acc = 1;
    float f = 1.0f, d = 1.0f;
    t0 = ticks();
    switch (m) {
    case M_FMAC:
        for (i = 0; i < 65536u; i++)
            f = f * 0.99991f + 0.5f;
        break;
    case M_IMAC:
        for (i = 0; i < 65536u; i++)
            acc = acc * 1103515245u + 12345u;
        break;
    case M_FDIV:
        for (i = 0; i < 65536u; i++) {
            d += 1.0f;
            f += 3.0f / d;
        }
        break;
    case M_IDIV:
        for (i = 0; i < 65536u; i++)
            acc += 1000000007u / (i + 1u);
        break;
    case M_FSQRT:
        for (i = 0; i < 65536u; i++) {
            d += 1.0f;
            f += fm_sqrtf(d);
        }
        break;
    case M_ISQRT:
        for (i = 0; i < 65536u; i++)
            acc += isqrt32(i * 31u + 7u);
        break;
    default:
        break;
    }
    t0 = ticks() - t0;
    micro_sink = acc;
    micro_fsink = f;
    return t0;
}
