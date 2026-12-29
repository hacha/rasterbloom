/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 hacha */
/* Spaces made of polygons, gone through: PILLARS, SLABS, RIBBON, DEBRIS. Part of gen.c (included there: its statics,
 * its -O2). The eye at 0 looking along z (y up, x right); each polygon cut where it nears the eye and well off the
 * screen's sides (dp_poly), so a thing passing by is drawn as far as it shows; lit by its face, darker far off (black
 * at the far end: nothing comes into sight at once) */

#define DP_FOCAL ((float)FB_H * 1.1f)
#define DP_NEAR 0.1f
#define DP_GUARD 4.5f                        /* x / z (y / z) past which cut away: 450 pixels off the middle, inside
                                              * pl_add's 600 */
static const float DP_L[3] = {-0.4f, 0.5f, -0.77f};   /* the light: from up left, behind the eye */

static float dp_side(uint32_t k, const v3_t *p)   /* on the kept side of cut k: >= 0 */
{
    switch (k) {
    case 0: return p->z - DP_NEAR;
    case 1: return DP_GUARD * p->z - p->x;
    case 2: return DP_GUARD * p->z + p->x;
    case 3: return DP_GUARD * p->z - p->y;
    default: return DP_GUARD * p->z + p->y;
    }
}

static void dp_poly(const v3_t *v, uint32_t n, uint32_t shade, uint32_t hue, uint32_t key)   /* a flat convex
                                              * polygon (3 or 4 corners, in order round it), cut, as triangles */
{
    v3_t a[12], b[12], *in = a, *out = b, *t;   /* (each cut adds one corner at most: 9) */
    float sx[12], sy[12];
    uint32_t na = n, nb, i, k;
    if (!shade || n < 3u || n > 4u)
        return;
    for (i = 0; i < n; i++)
        a[i] = v[i];
    for (k = 0; k < 5u; k++) {
        nb = 0;
        for (i = 0; i < na; i++) {
            const v3_t *p = &in[i], *q = &in[i + 1u < na ? i + 1u : 0u];
            float dp = dp_side(k, p), dq = dp_side(k, q);
            if (dp >= 0.0f)
                out[nb++] = *p;
            if ((dp >= 0.0f) != (dq >= 0.0f)) {
                float s = dp / (dp - dq);
                out[nb].x = p->x + (q->x - p->x) * s;
                out[nb].y = p->y + (q->y - p->y) * s;
                out[nb].z = p->z + (q->z - p->z) * s;
                nb++;
            }
        }
        if (nb < 3u)
            return;
        t = in;
        in = out;
        out = t;
        na = nb;
    }
    for (i = 0; i < na; i++) {
        float iz = DP_FOCAL / in[i].z;
        sx[i] = (float)CX + in[i].x * iz;
        sy[i] = (float)CY - in[i].y * iz;
    }
    for (i = 1; i + 1u < na; i++) {
        float tx[3] = {sx[0], sx[i], sx[i + 1u]}, ty[3] = {sy[0], sy[i], sy[i + 1u]};
        pl_add(tx, ty, shade, hue, key);
    }
}

static uint32_t dp_shade(float lit, float z, float far)   /* lit 0..1 at depth z: 0..15, 0 at far */
{
    float f = 1.0f - z / far;
    if (f <= 0.0f)
        return 0;
    if (f > 1.0f)
        f = 1.0f;
    return (uint32_t)(lit * f * f * 15.0f + 0.5f);
}

static uint32_t dp_key(float z, float far)   /* 0 near .. 63 far */
{
    return z <= 0.0f ? 0u : z >= far ? 63u : (uint32_t)(z * 63.0f / far);
}

/* the eye's turn: about y (looking left, right: c, s its cos and sin), then down (pc, ps) */
typedef struct {
    float c, s, pc, ps;
} dp_eye_t;

static v3_t dp_turn(const dp_eye_t *e, float x, float y, float z)
{
    v3_t r;
    float x1 = x * e->c - z * e->s, z1 = x * e->s + z * e->c;
    r.x = x1;
    r.y = y * e->pc + z1 * e->ps;
    r.z = z1 * e->pc - y * e->ps;
    return r;
}

