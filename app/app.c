/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 hacha */
/* Rasterbloom: a video synthesizer. The engine (engine/) draws a 160 x 90 picture, one byte a pixel; this file makes
 * the frames, the palette that turns those bytes into colours, the panel and the pages, and sends the picture to a
 * computer as a USB camera (320 x 180, MJPEG).
 *
 * A frame, on the first core, the second taking every other unit of each part: the source (rb_gen), the post pass
 * (rb_post: mirror, mosaic, glitch, feedback) into the next frame buffer, then, while a computer takes the camera,
 * the JPEG in rows (rb_jpeg_row: every other row the second core's, joined in order). Between those parts the screen
 * is fed: the picture (scaled 1.5 x, 240 x 135, in three bands of 45 rows) and the panel under it (the header, the
 * steps, the four knobs), each part sent when the screen has taken the last one, so neither waits for the other.
 *
 * Pages: HOME, SEL (the source's knobs; ALGO picks the source from any page), FX (two rows: SELECT or FX again), EDIT
 * (colour), GLO (settings). K1..K4 the page's knobs; MASTER the picture's brightness. Part of the unity build
 * (device/unity.c, host/plat_host.c), after the platform: gfx.c and lcd.c are in scope. */
#include "rb.h"

/* -------------------------------------------------------------- parameters --- */
/* one table: every knob's parameter, its range and default; the pages list them. Values 0..max */
enum {
    P_SPEED, P_PALETTE, P_HUE, P_CYCLE, P_LIGHT,
    P_S1, P_S2, P_S3, P_S4,                  /* the source's own four (kept per source) */
    P_ZOOM, P_ROT, P_FB, P_TRAIL,
    P_MIRROR, P_MOSAIC, P_GLITCH,
    P_N, P_NONE = 255
};
enum { PK_NUM, PK_CENTER, PK_ENUM };         /* shown as 0..max, as -64..63, as a name */
typedef struct {
    const char *name;
    uint8_t max, def, kind;
    const char *const *names;                /* PK_ENUM */
} pdef_t;

#define NPAL 10u
static const char *const PAL_NAME[NPAL] = {"SPECTRUM", "EMBER", "ICE", "ACID", "NEON", "DUSK", "MOSS", "SIGNAL", "DUO",
                                           "MONO"};
static const char *const MIRROR_NAME[4] = {"OFF", "SIDE", "FLIP", "QUAD"};

static const pdef_t PDEF[P_N] = {
    [P_SPEED] = {"SPEED", 127, 64, PK_NUM, 0},
    [P_PALETTE] = {"PALETTE", NPAL - 1u, 0, PK_ENUM, PAL_NAME},
    [P_HUE] = {"HUE", 15, 0, PK_NUM, 0},
    [P_CYCLE] = {"CYCLE", 127, 64, PK_CENTER, 0},
    [P_LIGHT] = {"LIGHT", 127, 96, PK_NUM, 0},
    [P_S1] = {"S1", 127, 64, PK_NUM, 0},
    [P_S2] = {"S2", 127, 64, PK_NUM, 0},
    [P_S3] = {"S3", 127, 64, PK_NUM, 0},
    [P_S4] = {"S4", 127, 32, PK_NUM, 0},
    [P_ZOOM] = {"ZOOM", 127, 72, PK_CENTER, 0},
    [P_ROT] = {"ROTATE", 127, 64, PK_CENTER, 0},
    [P_FB] = {"FEEDBACK", 127, 0, PK_NUM, 0},
    [P_TRAIL] = {"TRAIL HUE", 127, 64, PK_CENTER, 0},
    [P_MIRROR] = {"MIRROR", 3, 0, PK_ENUM, MIRROR_NAME},
    [P_MOSAIC] = {"MOSAIC", 127, 0, PK_NUM, 0},
    [P_GLITCH] = {"GLITCH", 127, 0, PK_NUM, 0},
};

static uint8_t pv[P_N];                      /* the values (P_S1..P_S4: the current source's, from sv) */
static uint8_t sv[SRC_N][4];                 /* each source's own four */
static uint32_t cur_src = SRC_TUNNEL;

static const uint8_t SRC_DEF[SRC_N][4] = {
    {48, 72, 40, 0}, {40, 50, 30, 32}, {50, 64, 70, 40}, {50, 64, 30, 70}, {60, 64, 40, 50},
};

static void src_set(uint32_t s)              /* the source, its four knobs with it */
{
    uint32_t k;
    for (k = 0; k < 4u; k++)
        sv[cur_src][k] = pv[P_S1 + k];
    cur_src = s % SRC_N;
    for (k = 0; k < 4u; k++)
        pv[P_S1 + k] = sv[cur_src][k];
}

