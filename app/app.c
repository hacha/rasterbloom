/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 hacha */
/* Rasterbloom, for now its bench: what the FM-1 can draw, and how fast, and the picture sent as a USB camera. At
 * power-on it is live: SELECT the kernel (bench/), K1 the resolution, K2 the cores. While a computer takes the USB
 * camera, each frame is also encoded as a JPEG and sent; the screen is fed a band at a time between the work (while
 * the JPEG is made), so both run at their own pace. GLO: the settings page (the frame rate and the load shown over
 * the picture, on the screen only). PLAY measures the arithmetic, then every kernel at 120 x 120 and 80 x 80, on
 * one core and on two, and shows the table; HOME shows the table again. The numbers also go out over the USB serial
 * console (and to stdout on the host).
 *
 * A frame: bench_prepare, the kernel's lines (the second core takes every other line, in rounds), timed as the
 * render; then the present: the indices through the palette, scaled up into bands of 48 rows, each band sent by DMA
 * while the next is built, timed as the scale-up and the wait for the screen. Part of the unity build (device/unity.c,
 * host/plat_host.c), after the platform: gfx.c and lcd.c's lcd_blit / lcd_sync are in scope. */
#include "bench.h"

/* ---------------------------------------------------------------- palette --- */
/* index = shade << 4 | hue: 16 hues, each in 16 shades from black; pre-swapped for the panel */
static uint16_t bpal[256];
static const uint32_t HUE_RGB[16] = {
    0xF2E8D8u, 0xFF5A36u, 0xFFB000u, 0xE8F03Cu, 0x8AF05Au, 0x28D8A0u, 0x20C8F0u, 0x3C78FFu,
    0x7A50FFu, 0x5AA8FFu, 0xD050F0u, 0xFF4C9Au, 0x40F0E0u, 0xA0FF80u, 0xFF8C5Au, 0xC8C8FFu,
};

static uint8_t bpal_rgb[256][3];             /* the same, 8-bit RGB: the JPEG's palette */

static void palette_init(void)
{
    uint32_t s, h;
    for (s = 0; s < 16u; s++)
        for (h = 0; h < 16u; h++) {
            uint32_t c = HUE_RGB[h], r = (c >> 16 & 255u) * s / 15u, g = (c >> 8 & 255u) * s / 15u, b = (c & 255u) * s / 15u;
            bpal[s << 4 | h] = swap16((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3));
            bpal_rgb[s << 4 | h][0] = (uint8_t)r;
            bpal_rgb[s << 4 | h][1] = (uint8_t)g;
            bpal_rgb[s << 4 | h][2] = (uint8_t)b;
        }
}

/* ---------------------------------------------------------------- present --- */
#define BAND 48u                             /* rows a band: 2 and 3 divide it, 5 bands a screen */
static uint16_t band_px[2][240u * BAND] PLAT_POOL;

/* the picture (w x w) to the screen, scaled by 240 / w; -> the microseconds spent scaling up (the rest of the
 * present is the wait for the screen) */
static uint32_t present(uint32_t w)
{
    uint32_t s = 240u / w, rows = BAND / s, b, up = 0;
    for (b = 0; b < 240u / BAND; b++) {
        uint16_t *o = band_px[b & 1u];
        uint32_t t0 = plat_ticks24(), r;
        for (r = 0; r < rows; r++) {
            const uint8_t *src = bench_idx + (b * rows + r) * w;
            uint16_t *row = o + r * s * 240u;
            uint32_t x, k;
            if (s == 2u)
                for (x = 0; x < w; x++) {
                    uint32_t c = bpal[src[x]];
                    ((uint32_t *)row)[x] = c | c << 16;
                }
            else
                for (x = 0; x < w; x++) {
                    uint16_t c = bpal[src[x]];
                    row[3 * x] = row[3 * x + 1] = row[3 * x + 2] = c;
                }
            for (k = 1; k < s; k++) {        /* the same row again (32-bit words: no memcpy on the device) */
                const uint32_t *a = (const uint32_t *)row;
                uint32_t *d = (uint32_t *)(row + k * 240u);
                for (x = 0; x < 120u; x++)
                    d[x] = a[x];
            }
        }
        up += plat_ticks24() - t0;
        lcd_blit(0, b * BAND, 240, BAND, o);  /* waits for the band before, then leaves this one going */
    }
    return up / PLAT_TICKS_PER_US;
}