/* a box from the eye, lo..hi on each axis (not yet turned), turned as the eye, its faces towards the eye each lit
 * lit[face] (+x, -x, +y, -y, +z, -z). Corner k: bit 0 x, 1 y, 2 z (set: hi) */
static void dp_box(const float *lo, const float *hi, const dp_eye_t *e, const float *lit, float far, uint32_t hue)
{
    static const uint8_t FACE[6][4] = {{1, 3, 7, 5}, {0, 4, 6, 2}, {2, 6, 7, 3}, {0, 1, 5, 4}, {4, 5, 7, 6},
                                       {0, 2, 3, 1}};
    int vis[6];
    v3_t P[8], q[4];
    float zc;
    uint32_t k, f, key;
    vis[0] = hi[0] < 0.0f;                   /* (a face towards the eye: the eye on its outer side; turning keeps it) */
    vis[1] = lo[0] > 0.0f;
    vis[2] = hi[1] < 0.0f;
    vis[3] = lo[1] > 0.0f;
    vis[4] = hi[2] < 0.0f;
    vis[5] = lo[2] > 0.0f;
    for (k = 0; k < 8u; k++)
        P[k] = dp_turn(e, (k & 1u) ? hi[0] : lo[0], (k & 2u) ? hi[1] : lo[1], (k & 4u) ? hi[2] : lo[2]);
    zc = (P[0].z + P[7].z) * 0.5f;
    key = dp_key(zc, far);
    for (f = 0; f < 6u; f++) {
        if (!vis[f])
            continue;
        for (k = 0; k < 4u; k++)
            q[k] = P[FACE[f][k]];
        dp_poly(q, 4u, dp_shade(lit[f], zc, far), hue, key);
    }
}

/* a walk forward through rows (PILLARS, SLABS): how far into the row (0..1), which row (each its own randoms), the
 * sway's phase */
typedef struct {
    float f, ph, bob;
    int32_t row;
} walk_t;

static void walk_on(walk_t *T, float d)
{
    T->f += d;
    while (T->f >= 1.0f) {
        T->f -= 1.0f;
        T->row++;
    }
    while (T->f < 0.0f) {
        T->f += 1.0f;
        T->row--;
    }
}

static uint32_t cell_hash(int32_t row, int32_t i, uint32_t salt)
{
    return hash32((uint32_t)row * 0x9E3779B9u ^ (uint32_t)i * 0x85EBCA6Bu ^ salt);
}

/* --------------------------------------------------------------- pillars --- */
/* down an aisle of pillars (each its own width and depth) standing in rows on a floor of bands, the dark beyond: GAP
 * how far apart, HEIGHT how tall (low: blocks to look down on; high: up out of sight), SWAY the aisle's winding (the
 * eye looking along it). Drawn row by row from the far end, the outer ones first; the floor before them all */
#define PI_ROWS 9
static walk_t pil[2];