static void params_default(void)
{
    uint32_t i, k;
    for (i = 0; i < P_N; i++)
        pv[i] = PDEF[i].def;
    for (i = 0; i < SRC_N; i++)
        for (k = 0; k < 4u; k++)
            sv[i][k] = SRC_DEF[i][k];
    for (k = 0; k < 4u; k++)
        pv[P_S1 + k] = sv[cur_src][k];
}

/* ------------------------------------------------------------------- pages --- */
enum { PG_HOME, PG_SRC, PG_FX, PG_COLOR, PG_SET, PG_N };
static const char *const PAGE_NAME[PG_N] = {"HOME", "SOURCE", "EFFECTS", "COLOUR", "SETTINGS"};
#define PG_ROWS 2u
static const uint8_t PAGE_P[PG_N][PG_ROWS][4] = {
    [PG_HOME] = {{P_SPEED, P_HUE, P_FB, P_GLITCH}, {P_NONE, P_NONE, P_NONE, P_NONE}},
    [PG_SRC] = {{P_S1, P_S2, P_S3, P_S4}, {P_NONE, P_NONE, P_NONE, P_NONE}},
    [PG_FX] = {{P_ZOOM, P_ROT, P_FB, P_TRAIL}, {P_MIRROR, P_MOSAIC, P_NONE, P_GLITCH}},
    [PG_COLOR] = {{P_PALETTE, P_HUE, P_CYCLE, P_LIGHT}, {P_NONE, P_NONE, P_NONE, P_NONE}},
    [PG_SET] = {{P_NONE, P_NONE, P_NONE, P_NONE}, {P_NONE, P_NONE, P_NONE, P_NONE}},
};
static const uint8_t PAGE_NROWS[PG_N] = {1, 1, 2, 1, 1};
static const uint8_t PAGE_BTN[PG_N] = {B_HOME, B_SEL, B_FX, B_EDIT, B_GLO};

static struct {
    uint32_t page, row;
    uint32_t btn;
} ui;

/* ---------------------------------------------------------------- settings --- */
#define SET_MAGIC 0x52425331u                /* "RBS1": the settings record; another magic loads defaults */
typedef struct {
    uint32_t magic;
    uint8_t show_fps, show_load;             /* in the panel's header */
    uint8_t pad[2];
} settings_t;
static settings_t set;
static uint8_t set_dirty;

static void settings_load(void)
{
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || set.magic != SET_MAGIC
        || set.show_fps > 1u || set.show_load > 1u) {
        set.magic = SET_MAGIC;
        set.show_fps = set.show_load = 0;
        set.pad[0] = set.pad[1] = 0;
    }
}

static void settings_save(void)              /* leaving the page: written if changed (no job outstanding then) */
{
    if (set_dirty && plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0)
        set_dirty = 0;
}

/* ----------------------------------------------------------------- palette --- */
/* 16 colours a palette; a byte's hue picks one (turned by HUE and CYCLE), its shade the brightness: up from black
 * to the colour, then on towards white (LIGHT: where the colour is reached). MASTER over all of it */