/* the overlay over the picture's top rows (the frame rate, the load): one line of 15 rows each, built once a second */
#define OV_LINE 15u
static uint16_t ov_px[240u * 2u * OV_LINE] PLAT_POOL;
static uint32_t ov_rows;                     /* rows in use: 0, 15 or 30 */

static void present_band(uint32_t w, uint32_t b)   /* band b alone, the overlay over it: no wait after it */
{
    uint32_t s = 240u / w, rows = BAND / s, r, x, k;
    uint16_t *o = band_px[b & 1u];
    for (r = 0; r < rows; r++) {
        const uint8_t *src = bench_idx + (b * rows + r) * w;
        uint16_t *row = o + r * s * 240u;
        if (s == 2u)
            for (x = 0; x < w; x++) {
                uint32_t c = bpal[src[x]];
                ((uint32_t *)row)[x] = c | c << 16;
            }
        else
            for (x = 0; x < w; x++) {
                uint16_t c = bpal[src[x]];
                row[3 * x] = row[3 * x + 1] = row[3 * x + 2] = c;
            }
        for (k = 1; k < s; k++) {
            const uint32_t *a = (const uint32_t *)row;
            uint32_t *d = (uint32_t *)(row + k * 240u);
            for (x = 0; x < 120u; x++)
                d[x] = a[x];
        }
    }
    if (b == 0u && ov_rows) {                /* (32-bit words: no memcpy on the device) */
        const uint32_t *a = (const uint32_t *)ov_px;
        uint32_t *d = (uint32_t *)o;
        for (x = 0; x < 120u * ov_rows; x++)
            d[x] = a[x];
    }
    lcd_blit(0, b * BAND, 240, BAND, o);
}

/* ------------------------------------------------------------------ frame --- */
static uint32_t cur_k, cur_w = 120, cur_cores = 1;
static uint32_t job_a, job_b;
static uint32_t cpu2_dropped;                /* rounds the second core gave back (fallback: drawn by the first) */

static volatile uint32_t c1_ticks;           /* the second core's time in jobs (its own writes; the load shown) */

static void job(uint32_t arg)
{
    uint32_t t0 = plat_ticks24();
    (void)arg;
    bench_part(job_a, job_b, 1, 2);
    c1_ticks += plat_ticks24() - t0;
}

static void scr_feed(void);
static void scr_fresh(void);