static void pillars_prepare(float dt)
{
    static const float LIT[6] = {0.45f, 0.62f, 1.0f, 0.3f, 0.3f, 0.8f};
    walk_t *T = &pil[LY];
    float S = 1.4f + (float)SP[1] * (2.2f / 127.0f), w = S * 0.16f, H = 0.5f + (float)SP[2] * (7.5f / 127.0f);
    float far = S * (float)PI_ROWS, amp = (S * 0.5f - w) * 0.8f * (float)SP[3] * (1.0f / 127.0f), cx, yaw, c, s;
    int32_t j, i, nc = (int32_t)((float)PI_ROWS * 0.95f) + 2, m;
    dp_eye_t e;
    walk_on(T, dt * (float)SP[0] * 0.06f / S);
    T->ph = wrap(T->ph + dt * (0.3f + (float)SP[0] * 0.004f), TAU);
    cx = amp * fm_sinf(T->ph);
    yaw = amp / S * 0.6f * fm_cosf(T->ph);
    c = e.c = fm_cosf(yaw);
    s = e.s = fm_sinf(yaw);
    e.pc = 1.0f;
    e.ps = 0.0f;
    pl_n = 0;
    for (j = PI_ROWS; j >= 0; j--) {         /* the floor: a band a row, two shades in turn */
        float z0 = ((float)j - T->f) * S, z1 = z0 + S, X = far * 1.2f, zc = z0 + S * 0.5f;
        v3_t q[4];
        float xs[4] = {-X, X, X, -X}, zs[4] = {z0, z0, z1, z1};
        uint32_t k, odd = (uint32_t)(T->row + j) & 1u;
        for (k = 0; k < 4u; k++)
            q[k] = dp_turn(&e, xs[k] - cx, -1.0f, zs[k]);
        dp_poly(q, 4u, dp_shade(odd ? 0.34f : 0.2f, zc, far), ((uint32_t)(T->row + j) * 2u + 8u) & 15u, 63u);
    }
    for (j = PI_ROWS - 1; j >= -1; j--) {
        float zc = ((float)j + 0.5f - T->f) * S;
        for (m = nc; m >= 0; m--)            /* outer ones first, both sides (m 0: the two by the aisle) */
            for (i = -m - 1; i <= m; i += 2 * m + 1) {
                uint32_t h = cell_hash(T->row + j, i, 333667u);
                float px = ((float)i + 0.5f) * S - cx, xr = px * c - zc * s, zr = px * s + zc * c;
                float hh = H * (1.0f - 0.35f * (float)(h >> 24) * (1.0f / 255.0f));
                float wx = w * (0.6f + 0.4f * (float)(h >> 8 & 255u) * (1.0f / 255.0f));   /* (each its own across and
                                              * deep: 0.6 .. 1 of w) */
                float wz = w * (0.6f + 0.4f * (float)(h >> 16 & 255u) * (1.0f / 255.0f));
                float lo[3] = {px - wx, -1.0f, zc - wz}, hi[3] = {px + wx, -1.0f + hh, zc + wz};
                if (zr + w < DP_NEAR || fm_fabsf(xr) - 1.5f * w > (zr + 1.5f * w) * 0.9f)
                    continue;
                dp_box(lo, hi, &e, LIT, far, ((uint32_t)(T->row + j) * 2u) & 15u);
            }
    }
    pl_sort();
}

/* ----------------------------------------------------------------- slabs --- */
/* over and through slabs floating in the dark at many heights, some under the eye, some over it, each bobbing
 * (WAVE), the eye looking down a little: SIZE theirs, SPREAD how far up and down they lie (0: a floor of them below).
 * A slab a cell, some cells empty; each its own size, place, hue. Drawn as PILLARS' */
#define SL_ROWS 8
#define SL_S 2.4f
static walk_t slb[2];

static void slabs_prepare(float dt)
{
    static const float LIT[6] = {0.5f, 0.6f, 1.0f, 0.35f, 0.4f, 0.75f};
    walk_t *T = &slb[LY];
    float sz = 0.15f + (float)SP[1] * (0.3f / 127.0f), spread = 0.3f + (float)SP[2] * (4.4f / 127.0f);
    float wave = (float)SP[3] * (0.5f / 127.0f), far = SL_S * (float)SL_ROWS, cx, yaw, c, s;
    int32_t j, i, nc = (int32_t)((float)SL_ROWS * 0.95f) + 2, m;
    dp_eye_t e;
    walk_on(T, dt * (float)SP[0] * 0.06f / SL_S);
    T->ph = wrap(T->ph + dt * (0.25f + (float)SP[0] * 0.003f), TAU);
    T->bob = wrap(T->bob + dt * 1.3f, TAU);
    cx = 0.7f * fm_sinf(T->ph);
    yaw = 0.12f * fm_cosf(T->ph);
    c = e.c = fm_cosf(yaw);
    s = e.s = fm_sinf(yaw);
    e.pc = 0.95f;                            /* (looking down a little: 0.32) */
    e.ps = 0.31f;
    pl_n = 0;
    for (j = SL_ROWS - 1; j >= -1; j--)
        for (m = nc; m >= 0; m--)
            for (i = -m - 1; i <= m; i += 2 * m + 1) {
                uint32_t h = cell_hash(T->row + j, i, 92821u), h2 = hash32(h + 1u);
                float r1 = (float)(h >> 8 & 255u) * (1.0f / 255.0f), r2 = (float)(h >> 16 & 255u) * (1.0f / 255.0f);
                float r3 = (float)(h >> 24) * (1.0f / 255.0f), r4 = (float)(h2 & 255u) * (1.0f / 255.0f);
                float r5 = (float)(h2 >> 8 & 255u) * (1.0f / 255.0f), r6 = (float)(h2 >> 16 & 255u) * (1.0f / 255.0f);
                float ax = SL_S * sz * (0.6f + 0.8f * r1), az = SL_S * sz * (0.6f + 0.8f * r2);
                float t = (0.035f + 0.07f * r3) * (0.6f + sz * 2.0f);
                float yb = -0.9f + (r4 - 0.5f) * spread, y = yb + wave * fm_sinf(T->bob + r5 * TAU);
                float px = ((float)i + 0.5f + (r6 - 0.5f) * 0.4f) * SL_S - cx;
                float pz = ((float)j + 0.5f - T->f + (r3 - 0.5f) * 0.4f) * SL_S;
                float xr = px * c - pz * s, zr = px * s + pz * c;
                float lo[3], hi[3];
                if (yb < 0.0f ? y > -t - 0.15f : y < t + 0.15f)   /* (each keeps to its side of the eye: under
                                              * it or over it, never through it) */
                    y = yb < 0.0f ? -t - 0.15f : t + 0.15f;
                lo[0] = px - ax;
                lo[1] = y - t;
                lo[2] = pz - az;
                hi[0] = px + ax;
                hi[1] = y + t;
                hi[2] = pz + az;
                if ((h & 255u) < 64u)        /* (an empty cell) */
                    continue;
                if ((zr + az + ax) * e.pc - (y - t) * e.ps < DP_NEAR || fm_fabsf(xr) - ax > (zr + az) * 0.9f + 1.0f)
                    continue;                /* (looking down: one under the eye shows a little past it) */
                dp_box(lo, hi, &e, LIT, far, h2 >> 28);
            }
    pl_sort();
}