static const uint32_t PALS[NPAL][16] = {
    {0xF2E8D8u, 0xFF5A36u, 0xFFB000u, 0xE8F03Cu, 0x8AF05Au, 0x28D8A0u, 0x20C8F0u, 0x3C78FFu,
     0x7A50FFu, 0x5AA8FFu, 0xD050F0u, 0xFF4C9Au, 0x40F0E0u, 0xA0FF80u, 0xFF8C5Au, 0xC8C8FFu},
    {0xFF3010u, 0xFF6020u, 0xFF9030u, 0xFFC040u, 0xFFE070u, 0xFFB050u, 0xE04020u, 0xC02010u,
     0xFF7040u, 0xFFA060u, 0xFFD090u, 0xF05030u, 0xD03018u, 0xFF8028u, 0xFFF0B0u, 0xA01808u},
    {0x80E0FFu, 0x40B0FFu, 0x2070F0u, 0x60D0E0u, 0xC0F0FFu, 0x3090D0u, 0x1850C0u, 0x90C0FFu,
     0xE0F8FFu, 0x50A0E0u, 0x70F0F0u, 0x2040A0u, 0xA0E0F0u, 0x4080FFu, 0xD0E8FFu, 0x30C0E8u},
    {0xC8FF20u, 0xFF20D0u, 0x20FF80u, 0xFFF020u, 0x8020FFu, 0x20FFE8u, 0xFF6010u, 0xE0FF60u,
     0xFF50FFu, 0x40FF40u, 0xFFFF80u, 0xA040FFu, 0x10E0A0u, 0xFF3080u, 0xD0FF00u, 0x60FFD0u},
    {0xFF2EB8u, 0x20F0FFu, 0x9040FFu, 0xFF60E0u, 0x40A0FFu, 0xF040FFu, 0x00FFD0u, 0x6060FFu,
     0xFF80F0u, 0x30D0FFu, 0xC050FFu, 0xFF40A0u, 0x50FFF0u, 0x8070FFu, 0xFFA0FFu, 0x2080FFu},
    {0xFF8060u, 0xC05090u, 0x7040A0u, 0xFFB070u, 0xE06080u, 0x9050B0u, 0xFFD090u, 0xF07070u,
     0x6050C0u, 0xFFA080u, 0xD070A0u, 0x8060D0u, 0xFFC0A0u, 0xB04080u, 0x5040A0u, 0xFFE0B0u},
    {0x40C070u, 0x80D050u, 0x20A080u, 0xA0E070u, 0x30B0A0u, 0x60D090u, 0xC0F080u, 0x209060u,
     0x50C0B0u, 0x90E0A0u, 0x40A050u, 0x70F0C0u, 0x30C080u, 0xB0D060u, 0x60B090u, 0xD0F0A0u},
    {0xFF2020u, 0xFFFFFFu, 0xFF2020u, 0xFFFFFFu, 0xFF2020u, 0xFFFFFFu, 0xFF2020u, 0xFFFFFFu,
     0xFF2020u, 0xFFFFFFu, 0xFF2020u, 0xFFFFFFu, 0xFF2020u, 0xFFFFFFu, 0xFF2020u, 0xFFFFFFu},
    {0x20E0FFu, 0xFF30B0u, 0x20E0FFu, 0xFF30B0u, 0x20E0FFu, 0xFF30B0u, 0x20E0FFu, 0xFF30B0u,
     0x20E0FFu, 0xFF30B0u, 0x20E0FFu, 0xFF30B0u, 0x20E0FFu, 0xFF30B0u, 0x20E0FFu, 0xFF30B0u},
    {0xFFFFFFu, 0xFFFFFFu, 0xFFFFFFu, 0xFFFFFFu, 0xFFFFFFu, 0xFFFFFFu, 0xFFFFFFu, 0xFFFFFFu,
     0xFFFFFFu, 0xFFFFFFu, 0xFFFFFFu, 0xFFFFFFu, 0xFFFFFFu, 0xFFFFFFu, 0xFFFFFFu, 0xFFFFFFu},
};
static uint16_t bpal[256];                   /* the screen's: RGB565, byte-swapped for the panel */
static uint8_t prgb[256][3];                 /* the camera's: 8-bit RGB (the JPEG's table) */
static uint32_t pal_key;                     /* what the last build was from (a change: build again) */
static float hue_acc;

static void palette_build(uint32_t hoff, uint32_t master)
{
    const uint32_t *P = PALS[pv[P_PALETTE] % NPAL];
    uint32_t key = hoff | (uint32_t)pv[P_PALETTE] << 4 | (uint32_t)pv[P_LIGHT] << 8 | master << 16, s, h;
    uint32_t knee = 4u + pv[P_LIGHT] * 10u / 127u;   /* 4..14: the shade where the colour is reached */
    if (key == pal_key)
        return;
    pal_key = key;
    for (h = 0; h < 16u; h++) {
        uint32_t c = P[(h + hoff) & 15u], cr = c >> 16 & 255u, cg = c >> 8 & 255u, cb = c & 255u;
        for (s = 0; s < 16u; s++) {
            uint32_t r, g, b, i = s << 4 | h;
            if (s <= knee) {
                r = cr * s / knee;
                g = cg * s / knee;
                b = cb * s / knee;
            } else {                         /* past the colour: towards white, up to 70 % */
                uint32_t w = (s - knee) * 180u / (15u - knee + 1u);
                r = cr + (255u - cr) * w / 256u;
                g = cg + (255u - cg) * w / 256u;
                b = cb + (255u - cb) * w / 256u;
            }
            r = r * master >> 12;
            g = g * master >> 12;
            b = b * master >> 12;
            prgb[i][0] = (uint8_t)r;
            prgb[i][1] = (uint8_t)g;
            prgb[i][2] = (uint8_t)b;
            bpal[i] = swap16((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3));
        }
    }
    rb_jpeg_lut((const uint8_t (*)[3])prgb);  /* (between frames: no encode running) */
}

/* ------------------------------------------------------------------ frames --- */
static uint8_t frm[2][FB_N] PLAT_POOL;        /* the frames: frm[shown] complete (on screen, to the camera, fed back) */
static uint32_t shown;
static uint32_t frame_no;
static uint32_t last_ticks;

static volatile uint32_t c1_ticks;           /* the second core's time in jobs (the load shown) */
static uint32_t job_round, job_units;
static uint32_t cpu2_dropped;
static void (*job_fn)(uint32_t, uint32_t, uint32_t, uint32_t);