static void draw_frame(uint32_t t)           /* in rounds of lines; the screen fed a band between them */
{
    uint32_t a, n;
    bench_prepare(t);
    n = bench_round();
    for (a = 0; a < cur_w; a += n) {
        if (cur_cores == 2u && plat_cpu2_on()) {
            job_a = a;
            job_b = a + n;
            if (plat_cpu2_run(job, 0)) {
                bench_part(a, a + n, 0, 2);
                if (plat_cpu2_wait() != 0) {
                    cpu2_dropped++;
                    bench_part(a, a + n, 1, 2);
                }
            } else {
                bench_part(a, a + n, 0, 1);
            }
        } else {
            bench_part(a, a + n, 0, 1);
        }
        scr_feed();
    }
    scr_fresh();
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
static void put_hex(char **p, uint32_t v)
{
    int i;
    for (i = 28; i >= 0; i -= 4)
        *(*p)++ = "0123456789abcdef"[v >> i & 15u];
}

/* the report: lines kept until the console takes them (the host prints them at once) */
static char out_buf[8192];
static uint32_t out_w, out_r;
static void out_line(const char *s)
{
#ifdef PLAT_HOST
    printf("%s\n", s);
    fflush(stdout);
#else
    while (*s && out_w < sizeof out_buf - 2u)
        out_buf[out_w++] = *s++;
    if (out_w < sizeof out_buf - 1u) {
        out_buf[out_w++] = '\r';
        out_buf[out_w++] = '\n';
    }
#endif
}
static void out_flush(void)
{
    if (out_r < out_w && plat_console_open()) {
        uint32_t n = plat_console_write(out_buf + out_r, out_w - out_r);
        out_r += n;
    }
}

/* ------------------------------------------------------------------ sweep --- */
#define WARM 4u                              /* frames before the measured ones (tables into the cache) */
#define MEAS 24u
#define NCONF (K_N * 2u * 2u)
typedef struct {
    uint32_t k, w, cores;
    uint32_t render_us, render_max, up_us, wait_us, sum;
    uint32_t jpeg_us, jpeg75, jpeg85, jsum;   /* one core's rows only: the last frame as a 320 x 240 JPEG, q75 and
                                               * q85 (bytes; 0: over the buffer), and a checksum of the q75 file */
} result_t;
static result_t res[NCONF];
static uint32_t micro_ns10[M_N];             /* tenths of a nanosecond an operation */
static struct {
    uint8_t on, live, table;
    uint32_t conf, frame;
    uint32_t r_sum, up_sum, wait_sum;      /* (32-bit: no 64-bit divide on the device) */
    uint32_t r_max;
    uint32_t live_t;
    int32_t live_r, live_up, live_wait;
    uint32_t btn;
} sw;

static void conf_of(uint32_t i, result_t *r)
{
    r->k = i / 4u;
    r->w = i & 2u ? 80u : 120u;
    r->cores = i & 1u ? 2u : 1u;
}

static void report_micro(void)
{
    char line[96], *p;
    uint32_t m;
    p = line;
    put_str(&p, "RASTERBLOOM BENCH  clock ");
    put_uint(&p, plat_cpu_khz() / 1000u);
    put_str(&p, " MHz  cpu2 ");
    put_str(&p, plat_cpu2_on() ? "on" : "off");
    put_str(&p, " (gave up ");
    put_uint(&p, (uint32_t)plat_cpu2_gave_up());
    put_str(&p, ")");
    *p = 0;
    out_line(line);
    for (m = 0; m < M_N; m++) {
        uint32_t t = bench_micro(m, plat_ticks24);   /* 65536 ops: ticks * 1e4 / 24 / 65536 = tenths of a ns, in
                                                     * 32 bits */
        micro_ns10[m] = (t >> 3) * 625u / 12288u;
        p = line;
        put_str(&p, "micro ");
        put_str(&p, MICRO_NAME[m]);
        put_str(&p, " ");
        put_uint(&p, micro_ns10[m] / 10u);
        *p++ = '.';
        put_uint(&p, micro_ns10[m] % 10u);
        put_str(&p, " ns/op");
        *p = 0;
        out_line(line);
    }
}

#define JPEG_CAP 32768u                      /* a frame at 30 a second over full-speed USB: at most ~33 KB */
static uint8_t jpeg_out[JPEG_CAP] PLAT_POOL;

static void measure_jpeg(result_t *r)       /* the picture in bench_idx: 4 encodes at q75 timed, one at q85 */
{
    uint32_t i, t0, h = 2166136261u;
    int32_t n = 0;
    t0 = plat_ticks24();
    for (i = 0; i < 4u; i++)
        n = bench_jpeg(r->w, 75, jpeg_out, JPEG_CAP, 0);
    r->jpeg_us = (plat_ticks24() - t0) / PLAT_TICKS_PER_US / 4u;
    r->jpeg75 = n > 0 ? (uint32_t)n : 0u;
    for (i = 0; i < r->jpeg75; i++)
        h = (h ^ jpeg_out[i]) * 16777619u;
    r->jsum = h;
#ifdef PLAT_HOST
    if (n > 0) {                             /* the file, to look at */
        char fn[96];
        FILE *f;
        snprintf(fn, sizeof fn, "app/build/host/jpeg-%s-%u.jpg", KERN_NAME[r->k], (unsigned)r->w);
        if ((f = fopen(fn, "wb")) != 0) {
            fwrite(jpeg_out, 1, (size_t)n, f);
            fclose(f);
        }
    }
#endif
    n = bench_jpeg(r->w, 85, jpeg_out, JPEG_CAP, 0);
    r->jpeg85 = n > 0 ? (uint32_t)n : 0u;
}

static void report_jpeg(const result_t *r)
{
    char line[120], *p = line;
    put_str(&p, "JPEG ");
    put_str(&p, KERN_NAME[r->k]);
    put_str(&p, " ");
    put_uint(&p, r->w);
    put_str(&p, "  encode ");
    put_ms(&p, r->jpeg_us);
    put_str(&p, " ms  q75 ");
    put_uint(&p, r->jpeg75);
    put_str(&p, " B  q85 ");
    put_uint(&p, r->jpeg85);
    put_str(&p, " B  sum ");
    put_hex(&p, r->jsum);
    *p = 0;
    out_line(line);
}

static void report_conf(const result_t *r)
{
    char line[160], *p = line;
    uint32_t px = r->w * r->w, cyc = plat_cpu_khz() ? r->render_us * (plat_cpu_khz() / 1000u) / px : 0;
    put_str(&p, KERN_NAME[r->k]);
    put_str(&p, " ");
    put_uint(&p, r->w);
    put_str(&p, r->cores == 2u ? " 2c" : " 1c");
    put_str(&p, "  render ");
    put_ms(&p, r->render_us);
    put_str(&p, " ms (max ");
    put_ms(&p, r->render_max);
    put_str(&p, ")  ");
    put_uint(&p, cyc);
    put_str(&p, " cyc/px  scale-up ");
    put_ms(&p, r->up_us);
    put_str(&p, " ms  screen-wait ");
    put_ms(&p, r->wait_us);
    put_str(&p, " ms  sum ");
    put_hex(&p, r->sum);
    *p = 0;
    out_line(line);
}

static void set_conf(uint32_t k, uint32_t w, uint32_t cores)
{
    cur_k = k;
    cur_w = w;
    cur_cores = cores;
    bench_setup(k, w);
}

static void sweep_start(void)
{
    sw.on = 1;
    sw.live = sw.table = 0;
    sw.conf = 0;
    sw.frame = 0;
    report_micro();
    conf_of(0, &res[0]);
    set_conf(res[0].k, res[0].w, res[0].cores);
}

static void sweep_frame(void)                /* one frame of the config being measured */
{
    result_t *r = &res[sw.conf];
    uint32_t t0, t1, t2, up;
    t0 = plat_ticks24();
    draw_frame(sw.frame);
    t1 = plat_ticks24();
    up = present(cur_w);
    lcd_sync();
    t2 = plat_ticks24();
    if (sw.frame == 0) {
        sw.r_sum = sw.up_sum = sw.wait_sum = 0;
        sw.r_max = 0;
    }
    if (sw.frame >= WARM) {
        uint32_t rus = (t1 - t0) / PLAT_TICKS_PER_US, pus = (t2 - t1) / PLAT_TICKS_PER_US;
        sw.r_sum += rus;
        sw.up_sum += up;
        sw.wait_sum += pus > up ? pus - up : 0u;
        if (rus > sw.r_max)
            sw.r_max = rus;
    }
    if (++sw.frame < WARM + MEAS)
        return;
    r->render_us = sw.r_sum / MEAS;
    r->render_max = sw.r_max;
    r->up_us = sw.up_sum / MEAS;
    r->wait_us = sw.wait_sum / MEAS;
    r->sum = bench_sum();
    report_conf(r);
    if (r->cores == 1u) {
        measure_jpeg(r);
        report_jpeg(r);
    }
    sw.frame = 0;
    if (++sw.conf >= NCONF) {
        char line[64], *p = line;
        sw.on = 0;
        sw.table = 1;
        set_conf(K_BASE, 120, 1);            /* live starts from the first */
        put_str(&p, "done  cpu2 dropped rounds ");
        put_uint(&p, cpu2_dropped);
        put_str(&p, "  cpu2 ");
        put_str(&p, plat_cpu2_on() ? "on" : "off");
        *p = 0;
        out_line(line);
        return;
    }
    conf_of(sw.conf, &res[sw.conf]);
    set_conf(res[sw.conf].k, res[sw.conf].w, res[sw.conf].cores);
}

/* ------------------------------------------------------------------ table --- */
static void draw_table(void)
{
    uint32_t i, band;
    static const char *const SHORT[K_N] = {"BASE", "TUNL", "VOXL", "POLY", "MRCF", "MRCQ"};
    for (band = 0; band < 4u; band++) {      /* 4 bands of 60 rows */
        cv_begin(240, 60, C_BLACK);          /* the canvas as screen rows band * 60 .. + 59 (NULL CHANNEL's) */
        cv_oy = -(int32_t)(band * 60u);
        cv_y0 = 0;
        cv_y1 = 60;
        if (band == 0) {
            char t[40], *p = t;
            cv_text(4, 2, &FONT_XS, "RENDER MS  (1C / 2C)", C_HI);
            put_str(&p, "CLOCK ");
            put_uint(&p, plat_cpu_khz() / 1000u);
            put_str(&p, plat_cpu2_on() ? "  CPU2 ON" : "  CPU2 OFF");
            *p = 0;
            cv_text(140, 2, &FONT_XS, t, C_GRAY);
            cv_text(60, 18, &FONT_XS, "120", C_GRAY);
            cv_text(160, 18, &FONT_XS, "80", C_GRAY);
        }
        for (i = 0; i < K_N; i++) {          /* a kernel a row: 120 1c / 2c, 80 1c / 2c */
            int32_t y = 34 + (int32_t)i * 16;
            uint32_t c;
            cv_text(4, y, &FONT_XS, SHORT[i], C_GRAY);
            for (c = 0; c < 4u; c++) {
                char t[16], *p = t;
                const result_t *r = &res[i * 4u + c];
                put_ms(&p, r->render_us);
                *p = 0;
                cv_text(50 + (int32_t)(c >> 1) * 100 + (int32_t)(c & 1u) * 46, y, &FONT_XS, t, c & 1u ? C_HI : C_WHITE);
            }
        }
        {
            int32_t y = 34 + K_N * 16 + 6;
            char t[48], *p = t;
            put_str(&p, "SCREEN WAIT 120: ");
            put_ms(&p, res[0].wait_us);
            put_str(&p, "  UP ");
            put_ms(&p, res[0].up_us);
            put_str(&p, "  80 UP ");
            put_ms(&p, res[2].up_us);
            *p = 0;
            cv_text(4, y, &FONT_XS, t, C_GRAY);
            for (i = 0; i < M_N; i++) {
                char u[24], *q = u;
                put_str(&q, MICRO_NAME[i]);
                *q++ = ' ';
                put_uint(&q, micro_ns10[i] / 10u);
                *q++ = '.';
                put_uint(&q, micro_ns10[i] % 10u);
                *q = 0;
                cv_text(4 + (int32_t)(i % 3u) * 78, y + 18 + (int32_t)(i / 3u) * 14, &FONT_XS, u, C_AMB);
            }
            cv_text(4, y + 54, &FONT_XS, "NS/OP.  SELECT/K1/K2: LIVE   PLAY: AGAIN", C_DIM);
        }
        cv_blit(0, band * 60u);
        cv_oy = 0;
    }
}

/* --------------------------------------------------------------- settings --- */
#define SET_MAGIC 0x52425331u                /* "RBS1": the settings record; another magic loads defaults */
typedef struct {
    uint32_t magic;
    uint8_t show_fps, show_load;             /* over the picture, on the screen only */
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

static void settings_save(void)              /* leaving the page: written if changed */
{
    if (set_dirty && plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0)
        set_dirty = 0;
}

/* ----------------------------------------------------------------- screen --- */
/* The picture on the screen, a band of 48 rows at a time, sent whenever the screen has taken the last one (between
 * the render's rounds, between the JPEG's rows): the screen runs at its own pace beside the USB camera, each band
 * the latest picture (no TE line: a band may show the next frame's). Without the camera, a whole picture a frame. */
static struct {
    uint8_t on;                              /* the picture is on the screen (live, not the settings page) */
    uint32_t band, bands;
    uint32_t left;                           /* bands still to send of the last picture made (no band sent twice) */
    uint32_t t_sec, b_sec, f_sec, c0_t, c1_sec;
    uint32_t c0_acc;                         /* this second's work on the first core (ticks) */
    uint32_t usb10, lcd10, c0, c1;           /* the last second: frame rates (tenths), the cores' load (%) */
    int32_t rnd, enc, bytes;                 /* smoothed: render and encode (us), the JPEG's size */
} scr;

static void scr_send(void)                   /* the next band, now */
{
    present_band(cur_w, scr.band);
    scr.band = scr.band + 1u < 240u / BAND ? scr.band + 1u : 0u;
    scr.bands++;
}

static void scr_feed(void)
{
    if (scr.on && scr.left && lcd_idle()) {
        scr.left--;
        scr_send();
    }
}

static void scr_fresh(void) { scr.left = 240u / BAND; }   /* a new picture: each band once */

static void enc_yield(void) { scr_feed(); }  /* the JPEG's, each row of 16 output rows */

static void ov_build(void)                   /* the overlay's lines, from the last second's numbers */
{
    char t[64], *p;
    uint32_t n = 0;
    ov_rows = (set.show_fps + set.show_load) * OV_LINE;
    if (!ov_rows)
        return;
    cv_begin(240, ov_rows, C_BLACK);
    if (set.show_fps) {
        p = t;
        if (plat_video_on()) {
            put_str(&p, "USB  ");
            put_uint(&p, scr.usb10 / 10u);
            *p++ = '.';
            put_uint(&p, scr.usb10 % 10u);
            put_str(&p, "  ");
        }
        put_str(&p, "LCD  ");
        put_uint(&p, scr.lcd10 / 10u);
        *p++ = '.';
        put_uint(&p, scr.lcd10 % 10u);
        put_str(&p, " FPS");
        *p = 0;
        cv_text(4, (int32_t)(n * OV_LINE), &FONT_XS, t, C_HI);
        n++;
    }
    if (set.show_load) {
        p = t;
        put_str(&p, "R ");
        put_ms(&p, (uint32_t)scr.rnd);
        if (plat_video_on()) {
            put_str(&p, "  E ");
            put_ms(&p, (uint32_t)scr.enc);
        }
        put_str(&p, " MS  CPU ");
        put_uint(&p, scr.c0);
        put_str(&p, "% ");
        put_uint(&p, scr.c1);
        put_str(&p, "%");
        *p = 0;
        cv_text(4, (int32_t)(n * OV_LINE), &FONT_XS, t, C_AMB);
    }
    {                                        /* the canvas into the overlay (both already in the panel's order) */
        const uint32_t *a = (const uint32_t *)cv_px;
        uint32_t *d = (uint32_t *)ov_px, i;
        for (i = 0; i < 120u * ov_rows; i++)
            d[i] = a[i];
    }
}

static void video_report(void);

static void scr_second(void)                 /* once a second: the rates, the load, the overlay, the console */
{
    uint32_t now = plat_ticks24(), us, f, c1;
    if (now - scr.t_sec < 1000000u * PLAT_TICKS_PER_US)
        return;
    us = (now - scr.t_sec) / PLAT_TICKS_PER_US;
    f = plat_video_frames();
    c1 = c1_ticks;
    scr.usb10 = (f - scr.f_sec) * 100000u / (us / 100u);   /* (32-bit) */
    scr.lcd10 = (scr.bands - scr.b_sec) * 20000u / (us / 100u);   /* 5 bands a picture */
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
    if (scr.on)
        ov_build();
    if (plat_video_on())
        video_report();
}

/* ------------------------------------------------------------------- live --- */
static void live_frame(void)                 /* no camera: render, then the whole picture */
{
    uint32_t t0 = plat_ticks24(), t1, b;
    draw_frame(sw.live_t++);
    t1 = plat_ticks24();
    scr.rnd += ((int32_t)((t1 - t0) / PLAT_TICKS_PER_US) - scr.rnd) / 8;
    for (b = 0; b < 240u / BAND; b++) {
        lcd_sync();                          /* (the band before may still read its buffer) */
        scr_send();
    }
    scr.c0_acc += plat_ticks24() - t0;
}

/* ------------------------------------------------------------------ video --- */
/* While a computer takes the picture: render, encode into a free buffer of two (the other may still be going out),
 * hand it over; the screen is fed between. A frame the platform cannot take yet (one already waits) is held and
 * offered again on the next pass, without encoding another. */
#define VQ 75u                               /* the JPEG's quality */
static uint8_t vbuf[2][PLAT_VIDEO_MAX] PLAT_POOL;
static struct {
    int32_t held;                            /* a buffer encoded and not yet taken (-1: none) */
    uint32_t held_n;
    uint32_t encoded, over;
} vid;

static void video_report(void)
{
    char t[112], *p = t;
    put_str(&p, "VIDEO ");
    put_str(&p, KERN_NAME[cur_k]);
    put_str(&p, " ");
    put_uint(&p, cur_w);
    put_str(&p, cur_cores == 2u ? " 2c" : " 1c");
    put_str(&p, "  fps ");
    put_uint(&p, scr.usb10 / 10u);
    *p++ = '.';
    put_uint(&p, scr.usb10 % 10u);
    put_str(&p, "  lcd ");
    put_uint(&p, scr.lcd10 / 10u);
    *p++ = '.';
    put_uint(&p, scr.lcd10 % 10u);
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
    *p = 0;
    out_line(t);
}

static void video_frame(void)
{
    uint32_t i, t0, t1, t2;
    int32_t n;
    scr_feed();
    if (vid.held >= 0) {                     /* the last one first */
        if (!plat_video_send(vbuf[vid.held], vid.held_n))
            return;
        vid.held = -1;
    }
    for (i = 0; i < 2u && plat_video_busy(vbuf[i]); i++)
        ;
    if (i == 2u)
        return;                              /* both still going: nothing to encode into */
    t0 = plat_ticks24();
    draw_frame(sw.live_t++);
    t1 = plat_ticks24();
    n = bench_jpeg(cur_w, VQ, vbuf[i], PLAT_VIDEO_MAX, enc_yield);
    t2 = plat_ticks24();
    scr.c0_acc += t2 - t0;
    scr.rnd += ((int32_t)((t1 - t0) / PLAT_TICKS_PER_US) - scr.rnd) / 8;
    scr.enc += ((int32_t)((t2 - t1) / PLAT_TICKS_PER_US) - scr.enc) / 8;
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

/* ---------------------------------------------------------- settings page --- */
/* GLO: the settings, K1..K4 in four columns at the foot (K3, K4: none yet). GLO or HOME again: back to the picture,
 * the settings written if changed. The camera goes on meanwhile. */
static uint8_t page_set;

static void draw_settings(void)
{
    static const char *const LABEL[4] = {"FPS", "LOAD", "", ""};
    uint32_t band, c;
    for (band = 0; band < 4u; band++) {      /* 4 bands of 60 rows */
        cv_begin(240, 60, C_BLACK);
        cv_oy = -(int32_t)(band * 60u);
        cv_y0 = 0;
        cv_y1 = 60;
        cv_text(8, 10, &FONT_M, "SETTINGS", C_WHITE);
        cv_text(8, 46, &FONT_XS, plat_video_on() ? "USB CAMERA: SENDING" : "USB CAMERA: NOT TAKEN", C_GRAY);
        cv_text(8, 64, &FONT_XS, "OVER THE PICTURE, ON THIS SCREEN ONLY", C_DIM);
        cv_rect(0, 176, 240, 1, C_DIM);
        for (c = 0; c < 4u; c++) {
            int32_t x = (int32_t)c * 60 + 6;
            uint32_t v = c == 0u ? set.show_fps : c == 1u ? set.show_load : 2u;
            char k[4] = {'K', (char)('1' + c), 0, 0};
            cv_text(x, 184, &FONT_XS, k, C_DIM);
            cv_text(x, 200, &FONT_XS, LABEL[c], C_GRAY);
            cv_text(x, 216, &FONT_S, v == 2u ? "-" : v ? "ON" : "OFF", v == 1u ? C_HI : v == 0u ? C_WHITE : C_DIM);
        }
        cv_blit(0, band * 60u);
        cv_oy = 0;
    }
}

static void page_leave(void)
{
    page_set = 0;
    settings_save();
    sw.live = 1;
    sw.table = 0;
    ov_build();
}

/* ------------------------------------------------------------------ input --- */
static void input(void)
{
    uint32_t btn = plat_buttons(), k, down;
    int32_t e[NE];
    for (k = 0; k < NE; k++)
        e[k] = plat_enc((int)k);
    down = btn & ~sw.btn;
    if (sw.on)                               /* the sweep runs undisturbed */
        goto done;
    if (page_set) {
        if (e[EN_K1] || e[EN_K2]) {
            if (e[EN_K1])
                set.show_fps = e[EN_K1] > 0;
            if (e[EN_K2])
                set.show_load = e[EN_K2] > 0;
            set_dirty = 1;
            draw_settings();
        }
        if ((down >> B_GLO & 1u) || (down >> B_HOME & 1u))
            page_leave();
        goto done;
    }
    if (down >> B_GLO & 1u) {
        page_set = 1;
        sw.live = 0;
        draw_settings();
        goto done;
    }
    if (e[EN_SELECT] || e[EN_K1] || e[EN_K2]) {
        uint32_t kk = cur_k, w = cur_w, c = cur_cores;
        if (e[EN_SELECT])
            kk = (uint32_t)((int32_t)kk + (e[EN_SELECT] > 0 ? 1 : K_N - 1)) % K_N;
        if (e[EN_K1])
            w = w == 120u ? 80u : 120u;
        if (e[EN_K2])
            c = c == 1u ? 2u : 1u;
        set_conf(kk, w, c);
        sw.live = 1;
        sw.table = 0;
    }
    if (down >> B_PLAY & 1u)
        sweep_start();
    else if ((down >> B_HOME & 1u) && !sw.table) {
        sw.live = 0;
        sw.table = 1;
        draw_table();
    }
done:
    sw.btn = btn;
    plat_glow(1);
    plat_leds(btn, 0);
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
    palette_init();
    bench_init();
    bench_jpeg_lut((const uint8_t (*)[3])bpal_rgb);
}

void app_say(const char *a, const char *b) { (void)a, (void)b; }

void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    set_conf(K_TUNNEL, 120, 1);
    sw.live = 1;
    scr.t_sec = plat_ticks24();
    ov_build();
}

void app_frame(void)
{
    uint8_t was = scr.on;
    input();
    scr.on = sw.live && !sw.on && !page_set;
    if (scr.on && !was)
        ov_build();
    if (sw.on) {
        sweep_frame();
        if (!sw.on)
            draw_table();
    } else if (plat_video_on()) {
        video_frame();                       /* (the camera goes on under the table and the settings) */
    } else {
        vid.held = -1;
        if (scr.on)
            live_frame();
    }
    scr_second();
    out_flush();
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "sweep"))
        *got = sw.on;
    else if (!strcmp(what, "done"))
        *got = (int)(sw.on ? sw.conf : NCONF);
    else if (!strncmp(what, "sum", 3))
        *got = (int)(res[(uint32_t)atoi(what + 3) % NCONF].sum & 0x7FFFFFFFu);
    else if (!strcmp(what, "kernel"))
        *got = (int)cur_k;
    else if (!strcmp(what, "res"))
        *got = (int)cur_w;
    else if (!strcmp(what, "cores"))
        *got = (int)cur_cores;
    else if (!strcmp(what, "vframes"))
        *got = plat_video_frames() > 0u;
    else if (!strcmp(what, "page"))
        *got = page_set;
    else if (!strcmp(what, "showfps"))
        *got = set.show_fps;
    else if (!strcmp(what, "showload"))
        *got = set.show_load;
    else if (!strcmp(what, "overlay"))
        *got = (int)ov_rows;
    else
        return 0;
    return 1;
}
#endif