/* ---------------------------------------------------------------- ribbon --- */
/* bands (COUNT 1..4) winding on ahead into the dark round the way the eye goes, twisting (TWIST; 64 flat), WIDTH
 * theirs; their two faces two hues, each length lighter and darker in turn, the lengths coming by. Lengths fixed
 * along the way (so they come by): RB_L each, as far as 20 */
#define RB_L 0.5f
typedef struct {
    float pos, mx, my, tw, spin;             /* pos: round 2 RB_L (the lengths' turn kept) */
} rib_t;
static rib_t rib[2];

static void ribbon_prepare(float dt)
{
    rib_t *T = &rib[LY];
    float ds = dt * (float)SP[0] * 0.06f, tw = ((float)SP[1] - 64.0f) * (1.2f / 64.0f);
    float W = 0.06f + (float)SP[2] * (0.45f / 127.0f), far = RB_L * (float)(RB_SEG - 1u);
    uint32_t n = 1u + (uint32_t)SP[3] * 4u / 128u, r, m, k;
    v3_t (*E)[2][RB_SEG] = vs.rb.E;
    T->pos = wrap(T->pos + ds, 2.0f * RB_L);
    T->mx = wrap(T->mx + ds * 0.31f, TAU);
    T->my = wrap(T->my + ds * 0.23f, TAU);
    T->tw = wrap(T->tw + ds * tw, TAU);
    T->spin = wrap(T->spin + dt * 0.08f, TAU);
    for (r = 0; r < n; r++) {                /* the edges where each length starts */
        float a = (float)r * TAU / (float)n + T->spin;
        for (m = 0; m < RB_SEG; m++) {       /* (round the way, never across it: by the eye, not through it) */
            float d = (float)m * RB_L - T->pos;
            float ph = a + 0.7f * fm_sinf(T->mx + 0.31f * d + (float)r * 1.7f);
            float rho = 1.2f + 0.3f * fm_sinf(T->my + 0.23f * d + (float)r * 2.3f);
            float x = rho * fm_cosf(ph), y = 0.85f * rho * fm_sinf(ph);
            float th = T->tw + tw * d + (float)r * 1.1f, ex = W * fm_cosf(th), ey = W * fm_sinf(th);
            E[r][0][m].x = x - ex;
            E[r][0][m].y = y - ey;
            E[r][0][m].z = d;
            E[r][1][m].x = x + ex;
            E[r][1][m].y = y + ey;
            E[r][1][m].z = d;
        }
    }
    pl_n = 0;
    for (m = RB_SEG - 1u; m-- > 0u;)         /* far to near */
        for (r = 0; r < n; r++) {
            v3_t q[4] = {E[r][0][m], E[r][1][m], E[r][1][m + 1u], E[r][0][m + 1u]};
            float ux = q[1].x - q[0].x, uy = q[1].y - q[0].y, uz = q[1].z - q[0].z;
            float vx = q[3].x - q[0].x, vy = q[3].y - q[0].y, vz = q[3].z - q[0].z;
            float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx, l, lit, zc;
            int back;
            if (q[3].z < DP_NEAR)
                continue;
            l = fm_rsqrtf(nx * nx + ny * ny + nz * nz + 1e-12f);
            back = nx * q[0].x + ny * q[0].y + nz * q[0].z > 0.0f;
            zc = (q[0].z + q[3].z) * 0.5f;
            lit = (0.3f + 0.7f * fm_fabsf((nx * DP_L[0] + ny * DP_L[1] + nz * DP_L[2]) * l))
                * (m & 1u ? 1.0f : 1.0f - 0.2f * fm_clampf((zc - 0.5f) * 0.5f, 0.0f, 1.0f));   /* (the lengths' shades
                                              * alike near the eye: one there is half the screen) */
            k = (r * 4u + (back ? 8u : 2u)) & 15u;
            dp_poly(q, 4u, dp_shade(lit, zc, far), k, dp_key(zc, far));
        }
    pl_sort();
}