static void job(uint32_t a)                  /* the second core: its half of a round */
{
    uint32_t t0 = plat_ticks24(), b = a + job_round;
    job_fn(a, b < job_units ? b : job_units, 1, 2);
    c1_ticks += plat_ticks24() - t0;
}

static void scr_feed(void);

/* fn over units 0..units-1 in rounds, the second core taking every other unit of each round */
static void split(void (*fn)(uint32_t, uint32_t, uint32_t, uint32_t), uint32_t units, uint32_t round)
{
    uint32_t a;
    job_fn = fn;
    job_round = round;
    job_units = units;
    for (a = 0; a < units; a += round) {
        uint32_t b = a + round < units ? a + round : units;
        if (plat_cpu2_on() && plat_cpu2_run(job, a)) {
            fn(a, b, 0, 2);
            if (plat_cpu2_wait() != 0) {
                cpu2_dropped++;
                fn(a, b, 1, 2);
            }
        } else {
            fn(a, b, 0, 1);
        }
        scr_feed();
    }
}

static float frame_dt(void)                  /* seconds since the last frame (the host: its simulated time) */
{
#ifdef PLAT_HOST
    uint32_t now = plat_ms();
    float dt = (float)(now - last_ticks) * 1e-3f;
#else
    uint32_t now = plat_ticks24();
    float dt = (float)((now - last_ticks) / PLAT_TICKS_PER_US) * 1e-6f;
#endif
    last_ticks = now;
    return dt > 0.2f ? 0.2f : dt;
}

static void make_frame(void)                 /* the next frame into frm[shown ^ 1], then shown */
{
    uint32_t k;
    float dt = frame_dt();
    rb_frame_t f;
    hue_acc += dt * ((float)pv[P_CYCLE] - 64.0f) * (6.0f / 64.0f);   /* up to 6 hues a second either way */
    while (hue_acc >= 16.0f)
        hue_acc -= 16.0f;
    while (hue_acc < 0.0f)
        hue_acc += 16.0f;
    palette_build((pv[P_HUE] + (uint32_t)(int32_t)hue_acc) & 15u, plat_master());
    f.src = cur_src;
    f.frame = frame_no++;
    f.dt = dt * (float)pv[P_SPEED] * (1.0f / 64.0f);
    for (k = 0; k < 4u; k++)
        f.sp[k] = pv[P_S1 + k];
    f.fb_amt = pv[P_FB];
    f.fb_zoom = pv[P_ZOOM];
    f.fb_rot = pv[P_ROT];
    f.fb_hue = pv[P_TRAIL];
    f.mirror = pv[P_MIRROR];
    f.mosaic = pv[P_MOSAIC];
    f.glitch = pv[P_GLITCH];
    f.punch = 0;
    rb_prepare(&f, frm[shown ^ 1u], frm[shown]);
    split(rb_gen, rb_units(), rb_round());
    split(rb_post, FB_H, 15u);
    shown ^= 1u;
}

/* ------------------------------------------------------------------ screen --- */
/* The picture 1.5 x (240 x 135: each 2 x 2 pixels as 3 x 3) in three bands of 45 rows; under it the panel. Each part
 * goes when the screen has taken the last one (lcd_idle): from the gaps in the frame's work */
#define PIC_H 135u
#define BAND 45u
static uint16_t band_px[240u * BAND] PLAT_POOL;
enum { UI_HEAD = 1u, UI_STEPS = 2u, UI_KNOBS = 4u, UI_ALL = 7u };
static struct {
    uint8_t on;                              /* the picture and the panel on the screen (not the settings page) */
    uint32_t band, left;                     /* the next band; bands of the newest frame still to send */
    uint32_t ui_dirty;
    uint32_t bands;
    uint32_t t_sec, b_sec, f_sec, c1_sec, c0_acc;
    uint32_t usb10, lcd10, c0, c1;           /* the last second: frame rates (tenths), the cores' load (%) */
    int32_t rnd, enc, bytes;                 /* smoothed: render and encode (us), the JPEG's size */
} scr;

static void pic_band(uint32_t b)             /* band b of frm[shown], scaled, to the screen */
{
    const uint8_t *src = frm[shown] + b * 30u * FB_W;
    uint32_t r, x;
    for (r = 0; r < 30u; r += 2u) {
        uint16_t *o0 = band_px + (r / 2u * 3u) * 240u, *o1 = o0 + 240u, *o2 = o1 + 240u;
        const uint8_t *s0 = src + r * FB_W, *s1 = s0 + FB_W;
        for (x = 0; x < FB_W; x += 2u) {     /* 2 pixels -> 3, 2 rows -> 3 */
            uint16_t a = bpal[s0[x]], c = bpal[s0[x + 1u]], d = bpal[s1[x]], e = bpal[s1[x + 1u]];
            uint32_t ox = x / 2u * 3u;
            o0[ox] = o0[ox + 1u] = o1[ox] = o1[ox + 1u] = a;
            o0[ox + 2u] = o1[ox + 2u] = c;
            o2[ox] = o2[ox + 1u] = d;
            o2[ox + 2u] = e;
        }
    }
    lcd_blit(0, b * BAND, 240, BAND, band_px);
}

static void ui_draw(uint32_t part);

static void scr_feed(void)
{
    uint32_t p;
    if (!scr.on || !lcd_idle())
        return;
    if (scr.left) {
        scr.left--;
        pic_band(scr.band);
        scr.band = scr.band + 1u < 3u ? scr.band + 1u : 0u;
        scr.bands++;
        return;
    }
    for (p = 1u; p <= UI_KNOBS; p <<= 1)
        if (scr.ui_dirty & p) {
            scr.ui_dirty &= ~p;
            ui_draw(p);
            return;
        }
}

/* ------------------------------------------------------------------- text --- */
static void put_uint(char **p, uint32_t v)
{
    char t[12];
    int n = 0;
    do {
        t[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v);
    while (n)
        *(*p)++ = t[--n];
}
static void put_int(char **p, int32_t v)
{
    if (v < 0) {
        *(*p)++ = '-';
        v = -v;
    }
    put_uint(p, (uint32_t)v);
}
static void put_str(char **p, const char *s)
{
    while (*s)
        *(*p)++ = *s++;
}
static void put_ms(char **p, uint32_t us)    /* "12.3" */
{
    put_uint(p, us / 1000u);
    *(*p)++ = '.';
    put_uint(p, us / 100u % 10u);
}
static void put_tenths(char **p, uint32_t v)
{
    put_uint(p, v / 10u);
    *(*p)++ = '.';
    put_uint(p, v % 10u);
}

/* the console (development): lines kept until it takes them (the host prints them at once) */
#ifndef PLAT_HOST
static char out_buf[2048];
static uint32_t out_w, out_r;
#endif
static void out_line(const char *s)
{
#ifdef PLAT_HOST
    printf("%s\n", s);
    fflush(stdout);
#else
    if (out_r == out_w)
        out_r = out_w = 0;
    while (*s && out_w < sizeof out_buf - 2u)
        out_buf[out_w++] = *s++;
    if (out_w <= sizeof out_buf - 2u) {
        out_buf[out_w++] = '\r';
        out_buf[out_w++] = '\n';
    }
#endif
}
static void out_flush(void)
{
#ifndef PLAT_HOST
    if (out_r < out_w && plat_console_open())
        out_r += plat_console_write(out_buf + out_r, out_w - out_r);
#endif
}

/* ------------------------------------------------------------------- panel --- */
static const char *pname(uint32_t p)         /* a knob's name: the source's own for P_S1..P_S4 */
{
    return p >= P_S1 && p <= P_S4 ? SRC_KNOB[cur_src][p - P_S1] : PDEF[p].name;
}

static void pvalue(char *t, uint32_t p)
{
    char *q = t;
    if (PDEF[p].kind == PK_ENUM)
        put_str(&q, PDEF[p].names[pv[p]]);
    else if (PDEF[p].kind == PK_CENTER)
        put_int(&q, (int32_t)pv[p] - 64);
    else
        put_uint(&q, pv[p]);
    *q = 0;
}

static void ui_draw(uint32_t part)
{
    char t[64], *p = t;
    if (part == UI_HEAD) {                   /* y 135..152: the page; the source, or the rates and the load */
        cv_begin(240, 18, C_BLACK);
        put_str(&p, PAGE_NAME[ui.page]);
        if (PAGE_NROWS[ui.page] > 1u) {
            put_str(&p, " ");
            put_uint(&p, ui.row + 1u);
            put_str(&p, "/");
            put_uint(&p, PAGE_NROWS[ui.page]);
        }
        *p = 0;
        cv_text(4, 3, &FONT_XS, t, C_HI);
        p = t;
        if (set.show_fps || set.show_load) {
            if (set.show_fps) {
                if (plat_video_on()) {
                    put_str(&p, "USB ");
                    put_tenths(&p, scr.usb10);
                    put_str(&p, "  ");
                }
                put_str(&p, "LCD ");
                put_tenths(&p, scr.lcd10);
                put_str(&p, "  ");
            }
            if (set.show_load) {
                put_uint(&p, scr.c0);
                put_str(&p, "% ");
                put_uint(&p, scr.c1);
                put_str(&p, "%");
            }
            *p = 0;
            cv_text(236 - text_w(&FONT_XS, t), 3, &FONT_XS, t, C_AMB);
        } else {
            put_str(&p, SRC_NAME[cur_src]);
            *p = 0;
            cv_text(236 - text_w(&FONT_XS, t), 3, &FONT_XS, t, C_GRAY);
        }
        cv_blit(0, PIC_H);
    } else if (part == UI_STEPS) {           /* y 153..170: the sixteen steps (the sequencer: not yet) */
        uint32_t i;
        cv_begin(240, 18, C_BLACK);
        for (i = 0; i < 16u; i++)
            cv_rect((int32_t)i * 15 + 2, 5, 11, 8, C_LINE);
        cv_blit(0, PIC_H + 18u);
    } else {                                 /* y 171..239: the four knobs */
        uint32_t k;
        cv_begin(240, 69, C_BLACK);
        cv_rect(0, 0, 240, 1, C_LINE);
        for (k = 0; k < 4u; k++) {
            int32_t x = (int32_t)k * 60 + 4;
            uint32_t pp = PAGE_P[ui.page][ui.row][k];
            char lab[3] = {'K', (char)('1' + k), 0};
            cv_text(x, 6, &FONT_XS, lab, C_DIM);
            if (ui.page == PG_SET) {
                static const char *const SL[4] = {"FPS", "LOAD", "", ""};
                uint32_t v = k == 0u ? set.show_fps : k == 1u ? set.show_load : 2u;
                cv_text(x, 22, &FONT_XS, SL[k], C_GRAY);
                cv_text(x, 40, &FONT_S, v == 2u ? "-" : v ? "ON" : "OFF", v == 1u ? C_HI : v == 0u ? C_WHITE : C_DIM);
                continue;
            }
            if (pp == P_NONE) {
                cv_text(x, 40, &FONT_S, "-", C_DIM);
                continue;
            }
            cv_text(x, 22, &FONT_XS, pname(pp), C_GRAY);
            pvalue(t, pp);
            cv_text(x, 40, &FONT_S, t, C_WHITE);
            cv_rect(x, 62, 52, 2, C_LINE);
            cv_rect(x, 62, (int32_t)(pv[pp] * 52u / PDEF[pp].max), 2, C_HI);
        }
        cv_blit(0, PIC_H + 36u);
    }
}

/* -------------------------------------------------------------------- video --- */
/* While a computer takes the camera: the frame just made as a JPEG into a free buffer of two (the other may still be
 * going out), the rows split between the cores; a frame the platform cannot take yet is held and offered again,
 * without encoding another */
#define VQ 75u                               /* the JPEG's quality */
static uint8_t vbuf[2][PLAT_VIDEO_MAX] PLAT_POOL;
static uint8_t enc_tmp[8192] PLAT_POOL;      /* the second core's row */
static volatile int32_t enc_tmp_n;
static struct {
    int32_t held;
    uint32_t held_n;
    uint32_t encoded, over;
} vid;

static void job_enc(uint32_t row)
{
    uint32_t t0 = plat_ticks24();
    enc_tmp_n = rb_jpeg_row(1, row, enc_tmp, sizeof enc_tmp);
    c1_ticks += plat_ticks24() - t0;
}

static int32_t rst(uint8_t *out, int32_t pos, uint32_t row)   /* RSTn after each row but the last */
{
    if (row + 1u < RB_JPEG_ROWS) {
        out[pos++] = 0xFF;
        out[pos++] = (uint8_t)(0xD0u + (row & 7u));
    }
    return pos;
}

static int32_t encode(uint8_t *out, uint32_t cap)   /* frm[shown] -> bytes, -1 too big */
{
    int32_t pos = rb_jpeg_head(frm[shown], VQ, out, cap), n;
    uint32_t r, i;
    if (pos < 0)
        return -1;
    for (r = 0; r < RB_JPEG_ROWS; r += 2u) {  /* rows in pairs: r here, r + 1 on the second core */
        uint32_t pair = r + 1u < RB_JPEG_ROWS;
        int c1 = pair && plat_cpu2_on() && plat_cpu2_run(job_enc, r + 1u);
        n = cap - (uint32_t)pos > 4u ? rb_jpeg_row(0, r, out + pos, cap - (uint32_t)pos - 4u) : -1;
        if (n < 0) {
            if (c1)
                plat_cpu2_wait();
            return -1;
        }
        pos = rst(out, pos + n, r);
        scr_feed();
        if (!pair)
            break;
        n = -1;
        if (c1) {
            if (plat_cpu2_wait() == 0)
                n = enc_tmp_n;
            else
                cpu2_dropped++;
        }
        if (n >= 0 && (uint32_t)pos + (uint32_t)n + 4u <= cap) {
            for (i = 0; i < (uint32_t)n; i++)
                out[(uint32_t)pos + i] = enc_tmp[i];
        } else {                             /* (no second core, or its row would not fit: this core's) */
            n = cap - (uint32_t)pos > 4u ? rb_jpeg_row(0, r + 1u, out + pos, cap - (uint32_t)pos - 4u) : -1;
            if (n < 0)
                return -1;
        }
        pos = rst(out, pos + n, r + 1u);
        scr_feed();
    }
    out[pos++] = 0xFF;                       /* EOI */
    out[pos++] = 0xD9;
    return pos;
}

static void video_step(void)
{
    uint32_t i, t0;
    int32_t n;
    if (vid.held >= 0) {                     /* the last one first */
        if (!plat_video_send(vbuf[vid.held], vid.held_n))
            return;
        vid.held = -1;
    }
    for (i = 0; i < 2u && plat_video_busy(vbuf[i]); i++)
        ;
    if (i == 2u)
        return;                              /* both still going */
    t0 = plat_ticks24();
    n = encode(vbuf[i], PLAT_VIDEO_MAX);
    t0 = plat_ticks24() - t0;
    scr.c0_acc += t0;
    scr.enc += ((int32_t)(t0 / PLAT_TICKS_PER_US) - scr.enc) / 8;
    if (n <= 0) {
        vid.over++;
        return;
    }
    scr.bytes += (n - scr.bytes) / 8;
    vid.encoded++;
    if (!plat_video_send(vbuf[i], (uint32_t)n)) {
        vid.held = (int32_t)i;
        vid.held_n = (uint32_t)n;
    }
}

/* ------------------------------------------------------------------ second --- */
static void scr_second(void)                 /* once a second: the rates, the load, the header, the console */
{
    uint32_t now = plat_ticks24(), us, f, c1;
    if (now - scr.t_sec < 1000000u * PLAT_TICKS_PER_US)
        return;
    us = (now - scr.t_sec) / PLAT_TICKS_PER_US;
    f = plat_video_frames();
    c1 = c1_ticks;
    scr.usb10 = (f - scr.f_sec) * 100000u / (us / 100u);
    scr.lcd10 = (scr.bands - scr.b_sec) * 100000u / 3u / (us / 100u);   /* 3 bands a picture */
    scr.c0 = scr.c0_acc / PLAT_TICKS_PER_US / (us / 100u);
    scr.c1 = (c1 - scr.c1_sec) / PLAT_TICKS_PER_US / (us / 100u);
    if (scr.c0 > 100u)
        scr.c0 = 100u;
    if (scr.c1 > 100u)
        scr.c1 = 100u;
    scr.f_sec = f;
    scr.b_sec = scr.bands;
    scr.c1_sec = c1;
    scr.c0_acc = 0;
    scr.t_sec = now;
    if (set.show_fps || set.show_load)
        scr.ui_dirty |= UI_HEAD;
    {
        char t[160], *p = t;
        put_str(&p, "VIDEO ");
        put_str(&p, SRC_NAME[cur_src]);
        put_str(&p, "  usb ");
        put_tenths(&p, scr.usb10);
        put_str(&p, "  lcd ");
        put_tenths(&p, scr.lcd10);
        put_str(&p, "  render ");
        put_ms(&p, (uint32_t)scr.rnd);
        put_str(&p, " ms  encode ");
        put_ms(&p, (uint32_t)scr.enc);
        put_str(&p, " ms  ");
        put_uint(&p, (uint32_t)scr.bytes);
        put_str(&p, " B  cpu ");
        put_uint(&p, scr.c0);
        put_str(&p, "% ");
        put_uint(&p, scr.c1);
        put_str(&p, "%  over ");
        put_uint(&p, vid.over);
        put_str(&p, "  dropped ");
        put_uint(&p, cpu2_dropped);
        *p = 0;
        out_line(t);
    }
}

/* ------------------------------------------------------------- settings page --- */
static void draw_settings(void)              /* the whole screen: the knobs at the foot as on the other pages */
{
    uint32_t band;
    for (band = 0; band < 3u; band++) {      /* the top 171 rows */
        cv_begin(240, 57, C_BLACK);
        cv_oy = -(int32_t)(band * 57u);
        cv_text(8, 10, &FONT_M, "SETTINGS", C_WHITE);
        cv_text(8, 46, &FONT_XS, plat_video_on() ? "USB CAMERA: SENDING" : "USB CAMERA: NOT TAKEN", C_GRAY);
        cv_text(8, 64, &FONT_XS, "FPS AND LOAD: IN THE HEADER", C_DIM);
        cv_blit(0, band * 57u);
        cv_oy = 0;
    }
    ui_draw(UI_KNOBS);
}

/* ------------------------------------------------------------------- input --- */
static void page_go(uint32_t pg)
{
    if (ui.page == PG_SET && pg != PG_SET)
        settings_save();
    if (pg == ui.page && PAGE_NROWS[pg] > 1u)
        ui.row = (ui.row + 1u) % PAGE_NROWS[pg];   /* its button again: the next row */
    else
        ui.row = 0;
    ui.page = pg;
    scr.ui_dirty = UI_ALL;
    if (pg == PG_SET) {
        lcd_sync();
        draw_settings();
    }
}

static void knob_turn(uint32_t k, int32_t d)
{
    uint32_t p = PAGE_P[ui.page][ui.row][k];
    int32_t v, step;
    if (ui.page == PG_SET) {
        if (k == 0u)
            set.show_fps = d > 0;
        else if (k == 1u)
            set.show_load = d > 0;
        else
            return;
        set_dirty = 1;
        lcd_sync();
        ui_draw(UI_KNOBS);
        return;
    }
    if (p == P_NONE)
        return;
    step = PDEF[p].kind == PK_ENUM || PDEF[p].max < 32u ? 1 : (d > 2 || d < -2) ? 4 : (d > 1 || d < -1) ? 2 : 1;
    if (PDEF[p].kind == PK_ENUM || PDEF[p].max < 32u)
        d = d > 0 ? 1 : -1;
    v = (int32_t)pv[p] + d * step;
    pv[p] = (uint8_t)(v < 0 ? 0 : v > (int32_t)PDEF[p].max ? PDEF[p].max : v);
    scr.ui_dirty |= UI_KNOBS;
}

static void input(void)
{
    uint32_t btn = plat_buttons(), down = btn & ~ui.btn, k;
    int32_t e[NE];
    for (k = 0; k < NE; k++)
        e[k] = plat_enc((int)k);
    ui.btn = btn;
    for (k = 0; k < PG_N; k++)
        if (down >> PAGE_BTN[k] & 1u) {
            page_go(k == PG_SET && ui.page == PG_SET ? PG_HOME : k);
            break;
        }
    if (e[EN_SELECT] && PAGE_NROWS[ui.page] > 1u) {
        ui.row = (ui.row + (e[EN_SELECT] > 0 ? 1u : PAGE_NROWS[ui.page] - 1u)) % PAGE_NROWS[ui.page];
        scr.ui_dirty |= UI_HEAD | UI_KNOBS;
    }
    if (e[EN_ALGO]) {                        /* the source, from any page */
        src_set((cur_src + (e[EN_ALGO] > 0 ? 1u : SRC_N - 1u)) % SRC_N);
        scr.ui_dirty |= UI_HEAD | UI_KNOBS;
    }
    for (k = 0; k < 4u; k++)
        if (e[EN_K1 + k])
            knob_turn(k, e[EN_K1 + k]);
    plat_glow(1);
    plat_leds(1u << PAGE_BTN[ui.page], 0);
}

void app_input_only(void) { input(); }

/* ---------------------------------------------------------------- contract --- */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i;
    (void)master_q12;
    for (i = 0; i < 2u * n; i++)             /* silent, for now */
        lr[i] = 0;
}