/* ---------------------------------------------------------------- debris --- */
/* through a drift of solids (FORM: tetrahedra, cubes, octahedra, all three), each tumbling, coming at the eye and by
 * it, the whole slowly rolling: COUNT how many (8..64), SIZE how big. Each pass its own place (as STARS'); drawn far to
 * near, each its faces towards the eye */
#define DB_N 64u
#define DB_Z 15.0f
#define DB_LAP 16.0f
typedef struct {
    float pos, rot, roll;
    uint32_t lap;
} deb_t;
static deb_t deb[2];
static const int8_t DB_V[3][8][3] = {
    {{1, 1, 1}, {1, -1, -1}, {-1, 1, -1}, {-1, -1, 1}},
    {{-1, -1, -1}, {1, -1, -1}, {-1, 1, -1}, {1, 1, -1}, {-1, -1, 1}, {1, -1, 1}, {-1, 1, 1}, {1, 1, 1}},
    {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
static const uint8_t DB_NV[3] = {4, 8, 6}, DB_NF[3] = {4, 6, 8}, DB_FN[3] = {3, 4, 3};
static const uint8_t DB_F[3][8][4] = {
    {{1, 2, 3}, {0, 3, 2}, {0, 1, 3}, {0, 2, 1}},
    {{1, 3, 7, 5}, {0, 4, 6, 2}, {2, 6, 7, 3}, {0, 1, 5, 4}, {4, 5, 7, 6}, {0, 2, 3, 1}},
    {{0, 2, 4}, {0, 4, 3}, {0, 3, 5}, {0, 5, 2}, {1, 4, 2}, {1, 3, 4}, {1, 5, 3}, {1, 2, 5}}};
static const float DB_SC[3] = {0.577f, 0.577f, 1.0f};   /* (to the same reach) */

static void debris_prepare(float dt)
{
    deb_t *T = &deb[LY];
    uint32_t n = 8u + (uint32_t)SP[1] * 56u / 127u, form = SP[3] >> 5, i, k, f, c;
    float size = 0.12f + (float)SP[2] * (0.5f / 127.0f), cr, sr, zs[DB_N];
    uint8_t ord[DB_N];
    T->pos += dt * (float)SP[0] * 0.06f;
    while (T->pos >= DB_LAP) {
        T->pos -= DB_LAP;
        T->lap++;
    }
    while (T->pos < 0.0f) {
        T->pos += DB_LAP;
        T->lap--;
    }
    T->rot = wrap(T->rot + dt * 0.9f, TAU * 8.0f);
    T->roll = wrap(T->roll + dt * (0.05f + (float)SP[0] * 0.002f), TAU);
    cr = fm_cosf(T->roll);
    sr = fm_sinf(T->roll);
    for (i = 0; i < n; i++) {                /* where each is: z, far first */
        float q = T->pos + frand(i, 11u) * DB_LAP;
        zs[i] = DB_Z - (q >= DB_LAP ? q - DB_LAP : q);
        ord[i] = (uint8_t)i;
    }
    for (i = 1; i < n; i++)
        for (k = i; k > 0u && zs[ord[k - 1u]] < zs[ord[k]]; k--) {
            uint8_t t = ord[k];
            ord[k] = ord[k - 1u];
            ord[k - 1u] = t;
        }
    pl_n = 0;
    for (c = 0; c < n; c++) {
        uint32_t o = ord[c], lap = T->lap + (T->pos + frand(o, 11u) * DB_LAP >= DB_LAP ? 1u : 0u);
        uint32_t salt = lap * 0x2545F491u + o * 0x9E3779B9u, fm = form < 3u ? form : hash32(salt) % 3u, nv, nf;
        float z = zs[o], x = (frand(salt, 3u) - 0.5f) * 7.0f, y = (frand(salt, 4u) - 0.5f) * 4.4f, x1;
        float reach = size * (0.6f + 0.8f * frand(salt, 5u)), s = reach * DB_SC[fm], ax[3], ang, ca, sa, P[8][3], d;
        v3_t V[8], q[4];
        if (z + reach < DP_NEAR || z - reach > DB_Z)
            continue;
        d = fm_sqrtf(x * x + y * y);         /* (none through the eye: off the way by its reach at least) */
        if (d < reach + 0.15f) {
            if (d < 1e-3f) {
                x = 1.0f;
                y = 0.0f;
                d = 1.0f;
            }
            x *= (reach + 0.15f) / d;
            y *= (reach + 0.15f) / d;
        }
        x1 = x * cr - y * sr;                /* the roll */
        y = x * sr + y * cr;
        x = x1;
        rand_dir(ax, o, salt);
        ang = T->rot * (float)(3u + (hash32(salt ^ 6u) & 7u)) * 0.125f + TAU * frand(salt, 7u);   /* (eighths: whole
                                              * turns where rot wraps) */
        ca = fm_cosf(ang);
        sa = fm_sinf(ang);
        nv = DB_NV[fm];
        nf = DB_NF[fm];
        for (k = 0; k < nv; k++) {           /* turned about its axis, scaled, put there */
            float v0 = (float)DB_V[fm][k][0], v1 = (float)DB_V[fm][k][1], v2 = (float)DB_V[fm][k][2];
            float kv = ax[0] * v0 + ax[1] * v1 + ax[2] * v2;
            P[k][0] = (v0 * ca + (ax[1] * v2 - ax[2] * v1) * sa + ax[0] * kv * (1.0f - ca)) * s;
            P[k][1] = (v1 * ca + (ax[2] * v0 - ax[0] * v2) * sa + ax[1] * kv * (1.0f - ca)) * s;
            P[k][2] = (v2 * ca + (ax[0] * v1 - ax[1] * v0) * sa + ax[2] * kv * (1.0f - ca)) * s;
            V[k].x = P[k][0] + x;
            V[k].y = P[k][1] + y;
            V[k].z = P[k][2] + z;
        }
        for (f = 0; f < nf; f++) {
            uint32_t fn = DB_FN[fm], e;
            float mx = 0.0f, my = 0.0f, mz = 0.0f, cx = 0.0f, cy = 0.0f, cz = 0.0f, l, lit;
            for (e = 0; e < fn; e++) {
                const float *p = P[DB_F[fm][f][e]];
                mx += p[0];
                my += p[1];
                mz += p[2];
                q[e] = V[DB_F[fm][f][e]];
                cx += q[e].x;
                cy += q[e].y;
                cz += q[e].z;
            }
            if (mx * cx + my * cy + mz * cz >= 0.0f)   /* (its middle out from the solid's: the way it faces) */
                continue;
            l = fm_rsqrtf(mx * mx + my * my + mz * mz + 1e-12f);
            lit = 0.25f + 0.75f * fm_fabsf((mx * DP_L[0] + my * DP_L[1] + mz * DP_L[2]) * l);
            dp_poly(q, fn, dp_shade(lit, z, DB_Z), (hash32(salt) >> 28), dp_key(z, DB_Z));
        }
    }
    pl_sort();
}