void app_panic(void) {}

void app_init(void)
{
    plat_cpu2_set(1);                        /* the one time it may start (fallback: one core if it cannot) */
    vid.held = -1;
    settings_load();
    params_default();
    rb_init();
}

void app_say(const char *a, const char *b) { (void)a, (void)b; }

void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    scr.t_sec = plat_ticks24();
    frame_dt();
    scr.ui_dirty = UI_ALL;
    pal_key = 0xFFFFFFFFu;
}

void app_frame(void)
{
    uint32_t t0;
    input();
    scr.on = ui.page != PG_SET;
    t0 = plat_ticks24();
    make_frame();
    t0 = plat_ticks24() - t0;
    scr.c0_acc += t0;
    scr.rnd += ((int32_t)(t0 / PLAT_TICKS_PER_US) - scr.rnd) / 8;
    scr.left = 3u;                           /* the new picture: each band once */
    scr.band = 0;
    if (plat_video_on())
        video_step();
    else
        vid.held = -1;
    scr_feed();
    scr_second();
    out_flush();
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "page"))
        *got = (int)ui.page;
    else if (!strcmp(what, "src"))
        *got = (int)cur_src;
    else if (!strcmp(what, "row"))
        *got = (int)ui.row;
    else if (what[0] == 'p' && what[1] >= '0' && what[1] <= '9')
        *got = pv[(uint32_t)atoi(what + 1) % P_N];
    else if (!strcmp(what, "vframes"))
        *got = plat_video_frames() > 0u;
    else if (!strcmp(what, "showfps"))
        *got = set.show_fps;
    else if (!strcmp(what, "showload"))
        *got = set.show_load;
    else
        return 0;
    return 1;
}
#endif
