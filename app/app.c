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
 * Pages: HOME (what a performance rides: SPEED, HUE, FEEDBACK, MIX), SEL (SOURCE A, B: the layers' sources' knobs,
 * the row the layer grabbed; ALGO picks the grabbed one's source from any page; SEL held: the sources' list, each
 * a picture), REC (LAYER: how B lies on A, MIX and BLEND), FX (four rows, FX again: the effects;
 * KEY EFFECTS, how the black keys act), EDIT (colour; row 2 layer B's palette), ENV (what a step's hit does), SEQ
 * (tempo, length, swing, rate), LFO, ARP (what changes by itself), GLO (settings).
 * SELECT goes along every page and row in turn (WALK; the rule over the knobs shows where); the buttons are short
 * cuts. K1..K4 the page's knobs (a wide value further a detent as they are spun: knob_pace); MASTER the picture's
 * brightness (SETTINGS K4 OFF: none).
 *
 * The sequencer: 16 steps on the white keys. Tap a key: its step on or off (an on step hits: ENV). Hold keys and turn
 * knobs: those steps lock the knobs' parameters while they play, as offsets from the knobs (the knob turned later
 * takes them with it), a parameter with names to one of them (ALGO locks the source). Hold HOME and press keys:
 * their steps' locks cleared. It plays from the start's end on: PLAY takes it back to the first step, held it stops
 * it (at the hold), and stopped it plays it again from the first step;
 * OCT- taps the tempo (while a MIDI clock comes in, by USB or the TRS jack, the tempo and the steps are its own, and a
 * MIDI start takes them to the first step: ck); OCT+ grabs the other layer, A or B (ALGO changes its source; SOURCE
 * shows its row).
 * The black keys: effects while held (FX_NAME; KEY EFFECTS how). Scenes: PRESET picks one of eight, SAVE stores
 * it. ARP (GROWTH), what changes by itself: row 1, the pattern grows while it plays (EVOLVE),
 * steps happen by chance (CHANCE); row 2, AUTO through the stored scenes, and GROW (K4: right, grown now; left,
 * back). ARP again the other row, as the other pages' buttons; a long ARP takes growth back to where it grew from.
 *
 * Part of the unity build (device/unity.c, host/plat_host.c), after the platform: gfx.c and lcd.c are in scope. */
#include "rb.h"
#include "fastmath.h"

/* -------------------------------------------------------------- parameters --- */
/* one table: every knob's parameter, its range and default; the pages list them. Values 0..max */
enum {
    P_SPEED, P_PALETTE, P_HUE, P_CYCLE, P_LIGHT,
    P_S1, P_S2, P_S3, P_S4,                  /* the source's own four (kept per source) */
    P_ZOOM, P_ROT, P_FB, P_TRAIL,
    P_RIPPLE, P_TILE, P_EDGE,                /* EFFECTS' second row (with POLAR: none of the black keys') */
    P_SRC, P_PUNCH, P_FLASH, P_SHIFT, P_DECAY,   /* (PUNCH, FLASH: no knob, HIT's TARGETs, 0 at rest; SHIFT, DECAY:
                                              * retired, HIT 1 and 2 now) */
    P_TEMPO, P_LENGTH, P_SWING,
    P_L1DEST, P_L1RATE, P_L1SHAPE, P_L1DEPTH, P_L2DEST, P_L2RATE, P_L2SHAPE, P_L2DEPTH,
    P_CHANCE, P_EVOLVE, P_EVERY, P_ELASTIC,
    P_AUTO, P_ORDER,
    P_BSRC, P_B1, P_B2, P_B3, P_B4,          /* layer B: its source (MIX 0: none drawn), its four (kept per source,
                                              * as A's) */
    P_BLEND, P_MIX, P_BHUE,                  /* how it acts on A (BL_*), how much (0: not drawn), its hues turned */
    P_RATE,                                  /* the steps' length (SRATE_NAME), the whole pattern's */
    P_H1DEST, P_H1DECAY, P_H1SHAPE, P_H1DEPTH, P_H2DEST, P_H2DECAY, P_H2SHAPE, P_H2DEPTH,   /* HIT 1, 2 (as the LFOs) */
    P_FLOOR,                                 /* the blend's shades taken as black (LAYER K3; 0 in the scenes from
                                              * before it: as they were) */
    P_BPAL,                                  /* layer B's palette: 0 SAME (A's), else its own (each layer 8 colours) */
    P_L3DEST, P_L3RATE, P_L3SHAPE, P_L3DEPTH,   /* LFO 3 (as 1 and 2; RATE then 1 BAR a step to 32) */
    P_H3DEST, P_H3DECAY, P_H3SHAPE, P_H3DEPTH,   /* HIT 3 (as 1 and 2; and from here a DEPTH on a few values counts
                                              * them) */
    P_POLAR,                                 /* EFFECTS' fourth on its third row (64 off) */
    P_ANGLE, P_SPREAD,                       /* LAYER K4 for WARP (its push turned), for TINT (how far the hues) */
    P_BAND,                                  /* LAYER K4 for KEY and OVER (how many shades from FLOOR B shows in) */
    P_N,                                     /* (new ones at the end only: the scenes keep them by number) */
    P_KSTROBE = P_N, P_KROLL, P_KRUSH, P_KSMEAR, P_KSHAKE, P_KMIRROR, P_KMOSAIC, P_KGLITCH,   /* KEY EFFECTS: how the
                                              * black keys act; not a scene's, the settings' (one for all) */
    P_NALL, P_NONE = 255
};
#define NKEYP (P_NALL - P_N)
enum { PK_NUM, PK_CENTER, PK_ENUM, PK_TEMPO, PK_DEST };   /* shown as 0..max (+ show), as -64..63, as a name, as
                                                          * BPM, as a parameter's name (0: OFF) */
typedef struct {
    const char *name;
    uint8_t max, def, kind;
    const char *const *names;                /* PK_ENUM */
    int8_t show;                             /* PK_NUM: shown as the value + this */
    uint8_t lock;                            /* a step can lock it (and an LFO move it) */
} pdef_t;

#define NPAL 10u
static const char *const PAL_NAME[NPAL] = {"SPECTRUM", "EMBER", "ICE", "ACID", "NEON", "DUSK", "MOSS", "SIGNAL", "DUO",
                                           "MONO"};
static const char *const BPAL_NAME[NPAL + 1u] = {"SAME", "SPECTRUM", "EMBER", "ICE", "ACID", "NEON", "DUSK", "MOSS",
                                                 "SIGNAL", "DUO", "MONO"};
static const char *const MIRROR_NAME[4] = {"OFF", "SIDE", "FLIP", "QUAD"};
static const char *const TILE_NAME[4] = {"OFF", "2x2", "3x3", "4x4"};
static const char *const KSTROBE_NAME[3] = {"1/4", "1/8", "1/16"};
static const char *const KROLL_NAME[3] = {"1/8", "1/16", "1/32"};
static const char *const KRUSH_NAME[3] = {"x2", "x4", "x8"};
#define NRATE 17u                            /* an LFO's cycle: the dotted ones too under a bar, the even ones over */
static const char *const RATE_NAME[NRATE] = {"1/16",   "1/8",    "3/16",   "1/4",     "3/8",     "1/2",
                                             "3/4",    "1 BAR",  "2 BARS", "3 BARS",  "4 BARS",  "6 BARS",
                                             "8 BARS", "12 BARS", "16 BARS", "24 BARS", "32 BARS"};
static const uint16_t RATE_16[NRATE] = {1, 2, 3, 4, 6, 8, 12, 16, 32, 48, 64, 96, 128, 192, 256, 384, 512};   /* in
                                              * 1/16s */
#define NLFO 3u
static const uint8_t LFO_P[NLFO] = {P_L1DEST, P_L2DEST, P_L3DEST};   /* each LFO's first (TARGET, RATE, SHAPE, DEPTH) */
#define NHIT 3u
static const uint8_t HIT_P[NHIT] = {P_H1DEST, P_H2DEST, P_H3DEST};   /* each HIT's first (TARGET, DECAY, SHAPE, DEPTH) */
static uint32_t hit_of(uint32_t p)           /* p one of a HIT's: which (1..), else 0 */
{
    uint32_t h;
    for (h = 0; h < NHIT; h++)
        if (p >= HIT_P[h] && p < HIT_P[h] + 4u)
            return h + 1u;
    return 0;
}
static const char *const SHAPE_NAME[6] = {"SINE", "TRIANGLE", "RAMP", "SQUARE", "RANDOM", "DRIFT"};
static const char *const HSHAPE_NAME[3] = {"DROP", "SWELL", "GATE"};   /* a hit: falling; rising, then gone; held */
static const char *const EVERY_NAME[5] = {"1 LOOP", "2 LOOPS", "4 LOOPS", "8 LOOPS", "16 LOOPS"};
static const char *const AUTO_NAME[6] = {"OFF", "1 LOOP", "2 LOOPS", "4 LOOPS", "8 LOOPS", "16 LOOPS"};
static const char *const ORDER_NAME[2] = {"IN TURN", "SHUFFLE"};
#define NSRATE 6u
static const char *const SRATE_NAME[NSRATE] = {"1/32", "1/16", "1/8", "1/4", "1/2", "1/1"};
static const uint8_t SRATE_L32[NSRATE] = {1, 2, 4, 8, 16, 32};   /* (a step, in 1/32s) */
static const char *const BLEND_NAME[BL_N] = {"LIGHTEN", "ADD", "DIFF", "KEY", "OVER", "MASK", "WARP", "TINT"};

#define LAYER_B "\001"                       /* (a name's start: layer B's, its B boxed, lb_text) */
#define LAYER_A "\002"                       /* (and A's: its source's knobs) */
static const pdef_t PDEF[P_NALL] = {
    [P_SPEED] = {"SPEED", 127, 64, PK_NUM, 0, 0, 1},
    [P_PALETTE] = {"PALETTE", NPAL - 1u, 0, PK_ENUM, PAL_NAME, 0, 1},
    [P_HUE] = {"HUE", 15, 0, PK_NUM, 0, 0, 1},
    [P_CYCLE] = {"CYCLE", 127, 64, PK_CENTER, 0, 0, 1},
    [P_LIGHT] = {"LIGHT", 127, 38, PK_NUM, 0, 0, 1},
    [P_S1] = {"S1", 127, 64, PK_NUM, 0, 0, 1},
    [P_S2] = {"S2", 127, 64, PK_NUM, 0, 0, 1},
    [P_S3] = {"S3", 127, 64, PK_NUM, 0, 0, 1},
    [P_S4] = {"S4", 127, 32, PK_NUM, 0, 0, 1},
    [P_ZOOM] = {"ZOOM", 127, 72, PK_CENTER, 0, 0, 1},
    [P_ROT] = {"ROTATE", 127, 64, PK_CENTER, 0, 0, 1},
    [P_FB] = {"FEEDBACK", 127, 0, PK_NUM, 0, 0, 1},
    [P_TRAIL] = {"TRAIL HUE", 127, 64, PK_CENTER, 0, 0, 1},
    [P_RIPPLE] = {"RIPPLE", 127, 0, PK_NUM, 0, 0, 1},
    [P_TILE] = {"TILE", 3, 0, PK_ENUM, TILE_NAME, 0, 1},
    [P_EDGE] = {"EDGE", 127, 0, PK_NUM, 0, 0, 1},
    [P_SRC] = {"SOURCE", SRC_N - 1u, SRC_TUNNEL, PK_ENUM, SRC_NAME, 0, 1},
    [P_PUNCH] = {"PUNCH", 127, 0, PK_NUM, 0, 0, 1},
    [P_FLASH] = {"FLASH", 127, 0, PK_NUM, 0, 0, 1},
    [P_SHIFT] = {"SHIFT", 127, 64, PK_CENTER, 0, 0, 0},
    [P_DECAY] = {"DECAY", 127, 50, PK_NUM, 0, 0, 0},
    [P_TEMPO] = {"TEMPO", 0, 0, PK_TEMPO, 0, 0, 0},
    [P_LENGTH] = {"LENGTH", 15, 15, PK_NUM, 0, 1, 0},
    [P_SWING] = {"SWING", 25, 0, PK_NUM, 0, 50, 0},
    [P_L1DEST] = {"TARGET", P_N, 0, PK_DEST, 0, 0, 0},
    [P_L1RATE] = {"RATE", NRATE - 1u, 7, PK_ENUM, RATE_NAME, 0, 0},
    [P_L1SHAPE] = {"SHAPE", 5, 0, PK_ENUM, SHAPE_NAME, 0, 0},
    [P_L1DEPTH] = {"DEPTH", 127, 88, PK_CENTER, 0, 0, 0},
    [P_L2DEST] = {"TARGET", P_N, 0, PK_DEST, 0, 0, 0},
    [P_L2RATE] = {"RATE", NRATE - 1u, 10, PK_ENUM, RATE_NAME, 0, 0},
    [P_L2SHAPE] = {"SHAPE", 5, 5, PK_ENUM, SHAPE_NAME, 0, 0},
    [P_L2DEPTH] = {"DEPTH", 127, 88, PK_CENTER, 0, 0, 0},
    [P_CHANCE] = {"CHANCE", 127, 127, PK_NUM, 0, 0, 1},
    [P_EVOLVE] = {"EVOLVE", 127, 0, PK_NUM, 0, 0, 0},
    [P_EVERY] = {"EVERY", 4, 1, PK_ENUM, EVERY_NAME, 0, 0},
    [P_ELASTIC] = {"RETURN", 127, 40, PK_NUM, 0, 0, 0},
    [P_AUTO] = {"AUTO", 5, 0, PK_ENUM, AUTO_NAME, 0, 0},
    [P_ORDER] = {"ORDER", 1, 0, PK_ENUM, ORDER_NAME, 0, 0},
    [P_BSRC] = {LAYER_B "SOURCE", SRC_N - 1u, SRC_WAVES, PK_ENUM, SRC_NAME, 0, 1},   /* (MIX 0: not drawn till MIX) */
    [P_B1] = {"B1", 127, 40, PK_NUM, 0, 0, 1},   /* (WAVES's own, SRC_DEF) */
    [P_B2] = {"B2", 127, 30, PK_NUM, 0, 0, 1},
    [P_B3] = {"B3", 127, 20, PK_NUM, 0, 0, 1},
    [P_B4] = {"B4", 127, 40, PK_NUM, 0, 0, 1},
    [P_BLEND] = {"BLEND", BL_N - 1u, BL_LIGHTEN, PK_ENUM, BLEND_NAME, 0, 1},
    [P_MIX] = {"MIX", 127, 0, PK_NUM, 0, 0, 1},
    [P_BHUE] = {LAYER_B "HUE", 15, 8, PK_NUM, 0, 0, 1},
    [P_RATE] = {"RATE", NSRATE - 1u, 1, PK_ENUM, SRATE_NAME, 0, 0},
    [P_H1DEST] = {"TARGET", P_N, P_PUNCH + 1u, PK_DEST, 0, 0, 1},   /* (as PUNCH 40 and FLASH 24 were) */
    [P_H1DECAY] = {"DECAY", 127, 50, PK_NUM, 0, 0, 1},
    [P_H1SHAPE] = {"SHAPE", 2, 0, PK_ENUM, HSHAPE_NAME, 0, 1},
    [P_H1DEPTH] = {"DEPTH", 127, 84, PK_CENTER, 0, 0, 1},
    [P_H2DEST] = {"TARGET", P_N, P_FLASH + 1u, PK_DEST, 0, 0, 1},
    [P_H2DECAY] = {"DECAY", 127, 50, PK_NUM, 0, 0, 1},
    [P_H2SHAPE] = {"SHAPE", 2, 0, PK_ENUM, HSHAPE_NAME, 0, 1},
    [P_H2DEPTH] = {"DEPTH", 127, 76, PK_CENTER, 0, 0, 1},   /* (1/16: as before it was there) */
    [P_FLOOR] = {"FLOOR", 15, 0, PK_NUM, 0, 0, 1},
    [P_ANGLE] = {"ANGLE", 127, 0, PK_NUM, 0, 0, 1},
    [P_SPREAD] = {"SPREAD", 127, 63, PK_NUM, 0, 0, 1},
    [P_BAND] = {"BAND", 15, 0, PK_NUM, 0, 0, 1},
    [P_POLAR] = {"POLAR", 127, 64, PK_CENTER, 0, 0, 1},   /* (under 0: inside out) */
    [P_BPAL] = {LAYER_B "PALETTE", NPAL, 0, PK_ENUM, BPAL_NAME, 0, 1},
    [P_L3DEST] = {"TARGET", P_N, 0, PK_DEST, 0, 0, 0},
    [P_L3RATE] = {"RATE", NRATE - 1u, 12, PK_ENUM, RATE_NAME, 0, 0},
    [P_L3SHAPE] = {"SHAPE", 5, 1, PK_ENUM, SHAPE_NAME, 0, 0},
    [P_L3DEPTH] = {"DEPTH", 127, 88, PK_CENTER, 0, 0, 0},
    [P_H3DEST] = {"TARGET", P_N, 0, PK_DEST, 0, 0, 1},
    [P_H3DECAY] = {"DECAY", 127, 50, PK_NUM, 0, 0, 1},
    [P_H3SHAPE] = {"SHAPE", 2, 0, PK_ENUM, HSHAPE_NAME, 0, 1},
    [P_H3DEPTH] = {"DEPTH", 127, 84, PK_CENTER, 0, 0, 1},
    [P_KSTROBE] = {"STROBE", 2, 2, PK_ENUM, KSTROBE_NAME, 0, 0},   /* (the first ones as they were before them) */
    [P_KROLL] = {"ROLL", 2, 2, PK_ENUM, KROLL_NAME, 0, 0},
    [P_KRUSH] = {"RUSH", 2, 1, PK_ENUM, KRUSH_NAME, 0, 0},
    [P_KSMEAR] = {"SMEAR", 127, 64, PK_NUM, 0, 0, 0},
    [P_KSHAKE] = {"SHAKE", 127, 64, PK_NUM, 0, 0, 0},
    [P_KMIRROR] = {"MIRROR", 2, 2, PK_ENUM, MIRROR_NAME + 1, 0, 0},
    [P_KMOSAIC] = {"MOSAIC", 127, 64, PK_NUM, 0, 0, 0},
    [P_KGLITCH] = {"GLITCH", 127, 110, PK_NUM, 0, 0, 0},
};

static uint8_t pv[P_NALL];                    /* the values (P_S1..P_S4: the current source's, from sv) */
static uint8_t ev[P_N];                      /* this frame's: pv, the playing (or held) step's locks over it */
static uint8_t sv[SRC_N][4];                 /* each source's own four */
static uint8_t svb[SRC_N][4];                /* and on layer B (P_B1..P_B4: its current source's, from svb) */
#define cur_src pv[P_SRC]

static const uint8_t SRC_DEF[SRC_N][4] = {
    {48, 72, 40, 0}, {40, 50, 30, 32}, {50, 64, 70, 40}, {50, 64, 30, 70}, {60, 64, 40, 50}, {40, 30, 20, 40},
    {40, 50, 64, 64}, {50, 64, 40, 40}, {40, 64, 90, 100}, {50, 70, 64, 90}, {60, 64, 100, 40}, {40, 50, 64, 30},
    {40, 67, 35, 90}, {50, 75, 60, 110}, {40, 70, 60, 40},
    {50, 60, 50, 64}, {40, 50, 60, 50}, {40, 50, 76, 40}, {50, 50, 90, 70}, {40, 60, 90, 0}, {40, 64, 50, 0},
    {40, 60, 70, 50}, {40, 64, 50, 70}, {40, 64, 50, 40}, {50, 40, 60, 0}, {40, 40, 30, 0}, {50, 40, 50, 0},
    {50, 60, 50, 0}, {40, 40, 64, 60}, {40, 64, 64, 50}, {50, 50, 50, 0}, {50, 50, 60, 100},
    {50, 90, 75, 120}, {50, 90, 50, 70}, {45, 80, 70, 50},   /* DEBRIS, RIBBON, SLABS */
    {40, 50, 50, 30},                        /* RASTER */
};
static uint8_t SRC_RANK[SRC_N];              /* a source's place in SRC_ORDER (app_init) */

/* SOURCE's and B SOURCE's values as their places in the order the knobs go through them (SRC_ORDER: by kind), and
 * back: ALGORITHM, a step's lock, an LFO and a hit move them along that order */
static uint32_t named_pos(uint32_t p, uint32_t v)
{
    return p == P_SRC || p == P_BSRC ? SRC_RANK[v % SRC_N] : v;
}

static uint32_t named_at(uint32_t p, uint32_t i)
{
    return p == P_SRC || p == P_BSRC ? SRC_ORDER[i % SRC_N] : i;
}

static void src_set(uint32_t s)              /* the source, its four knobs with it */
{
    uint32_t k;
    for (k = 0; k < 4u; k++)
        sv[cur_src][k] = pv[P_S1 + k];
    cur_src = (uint8_t)(s % SRC_N);
    for (k = 0; k < 4u; k++)
        pv[P_S1 + k] = sv[cur_src][k];
}

static void bsrc_set(uint32_t s)             /* layer B's source, its four knobs with it */
{
    uint32_t k;
    for (k = 0; k < 4u; k++)
        svb[pv[P_BSRC]][k] = pv[P_B1 + k];
    pv[P_BSRC] = (uint8_t)(s % SRC_N);
    for (k = 0; k < 4u; k++)
        pv[P_B1 + k] = svb[pv[P_BSRC]][k];
}

static void params_default(void)
{
    uint32_t i, k;
    for (i = 0; i < P_N; i++)
        pv[i] = PDEF[i].def;
    for (i = 0; i < SRC_N; i++)
        for (k = 0; k < 4u; k++)
            sv[i][k] = svb[i][k] = SRC_DEF[i][k];
    for (k = 0; k < 4u; k++) {
        pv[P_S1 + k] = sv[cur_src][k];
        pv[P_B1 + k] = svb[pv[P_BSRC]][k];
    }
}

/* ------------------------------------------------------------------- pages --- */
enum { PG_HOME, PG_SRC, PG_FX, PG_COLOR, PG_ENV, PG_SEQ, PG_SET, PG_LFO, PG_GROW, PG_LAYER, PG_N };
static const char *const PAGE_NAME[PG_N] = {"HOME", "SOURCE", "EFFECTS", "COLOUR", "HIT", "SEQUENCE", "SETTINGS",
                                            "LFO", "GROWTH", "LAYER"};
#define PG_ROWS 3u
static const uint8_t PAGE_P[PG_N][PG_ROWS][4] = {
    [PG_HOME] = {{P_SPEED, P_ZOOM, P_FB, P_MIX}, {P_NONE, P_NONE, P_NONE, P_NONE}},
    [PG_SRC] = {{P_S1, P_S2, P_S3, P_S4}, {P_B1, P_B2, P_B3, P_B4}},   /* (A's, B's: the row is the layer grabbed) */
    [PG_FX] = {{P_NONE, P_NONE, P_NONE, P_NONE}, {P_FB, P_ZOOM, P_ROT, P_TRAIL},
               {P_RIPPLE, P_TILE, P_EDGE, P_POLAR}},   /* (row 1: KEY EFFECTS, page_p) */
    [PG_COLOR] = {{P_PALETTE, P_HUE, P_CYCLE, P_LIGHT}, {P_BPAL, P_BHUE, P_NONE, P_NONE}},   /* (row 2: layer B's;
                                              * B HUE where LAYER has it too) */
    [PG_ENV] = {{P_H1DEST, P_H1DECAY, P_H1SHAPE, P_H1DEPTH}, {P_H2DEST, P_H2DECAY, P_H2SHAPE, P_H2DEPTH},
                {P_H3DEST, P_H3DECAY, P_H3SHAPE, P_H3DEPTH}},
    [PG_SEQ] = {{P_TEMPO, P_LENGTH, P_SWING, P_RATE}, {P_NONE, P_NONE, P_NONE, P_NONE}},
    [PG_SET] = {{P_NONE, P_NONE, P_NONE, P_NONE}, {P_NONE, P_NONE, P_NONE, P_NONE}},
    [PG_LFO] = {{P_L1DEST, P_L1RATE, P_L1SHAPE, P_L1DEPTH}, {P_L2DEST, P_L2RATE, P_L2SHAPE, P_L2DEPTH},
                {P_L3DEST, P_L3RATE, P_L3SHAPE, P_L3DEPTH}},
    [PG_GROW] = {{P_CHANCE, P_EVOLVE, P_EVERY, P_ELASTIC}, {P_AUTO, P_ORDER, P_NONE, P_NONE}},   /* (row 2 K4: GROW,
                                                                                                  * knob_turn) */
    [PG_LAYER] = {{P_MIX, P_BLEND, P_FLOOR, P_NONE}, {P_NONE, P_NONE, P_NONE, P_NONE}},   /* (how B lies on A, K4
                                              * the blend's own: blend_p; B's
                                              * source and knobs: ALGORITHM and SOURCE, B grabbed; its colours:
                                              * COLOUR's second row) */
};
static const uint8_t PAGE_NROWS[PG_N] = {1, 2, 3, 2, 3, 1, 1, 3, 2, 1};
static const uint8_t PAGE_BTN[PG_N] = {B_HOME, B_SEL, B_FX, B_EDIT, B_ENV, B_SEQ, B_GLO, B_LFO, B_ARP, B_REC};
/* SELECT's one road through every page and row, in the manual's order (the buttons: short cuts to it) */
static const uint8_t WALK[][2] = {{PG_HOME, 0}, {PG_SRC, 0}, {PG_SRC, 1}, {PG_LAYER, 0}, {PG_FX, 0}, {PG_FX, 1},
                                  {PG_FX, 2}, {PG_COLOR, 0}, {PG_COLOR, 1}, {PG_ENV, 0}, {PG_ENV, 1}, {PG_ENV, 2},
                                  {PG_SEQ, 0}, {PG_LFO, 0}, {PG_LFO, 1}, {PG_LFO, 2}, {PG_GROW, 0}, {PG_GROW, 1},
                                  {PG_SET, 0}};
#define NWALK (sizeof WALK / sizeof WALK[0])

static struct {
    uint32_t page, row;
    uint32_t btn;
    uint32_t arp_wait, arp_t;                /* ARP pressed on its page, at */
    uint32_t reset;                          /* SETTINGS K3: 1 SCENE (a long SAVE resets it), 2 just reset, 3 stored
                                              * (SETTINGS has no header: the word on its page) */
    uint32_t lane, lane_ms;                  /* a lockable knob just turned (not a step's): its parameter + 1, when */
    uint32_t touch, touch_ms;
    const char *chg_word;                    /* GROW turned: GREW or BACK in its place, a moment (CHG_MS) */
    uint32_t grab;                           /* the layer grabbed (OCT+): 0 A, 1 B; ALGORITHM changes its source,
                                              * SOURCE's row is its (kept across the pages and the scenes) */
    uint32_t list;                           /* the sources' list over the picture (SEL held; SOURCE only) */
    uint32_t sel_wait, sel_t, sel_came;      /* SEL down at, not yet let go nor held long; it came to SOURCE (no row
                                              * then when let go) */
    uint32_t chg_ms;                /* any knob just turned (a step's too, ALGO): its parameter + 1, when */
    uint32_t plays, play_wait, play_t;       /* PLAY presses seen (the tick's); one that came while playing, held
                                              * since (at SAVE_HOLD_MS it stops it) */
} ui;

#define LANE_MS 1000u                        /* that long the step keys light only the steps that lock it */
static int lane_p(void)                      /* the parameter whose locks the keys show, or -1: every lock */
{
    return ui.lane && plat_ms() - ui.lane_ms < LANE_MS ? (int)ui.lane - 1 : -1;
}

static void lane_set(uint32_t p)
{
    ui.lane = p + 1u;
    ui.lane_ms = plat_ms();
}

static uint32_t walk_at(void)                /* where SELECT's road is */
{
    uint32_t i;
    for (i = 0; i < NWALK; i++)
        if (WALK[i][0] == ui.page && WALK[i][1] == ui.row)
            return i;
    return 0;
}

/* --------------------------------------------------------------- sequencer --- */
/* 16 steps, a 1/16 each (RATE: 1/32 to 1/4, the whole pattern's). A step's trig hits (the envelope: ENV); its locks
 * hold parameters at their own values for the step's length. The clock runs in the 1 kHz tick (app_tick): the frames
 * read the step it is on and a count of the steps it has started; it also keeps the times of OCT- presses (tap
 * tempo), and follows a MIDI clock (ck) */
#define NSTEP 16u
#define NO_LOCK 255u
#define STEP_Q (1u << 24)                    /* a step in the tick's phase */
static const uint8_t WK[NSTEP] = PLAT_WHITE_KEYS;
static struct {
    uint16_t trig;                           /* the steps that hit */
    uint16_t bpm10;                          /* 40.0 .. 240.0 BPM, in tenths */
    uint8_t lk[NSTEP][P_N];                  /* each step's locks (NO_LOCK: none; only PDEF .lock ones) */
} pat;
static struct {                              /* the tick's; the main loop sets playing, start, inc, len, swing */
    volatile uint32_t playing, start, restarts;
    volatile uint32_t stopped, plays, holds; /* stopped by PLAY held (PLAY plays it again); PLAY presses, the last one
                                              * that came while playing (held, that one stops it) */
    volatile uint32_t step, count, t_ms;     /* the step it is on, the steps started, when the last one started */
    volatile uint32_t inc, len, swing;       /* the phase a ms (STEP_Q a 1/16), the length, the swing (0..25 %) */
    volatile uint32_t l32, l32_want, l32_now;   /* a step in 1/32s (RATE), asked for (from the next beat; l32_now: at
                                                 * once, a scene come in) */
    volatile uint32_t pos, firsts;           /* the next step's place (1/32s since a beat it took over on), first
                                              * steps begun */
    volatile uint32_t s16, ph16;             /* the beat's clock, straight (no swing, no RATE): 1/16s since a start,
                                              * the phase in this one (STEP_Q); it goes on while stopped */
    volatile uint32_t tap_w, tap_t[8];       /* OCT- presses: how many, the last eight's times */
    uint32_t acc, odd, btn;                  /* the phase since the step's place without swing; it is a pair's second
                                              * (the swing's: it starts late, and ends where the pair does) */
} sq;
static struct {                              /* the main loop's */
    uint32_t step, count, restarts, firsts;  /* the step shown, the count, restarts and first steps seen */
    float beat;                              /* the beat's time, in beats (4096 round): the tick's */
    uint32_t b16;                            /* and as whole 1/16s and the part of one (the LFOs': any cycle whole) */
    float bph;
    uint32_t tap_r, tap_last, tap_n, tap_iv[4];
    uint32_t held, turned, press_ms[NSTEP];  /* white keys held; touched by a knob while held; when pressed */
    uint32_t wipe;                           /* keys pressed with HOME held: their locks cleared (not held) */
    uint32_t first, wrap;                    /* this frame: the first step began; and not from a start (a loop) */
    uint32_t pass;                           /* the step happens (CHANCE): its hit and its locks */
} seq;

/* A MIDI clock (F8, 24 a beat, from USB or the TRS jack) carries the beat and the steps along: while one comes in, the
 * place they are at is how many of them there have been, and between two of them as far as the time since says. So they
 * never drift from the one who sends them, however long. After a start (FA) the next one is the first step; without one
 * it goes on from where it was, and PLAY says where the first step is. Stop (FC) stops nothing here, and when no more
 * come the last tempo goes on. A start does not play what PLAY held has stopped: it only puts the LFOs' beat there.
 *
 * They come a little early and late: `at` and `per`, when the last one was due and how far apart they are, are the line
 * through the ones so far, from CK_N of them on through about the last CK_N (the first few find it in no time, the many
 * hold it still). One that is half a gap or more off is counted, but not believed: a beat of those, and the line starts
 * anew. The tick's alone (app_tick); the main loop reads `on` and `bpm10` (clock_in). From Lumagraft */
#define CK_N 48u
#define CK_MS (1000u * PLAT_TICKS_PER_US)    /* a ms, in ticks */
#define CK_GAP(b10) (600.0f * 1e6f * (float)PLAT_TICKS_PER_US / 24.0f / (b10))   /* ticks between two, at that tempo (in
                                              * tenths) */
#define CK_LOST 500u                         /* ms without one: no more come */
#define CK_SHOW 96u                          /* the tempo shown is the line's mean over so many of them */
#define CK_LAG 32.0f                         /* ms: how soon the steps are where the clock is, when they are not */
#define CK_TOP (STEP_Q >> 3)                 /* the furthest in a ms (the shortest step there is: twice that) */
static struct {
    volatile uint32_t on;                    /* they come */
    volatile uint32_t bpm10;                 /* the tempo shown */
    uint32_t port;                           /* from there: another port's are left out meanwhile */
    uint32_t start;                          /* a start came from that port + 1, its first one not yet */
    uint32_t n;                              /* how many the line goes through, up to CK_N */
    int32_t bad;                             /* how many in a row were off it (under 0: so many more may be) */
    int32_t pos;                             /* the last one's number: 6 times its place in 1/16s (sq.s16) */
    uint32_t at, came;                       /* when it was due, when it came, in ticks */
    float per;                               /* ticks between two, by the line */
    float gap;                               /* the same, as it is used (the line's, once it has a few) */
    uint32_t ms, tick;                       /* when the last one was taken; the last app_tick's time */
    uint32_t held;                           /* the longest the tick was held up, in ms (the console's: read, it is 0) */
    float off;                               /* the line's tempo less the one shown, added up over `noff` of `mean` */
    uint32_t noff, mean;
} ck;

static uint32_t ck_now(void)                 /* (the host: its simulated time) */
{
#ifdef PLAT_HOST
    return plat_ms() * CK_MS;
#else
    return plat_ticks24();
#endif
}

static int ck_line(uint32_t t)               /* one that came at t: the line; 1 = its tempo can be shown */
{
    float e, m = (float)ck.n;
    if (ck.n < 2u) {
        if (ck.n)
            ck.per = (float)(t - ck.at);
        ck.at = t;
        ck.bad = 0;
    } else {
        ck.at += (uint32_t)(ck.per + 0.5f);
        e = (float)(int32_t)(t - ck.at);
        if (ck.n > 6u && (e < 0.0f ? -e : e) > 0.5f * ck.per) {
            if (++ck.bad < 24)
                return 0;
            ck.at = t;
            ck.n = 0;
        } else {
            ck.bad = 0;
            ck.at += (uint32_t)(int32_t)(e * 2.0f * (2.0f * m + 1.0f) / ((m + 1.0f) * (m + 2.0f)));
            ck.per += e * 6.0f / ((m + 1.0f) * (m + 2.0f));
        }
    }
    if (ck.per < CK_GAP(4000.0f))
        ck.per = CK_GAP(4000.0f);
    if (ck.per > CK_GAP(200.0f))
        ck.per = CK_GAP(200.0f);
    if (ck.n < CK_N)
        ck.n++;
    if (ck.n >= 8u)
        ck.gap = ck.per;
    return ck.n >= 24u;
}

static void ck_show(void)                    /* the line's tempo into the one shown. The line wanders by a tenth when
                                              * they come early and late: so by its mean, over a beat at first, then
                                              * longer; half a BPM off and more: at once */
{
    float d = CK_GAP(1.0f) / ck.per - (float)ck.bpm10;
    int far = d > 5.0f || d < -5.0f;
    ck.off += d;
    if (++ck.noff < ck.mean && !far)
        return;
    if (!far)
        d = ck.off / (float)ck.noff;
    ck.mean = far ? 24u : ck.mean < CK_SHOW ? 2u * ck.mean : CK_SHOW;
    ck.off = 0.0f;
    ck.noff = 0;
    if (d > 0.7f || d < -0.7f)               /* (not to and fro between two) */
        ck.bpm10 = (uint32_t)((float)ck.bpm10 + d + 0.5f);
}

static int ck_take(uint32_t now)             /* what came in by MIDI, each ms: 1 = a start's first clock */
{
    uint32_t pkt, st, t, i;
    int port, go = 0;
    if (now - ck.tick > ck.held)
        ck.held = now - ck.tick;
    if (ck.on && now - ck.tick > 5u) {       /* (held up, by a save: the computer held its clocks back too, and they
                                              * come now, all at once: not lost, and no other tempo) */
        ck.ms += now - ck.tick;
        ck.bad -= (int32_t)((float)(now - ck.tick) * (float)CK_MS / ck.gap);
    }
    ck.tick = now;
    for (i = 0; i < 32u && plat_midi_in(&pkt, &port); i++) {   /* (whatever else comes in: nothing yet) */
        st = pkt >> 8 & 0xFFu;
        if (ck.on && (uint32_t)port != ck.port)
            continue;
        if (st == 0xFAu)
            ck.start = (uint32_t)port + 1u;
        if (st != 0xF8u)
            continue;
#ifdef PLAT_HOST
        t = ck_now();
#else
        t = plat_midi_in_t24();              /* as it landed (fm1.toml midi_stamp) */
#endif
        if (!ck.on) {
            uint32_t b = pat.bpm10 < 400u ? 1200u : pat.bpm10;   /* (0: before app_init) */
            ck.port = (uint32_t)port;
            ck.n = 0;
            ck.per = ck.gap = CK_GAP((float)b);
            ck.off = 0.0f;
            ck.noff = 0;
            ck.mean = 24u;
            ck.bpm10 = b;
            ck.pos = (int32_t)(sq.s16 * 6u + (sq.ph16 + STEP_Q / 12u) / (STEP_Q / 6u));   /* (the nearest) */
            ck.on = 1;
        } else {
            ck.pos++;
        }
        if (ck.start == (uint32_t)port + 1u) {
            ck.pos = 0;
            go = 1;
        }
        ck.start = 0;
        if (ck.n < 3u && (float)(t - ck.came) < 0.5f * CK_GAP(4000.0f))   /* (the first ones all at once: a computer
                                              * that had sent nothing for a while held them back (a Mac: 7, for a
                                              * seventh of a second). The line from the last of them on) */
            ck.n = 0;
        ck.came = t;
        ck.ms = now;
        if (ck_line(t))
            ck_show();
    }
    if (ck.on && now - ck.ms > CK_LOST)
        ck.on = 0;
    return go;
}

static float ck_since(void)                  /* clocks since the last one, by the time */
{
    uint32_t now = ck_now();
    float x = (float)(int32_t)(now - ck.at) / ck.gap, late = (float)(now - ck.came) / ck.gap;
    x = x < -1.0f ? -1.0f : x > 2.0f ? 2.0f : x;   /* (the count is what holds, also while the line is off) */
    return late > 2.0f ? late : x;           /* (they stopped, it seems: on without them) */
}

static uint32_t ck_step(void)                /* this ms's step of the beat and the steps, STEP_Q a 1/16: the clock's
                                              * tempo, and what they are off it, over CK_LAG; never back */
{
    float off = (float)(ck.pos - (int32_t)(sq.s16 * 6u)) + ck_since() - (float)sq.ph16 * (6.0f / (float)STEP_Q);
    float d = ((float)CK_MS / ck.gap + off * (1.0f / CK_LAG)) * ((float)STEP_Q / 6.0f);
    return d <= 0.0f ? 0u : d >= (float)CK_TOP ? CK_TOP : (uint32_t)d;
}

#ifdef PLAT_HOST
static uint32_t sim_hold;                    /* `hold MS`: no tick until then, as while the flash is written */
#endif
void app_tick(void)
{
    uint32_t b = plat_buttons(), down = b & ~sq.btn, now = plat_ms(), by, len;
    int go, play = down >> B_PLAY & 1u;
#ifdef PLAT_HOST
    if (now < sim_hold)
        return;
#endif
    go = ck_take(now);
    sq.btn = b;
    if (down >> B_OCTDN & 1u) {
        sq.tap_t[sq.tap_w & 7u] = now;
        sq.tap_w++;
    }
    if (sq.playing) {
        if (play)
            sq.holds = ++sq.plays;           /* (playing: held, this one stops it, the main loop's) */
    } else if (play && sq.stopped) {
        sq.stopped = 0;                      /* stopped: PLAY plays it again, from the first step (held, it goes on) */
        sq.playing = 1;
        sq.plays++;
    }
    if (sq.playing ? sq.start || play || go : go) {   /* the first step, now (PLAY: again; a MIDI start); stopped, a
                                              * start: the beat alone */
        sq.s16 = sq.ph16 = 0;
        if (ck.on && !go) {                  /* (by whole clocks: the nearest one is the first) */
            float x = ck_since();
            ck.pos = -(int32_t)(x + (x < 0.0f ? -0.5f : 0.5f));
        }
        if (!sq.playing)
            return;
        sq.start = 0;
        sq.restarts++;
        sq.acc = sq.odd = 0;
        sq.step = 0;
        sq.l32 = sq.l32_want;
        sq.l32_now = sq.pos = 0;
        sq.firsts++;
        sq.t_ms = now;
        sq.count++;
        return;
    }
    by = ck.on ? ck_step() : sq.inc;
    sq.ph16 += by;
    if (sq.ph16 >= STEP_Q) {
        sq.ph16 -= STEP_Q;
        sq.s16++;
    }
    if (!sq.playing)
        return;
    if (sq.l32_now) {                        /* a scene's RATE, from its first step (the step's time gone kept; a late
                                              * one's, swung: from its place without) */
        sq.l32_now = 0;
        if (sq.l32_want != sq.l32) {
            sq.l32 = sq.l32_want;
            sq.pos = sq.odd = 0;
            while (sq.acc >= STEP_Q / 2u * sq.l32) {
                sq.acc -= STEP_Q / 2u * sq.l32;
                sq.pos = (sq.pos + sq.l32) & 31u;
                sq.odd ^= 1u;
            }
        }
    }
    /* A step's place is on the straight beat, a pair's second one starts after it by the swing: whatever SWING, LENGTH
     * (an odd one too) and how they are turned, the pairs stay on the beat (and so with a MIDI clock) */
    sq.acc += by;
    len = STEP_Q / 2u * sq.l32;
    if (sq.acc >= len + (sq.odd ? 0u : len / 50u * sq.swing)) {
        sq.acc -= len;
        sq.odd ^= 1u;
        sq.pos = (sq.pos + sq.l32) & 31u;
        if (!(sq.pos & 7u) && (sq.l32 < 8u || !sq.swing || !sq.odd)) {   /* a beat (a step a beat or longer, swung: a
                                                                          * pair's end): a RATE turned to takes
                                                                          * over, the steps on the beat */
            sq.pos = 0;
            if (sq.l32 != sq.l32_want) {
                sq.l32 = sq.l32_want;
                sq.odd = 0;
            }
        }
        sq.step = sq.step + 1u < sq.len ? sq.step + 1u : 0u;
        if (!sq.step)
            sq.firsts++;
        sq.t_ms = now;
        sq.count++;
    }
}

static void seq_set(void)                    /* the tick's tempo, length, swing, rate from the pattern and the knobs */
{
    sq.inc = (uint32_t)((float)pat.bpm10 * ((float)STEP_Q * 4.0f / 600000.0f));
    sq.len = pv[P_LENGTH] + 1u;
    sq.swing = pv[P_SWING];
    sq.l32_want = SRATE_L32[pv[P_RATE] % NSRATE];
    if (!sq.l32)                             /* (before the first start) */
        sq.l32 = sq.l32_want;
}

static void seq_clear(void)
{
    uint32_t s, p;
    pat.trig = 0;
    pat.bpm10 = 1200;
    for (s = 0; s < NSTEP; s++)
        for (p = 0; p < P_N; p++)
            pat.lk[s][p] = NO_LOCK;
}

static int step_locked(uint32_t s)
{
    uint32_t p;
    for (p = 0; p < P_N; p++)
        if (pat.lk[s][p] != NO_LOCK)
            return 1;
    return 0;
}

/* A lock is relative: an offset from the parameter's base (its knob), so a knob turned while the pattern plays takes
 * the locked steps with it. The step's value stops at the ends, the offset is kept (HUE goes round). A parameter with
 * names (a source, a palette, a mirror, a blend) is locked to one of them instead. Stored: offset + LK_ZERO (0..254);
 * an offset of 0 is no lock */
#define LK_ZERO 127
static int lk_rel(uint32_t p) { return PDEF[p].kind != PK_ENUM && PDEF[p].kind != PK_DEST; }
static int lk_round(uint32_t p) { return p == P_HUE || p == P_BHUE; }

/* p's base at a step whose locks are lk: v[p], or (a step with its own source) that source's own knob; b, bb the
 * sources' knob banks, A's and B's */
static uint32_t base_of(const uint8_t *v, const uint8_t (*b)[4], const uint8_t (*bb)[4], const uint8_t *lk, uint32_t p)
{
    uint32_t src;
    if (p >= P_S1 && p <= P_S4) {
        src = lk[P_SRC] < SRC_N ? lk[P_SRC] : v[P_SRC];
        if (src != v[P_SRC])
            return b[src][p - P_S1];
    }
    if (p >= P_B1 && p <= P_B4) {             /* (layer B's the same way) */
        src = lk[P_BSRC] < SRC_N ? lk[P_BSRC] : v[P_BSRC];
        if (src != v[P_BSRC])
            return bb[src][p - P_B1];
    }
    return v[p];
}

static uint32_t lk_over(uint32_t p, uint32_t base, uint32_t l)   /* the lock l over its base: the step's value */
{
    int32_t v, n = (int32_t)PDEF[p].max + 1;
    if (l == NO_LOCK)
        return base;
    if (!lk_rel(p))
        return l;
    v = (int32_t)base + (int32_t)l - LK_ZERO;
    if (lk_round(p))
        return (uint32_t)((v % n + n) % n);
    return (uint32_t)clamp(v, 0, n - 1);
}

static uint8_t lk_make(uint32_t p, uint32_t base, int32_t v)   /* the lock that gives p the value v over its base */
{
    int32_t n = (int32_t)PDEF[p].max + 1, d;
    v = clamp(v, 0, n - 1);
    if (!lk_rel(p))
        return (uint8_t)v;
    d = v - clamp((int32_t)base, 0, n - 1);
    if (lk_round(p)) {                       /* the shorter way round */
        d = (d % n + n) % n;
        if (d >= n / 2)
            d -= n;
    }
    return d ? (uint8_t)(d + LK_ZERO) : (uint8_t)NO_LOCK;
}

static int lk_ok(uint32_t p, uint32_t l)     /* a stored lock that can be */
{
    uint32_t d = l > LK_ZERO ? l - LK_ZERO : LK_ZERO - l;
    if (l == NO_LOCK)
        return 1;
    if (!PDEF[p].lock)
        return 0;
    return lk_rel(p) ? l != LK_ZERO && d <= PDEF[p].max : l <= PDEF[p].max;
}

static uint32_t step_base(uint32_t s, uint32_t p) { return base_of(pv, sv, svb, pat.lk[s], p); }
static uint32_t step_val(uint32_t s, uint32_t p);
/* a source's knob counting a few steps (rb_steps): its steps there, at step s (-1: the pattern's own); else 0 */
static const rb_steps_t *steps_at(uint32_t p, int32_t s)
{
    uint32_t src;
    if (p >= P_S1 && p <= P_S4) {
        src = s < 0 ? pv[P_SRC] : step_val((uint32_t)s, P_SRC);
        return rb_steps(src, p - P_S1);
    }
    if (p >= P_B1 && p <= P_B4) {
        src = s < 0 ? pv[P_BSRC] : step_val((uint32_t)s, P_BSRC);
        return rb_steps(src, p - P_B1);
    }
    return 0;
}

static uint32_t step_rep(const rb_steps_t *st, uint32_t v, int32_t d)   /* v moved d steps: the middle of its step
                                                                       * (an LFO, a hit either way alike) */
{
    int32_t i = clamp((int32_t)(v * st->n / 128u) + d, 0, (int32_t)st->n - 1);
    return (2u * (uint32_t)i + 1u) * 64u / st->n;
}

static int32_t div_round(int32_t a, int32_t b) { return (a >= 0 ? a + b / 2 : a - b / 2) / b; }   /* (b > 0) */

/* A lock on a source's knob counting a few steps counts them: a name's, the one chosen (as the names'; stored
 * LK_ZERO + 1 + the step); a count's, how many steps from its base's, kept as the offset they are (the steps * 128 /
 * n, rounded: the same lock as any other source's knob's, the step's source changed) */
static int32_t lk_steps(const rb_steps_t *st, uint32_t l) { return div_round(((int32_t)l - LK_ZERO) * st->n, 128); }

static uint32_t step_val(uint32_t s, uint32_t p)
{
    uint32_t base = step_base(s, p), l = pat.lk[s][p];
    const rb_steps_t *st = l != NO_LOCK ? steps_at(p, (int32_t)s) : 0;
    if (st && st->name)
        return step_rep(st, 0u, (int32_t)l - LK_ZERO - 1);
    if (st)
        return step_rep(st, base, lk_steps(st, l));
    return lk_over(p, base, l);
}

static void step_lock(uint32_t s, uint32_t p, int32_t v)
{
    const rb_steps_t *st = steps_at(p, (int32_t)s);
    if (st) {
        int32_t i = clamp(v, 0, 127) * (int32_t)st->n / 128, b = (int32_t)(step_base(s, p) * st->n / 128u);
        pat.lk[s][p] = (uint8_t)(st->name ? LK_ZERO + 1 + i
                                          : i != b ? LK_ZERO + div_round((i - b) * 128, (int32_t)st->n) : (int32_t)NO_LOCK);
        return;
    }
    pat.lk[s][p] = lk_make(p, step_base(s, p), v);
}

static void step_nudge(uint32_t s, uint32_t p, int32_t d)   /* step s's lock of p moved by d: its offset, as the panel
                                                              * shows it (beyond an end too; 0: no lock); a name's:
                                                              * the next ones */
{
    int32_t n = (int32_t)PDEF[p].max + 1, o;
    uint32_t l = pat.lk[s][p];
    if (!lk_rel(p)) {                        /* (a source: along the knobs' order) */
        int32_t v = (int32_t)named_pos(p, step_val(s, p)) + d;
        step_lock(s, p, p == P_SRC || p == P_BSRC ? (int32_t)named_at(p, (uint32_t)clamp(v, 0, n - 1)) : v);
        return;
    }
    o = (l == NO_LOCK ? 0 : (int32_t)l - LK_ZERO) + d;
    if (lk_round(p)) {
        o = (o % n + n) % n;
        if (o >= n / 2)
            o -= n;
    } else
        o = clamp(o, 1 - n, n - 1);
    pat.lk[s][p] = o ? (uint8_t)(o + LK_ZERO) : (uint8_t)NO_LOCK;
}

#define CHG_MS 600u                          /* GROW's word, how long */
#define GRAB_MS 200u                         /* a step key held this long (or a knob turned) shows the step's picture */
static int32_t show_step(void)               /* the step the panel and the picture show: the first held, or -1 */
{
    uint32_t i;
    for (i = 0; i < NSTEP; i++)
        if (seq.held >> i & 1u)
            return (int32_t)i;
    return -1;
}

static void tap_take(uint32_t t)             /* an OCT- press: the tempo from the last four gaps */
{
    uint32_t iv = t - seq.tap_last, i, n, sum = 0;
    seq.tap_last = t;
    if (iv < 150u || iv > 2000u) {           /* the first tap, or a new start */
        seq.tap_n = 0;
        return;
    }
    seq.tap_iv[seq.tap_n & 3u] = iv;
    seq.tap_n++;
    n = seq.tap_n < 4u ? seq.tap_n : 4u;
    for (i = 0; i < n; i++)
        sum += seq.tap_iv[i];
    pat.bpm10 = (uint16_t)clamp((int32_t)(600000u * n / sum), 400, 2400);
    seq_set();
}

static uint32_t rnd_state = 0x9E3779B9u;
static uint32_t rnd(void)                    /* xorshift: chance and growth */
{
    rnd_state ^= rnd_state << 13;
    rnd_state ^= rnd_state >> 17;
    rnd_state ^= rnd_state << 5;
    return rnd_state;
}

/* the black keys, in their groups on the keyboard (3 2 3 2 1): light and the beat; time; movement; shape; GLITCH.
 * Effects while held */
enum { FX_BLACK, FX_STROBE, FX_ROLL, FX_FREEZE, FX_REVERSE, FX_RUSH, FX_SMEAR, FX_SHAKE, FX_MIRROR, FX_MOSAIC,
       FX_GLITCH, FX_N };
static const char *const FX_NAME[FX_N] = {"BLACK", "STROBE", "ROLL", "FREEZE", "REVERSE", "RUSH", "SMEAR", "SHAKE",
                                          "MIRROR", "MOSAIC", "GLITCH"};
static const uint8_t BK[FX_N] = PLAT_BLACK_KEYS;
static const uint8_t KEY_P[FX_N] = {P_NONE, P_KSTROBE, P_KROLL, P_NONE, P_NONE, P_KRUSH, P_KSMEAR, P_KSHAKE,
                                    P_KMIRROR, P_KMOSAIC, P_KGLITCH};   /* each black key's setting (KEY EFFECTS) */
static uint32_t fx_held;                     /* bit FX_*: held */
static uint32_t fx_latch;                    /* bit FX_*: kept on (FX held, the key pressed; pressed again: off) */
static uint32_t fx_act;                      /* on: held or kept */
static struct {
    uint32_t wait, used;                     /* FX pressed on its page: the next row when let go, unless a black key
                                              * was pressed meanwhile (kept or let go) */
} fxb;
static uint32_t fx_sel = FX_STROBE;          /* the black key pressed last: KEY EFFECTS' K1 its setting */
#define KEY_ROW 0u                           /* EFFECTS' row of KEY EFFECTS (FX: there first) */
static uint32_t shown_val(uint32_t p);
static uint32_t blend_p(void)                /* LAYER K4: the (shown) blend's own (WARP ANGLE, TINT SPREAD, KEY and
                                              * OVER BAND; the others none) */
{
    uint32_t b = shown_val(P_BLEND);
    return b == BL_WARP ? P_ANGLE : b == BL_TINT ? P_SPREAD : b == BL_KEY || b == BL_OVER ? P_BAND : P_NONE;
}

static uint32_t page_p(uint32_t page, uint32_t row, uint32_t k)   /* the parameter knob k sets there */
{
    if (page == PG_FX && row == KEY_ROW)
        return k ? P_NONE : KEY_P[fx_sel];
    if (page == PG_LAYER && k == 3u)         /* (the blend's own knob) */
        return blend_p();
    return PAGE_P[page][row][k];
}
static uint32_t roll_step, roll_n;           /* ROLL: the step it repeats, the 1/32 it last fired on */

static void ev_build(void);
static uint32_t lfo_mod(uint32_t p, uint32_t v0);
static void hit_fire(uint32_t s, uint32_t t0);
static void hit_stop(void);

static void step_begin(void)                 /* a step begins: whether it happens (CHANCE), its hits (again when a
                                              * scene comes in on it: the new scene's) */
{
    seq.pass = rnd() % 127u < lfo_mod(P_CHANCE, step_val(seq.step, P_CHANCE));   /* CHANCE 127: always */
    if (sq.playing && seq.pass && (pat.trig >> seq.step & 1u) && !(fx_act >> FX_ROLL & 1u))
        hit_fire(seq.step, sq.t_ms);         /* (ROLL: its step's hits instead, make_frame) */
}

static void beat_read(void);
static int clock_has(void);

static void seq_frame(void)                  /* the main loop's side, each frame: taps, a new step */
{
    uint32_t c = sq.count, f1 = sq.firsts;
    seq.first = seq.wrap = 0;
    while (seq.tap_r != sq.tap_w) {
        if (!clock_has())
            tap_take(sq.tap_t[seq.tap_r & 7u]);
        seq.tap_r++;
    }
    if (c != seq.count) {
        uint32_t restart = seq.restarts != sq.restarts;
        if (restart)
            seq.restarts = sq.restarts;
        seq.count = c;
        seq.step = sq.step;
        seq.first = f1 != seq.firsts;        /* (counted by the tick: at 1/32 a step can pass within a frame) */
        seq.firsts = f1;
        seq.wrap = seq.first && !restart;
        if (sq.playing)                      /* (the LFOs at the step, not at the last picture: CHANCE, the hits) */
            beat_read();
        step_begin();
    }
}

static void beat_read(void)                  /* the LFOs' beat: the tick's straight 1/16s (no swing, no RATE; stopped,
                                              * they go on) */
{
    uint32_t n, ph;
    do {
        n = sq.s16;
        ph = sq.ph16;
    } while (n != sq.s16);
    seq.b16 = n;
    seq.bph = (float)ph * (1.0f / (float)STEP_Q);
    seq.beat = ((float)(seq.b16 & 16383u) + seq.bph) * 0.25f;   /* (4096 beats: whole for the 1/4s, 1/8s ..) */
}

static float lfo_rand(int32_t n, uint32_t seed)   /* -1..1, the same for the same cycle */
{
    uint32_t x = (uint32_t)n * 2654435761u ^ (seed * 0x9E3779B9u + 0x7F4A7C15u);
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return (float)(x & 0xFFFFu) * (1.0f / 32768.0f) - 1.0f;
}

static float lfo_wave(uint32_t shape, int32_t n, float f, uint32_t seed)   /* cycle n, f of the way -> -1..1 */
{
    float a, b;
    switch (shape) {
    case 0: return fm_sinf(f * 6.2831853f);
    case 1: return f < 0.5f ? 4.0f * f - 1.0f : 3.0f - 4.0f * f;
    case 2: return 2.0f * f - 1.0f;
    case 3: return f < 0.5f ? 1.0f : -1.0f;
    case 4: return lfo_rand(n, seed);
    default:                                 /* from one random value to the next, smoothly */
        a = lfo_rand(n, seed);
        b = lfo_rand(n + 1, seed);
        return a + (b - a) * f * f * (3.0f - 2.0f * f);
    }
}

static uint32_t mod_fit(uint32_t p, int32_t v)   /* a value moved (an LFO, a hit) into p's range: a name, a hue
                                                  * round, the rest at the ends */
{
    int32_t n = (int32_t)PDEF[p].max + 1;
    if (PDEF[p].kind == PK_ENUM || p == P_HUE || p == P_BHUE)
        return (uint32_t)((v % n + n) % n);
    return (uint32_t)clamp(v, 0, n - 1);
}

static uint32_t shown_val(uint32_t p);
static int few_ev;                           /* few_steps' sources: the picture's (ev, while it is made: the LFOs, the
                                              * hits), else the panel's (shown) */
static const rb_steps_t *few_steps(uint32_t p)   /* p a source's knob counting a few steps (there): its steps; else 0 */
{
    uint32_t src;
    if (p >= P_S1 && p <= P_S4) {
        src = few_ev ? ev[P_SRC] : shown_val(P_SRC);
        return src < SRC_N ? rb_steps(src, p - P_S1) : 0;
    }
    if (p >= P_B1 && p <= P_B4) {
        src = few_ev ? ev[P_BSRC] : shown_val(P_BSRC);
        return src < SRC_N ? rb_steps(src, p - P_B1) : 0;
    }
    return 0;
}

static uint32_t few_n(uint32_t p)            /* p (a TARGET) has few values, the names, the hues, a source's knob's
                                              * steps: how many; else 0 */
{
    const rb_steps_t *st;
    if (p >= P_N)                            /* (none: a stored TARGET out of range, before it is checked) */
        return 0u;
    if (PDEF[p].kind == PK_ENUM || p == P_HUE || p == P_BHUE)
        return PDEF[p].max + 1u;
    st = few_steps(p);
    return st ? st->n : 0u;
}

static uint32_t few_move(uint32_t p, uint32_t v0, int32_t o)   /* v0 moved o of p's few values: names and hues round;
                                                              * a source's steps, names round, counts at their ends
                                                              * (the step's middle) */
{
    const rb_steps_t *st = PDEF[p].kind == PK_ENUM || p == P_HUE || p == P_BHUE ? 0 : few_steps(p);
    int32_t n, i;
    if (!st)
        return named_at(p, mod_fit(p, (int32_t)named_pos(p, v0) + o));
    n = (int32_t)st->n;
    i = (int32_t)(v0 * st->n / 128u) + o;
    i = st->name ? (i % n + n) % n : clamp(i, 0, n - 1);
    return (2u * (uint32_t)i + 1u) * 64u / st->n;
}

static uint32_t few_n_t(uint32_t t) { return t ? few_n(t - 1u) : 0u; }   /* (a TARGET t: a parameter + 1, 0 OFF) */

static int32_t depth_lim(uint32_t t)         /* how far a DEPTH for TARGET t (a parameter + 1; 0 OFF) reaches either
                                              * way: on few values (few_n) as far as all of them (half: they go
                                              * round; a count's steps: not round, all); 0, the whole -64..63 */
{
    const rb_steps_t *st = t ? few_steps(t - 1u) : 0;
    return st && !st->name ? (int32_t)st->n - 1 : t ? (int32_t)few_n(t - 1u) / 2 : 0;
}

static int32_t depth_of(uint32_t t, uint32_t v)   /* a DEPTH's value v for TARGET t: -64..63, or as far as depth_lim */
{
    int32_t d = (int32_t)v - 64, m = depth_lim(t);
    return m ? clamp(d, -m, m) : d;
}

static uint32_t depth_target(uint32_t p)     /* p an LFO's or a HIT's DEPTH: its TARGET (the parameter); else P_NONE */
{
    uint32_t i;
    for (i = 0; i < NLFO; i++)
        if (p == LFO_P[i] + 3u)
            return LFO_P[i];
    for (i = 0; i < NHIT; i++)
        if (p == HIT_P[i] + 3u)
            return HIT_P[i];
    return P_NONE;
}

static int dest_ok(uint32_t p, uint32_t t)   /* t (a parameter + 1; 0 OFF) a TARGET for p (an LFO's or a HIT's):
                                              * what locks, but not a TARGET; a HIT not a HIT's, nor CHANCE (it
                                              * decides before the hit) */
{
    uint32_t q = t - 1u;
    if (!t)
        return 1;
    if (q >= P_N || !PDEF[q].lock || PDEF[q].kind == PK_DEST)
        return 0;
    return !hit_of(p) || (q != P_CHANCE && !hit_of(q));
}

static uint32_t lfo_mod(uint32_t p, uint32_t v0)   /* parameter p's value v0 with the LFOs aimed at it (several:
                                                  * added) */
{
    uint32_t l, max = PDEF[p].max, n = few_n(p);
    int32_t v = (int32_t)named_pos(p, v0), o = 0;
    for (l = 0; l < NLFO; l++) {
        uint32_t base = LFO_P[l], len = RATE_16[pv[base + 1u] % NRATE];
        int32_t depth = depth_of(p + 1u, pv[base + 3u]);
        float w;
        if (pv[base] != p + 1u || !depth)
            continue;
        w = lfo_wave(pv[base + 2u], (int32_t)(seq.b16 / len), ((float)(seq.b16 % len) + seq.bph) / (float)len, l);
        if (n) {                             /* few values: DEPTH of them either way, each as long (all: each once;
                                              * a source's counts stop at their ends: all the way either way) */
            const rb_steps_t *st = few_steps(p);
            int32_t r = depth < 0 ? -depth : depth;
            int32_t bins = 2 * r + 1 < (int32_t)n || (st && !st->name) ? 2 * r + 1 : (int32_t)n;
            int32_t i = (int32_t)(((depth < 0 ? -w : w) + 1.0f) * 0.5f * (float)bins);
            o += (i < bins ? i : bins - 1) - r;
        } else
            v += (int32_t)(w * (float)depth * (float)(max + 1u) * (1.0f / 64.0f));
    }
    return n ? few_move(p, v0, o) : named_at(p, mod_fit(p, v));
}

static void lfo_apply(void)                  /* the LFOs over this frame's values (a TARGET once: lfo_mod adds them
                                              * all) */
{
    uint32_t l, m;
    for (l = 0; l < NLFO; l++) {
        uint32_t dest = pv[LFO_P[l]];
        for (m = 0; m < l && pv[LFO_P[m]] != dest; m++)
            ;
        if (dest && m == l && dest_ok(LFO_P[l], dest))
            ev[dest - 1u] = (uint8_t)lfo_mod(dest - 1u, ev[dest - 1u]);
    }
}

/* The hits: a step that plays (on, its CHANCE passed) fires HIT 1 and 2, each moving its TARGET by DEPTH for a while
 * (DECAY), in its SHAPE, over the step's value and the LFOs (as an LFO would: the same reach). What a hit is, the
 * step's TARGET, DECAY, SHAPE, DEPTH (an LFO on them too), is kept from its start to its end, past the step */
static struct {
    uint32_t on, t0, dest, decay, shape;
    int32_t depth;
} hit[NHIT];

static uint32_t hit_fires;                   /* (counted: the host's expect) */

static void hit_fire(uint32_t s, uint32_t t0)   /* s: a step, or NSTEP: the base values */
{
    uint32_t h;
    int was = few_ev;
    uint8_t ea = ev[P_SRC], eb = ev[P_BSRC];
#define HV(q) (s < NSTEP ? step_val(s, q) : pv[q])
    hit_fires++;
    few_ev = 1;                              /* (a DEPTH on a source's steps: the picture's, the step's sources) */
    ev[P_SRC] = (uint8_t)HV(P_SRC);
    ev[P_BSRC] = (uint8_t)HV(P_BSRC);
    for (h = 0; h < NHIT; h++) {
        uint32_t b = HIT_P[h];
        hit[h].dest = HV(b);
        hit[h].decay = lfo_mod(b + 1u, HV(b + 1u));
        hit[h].shape = lfo_mod(b + 2u, HV(b + 2u));
        hit[h].depth = depth_of(hit[h].dest, lfo_mod(b + 3u, HV(b + 3u)));
        hit[h].t0 = t0;
        hit[h].on = hit[h].dest && hit[h].depth && dest_ok(b, hit[h].dest);
    }
#undef HV
    ev[P_SRC] = ea;
    ev[P_BSRC] = eb;
    few_ev = was;
}

static void hit_stop(void)
{
    uint32_t h;
    for (h = 0; h < NHIT; h++)
        hit[h].on = 0;
}

static float hit_env(uint32_t shape, uint32_t decay, float t)   /* a hit t ms on: 0..1, 0 once over (DROP: 1 at the
                                              * step, falling, DECAY 15 ms .. 1.5 s the fall's pace; SWELL, GATE:
                                              * twice that long, a frame and more) */
{
    float tau = 15.0f * fm_exp2f((float)decay * (6.64f / 127.0f)), e, len;
    if (shape == 0u) {
        e = fm_expf(-t / tau);
        return e < 0.004f ? 0.0f : e;
    }
    len = 2.0f * tau < 50.0f ? 50.0f : 2.0f * tau;
    return t >= len ? 0.0f : shape == 1u ? t / len : 1.0f;
}

static float hit_level(uint32_t h)           /* hit h now (hit_env; over: off) */
{
    float t = (float)(plat_ms() - hit[h].t0), e = hit_env(hit[h].shape, hit[h].decay, t);
    if (e <= 0.0f && (hit[h].shape != 1u || t > 0.0f))
        hit[h].on = 0;
    return e;
}

static void hit_apply(void)                  /* the hits over this frame's values */
{
    uint32_t h;
    for (h = 0; h < NHIT; h++) {
        uint32_t p = hit[h].dest - 1u;
        int32_t d = hit[h].depth, o;
        float e;
        if (!hit[h].on)
            continue;
        e = hit_level(h);
        if (few_n(p)) {                      /* few values: DEPTH of them at the top, one less each equal part down */
            o = (int32_t)(e * (float)((d < 0 ? -d : d) + 1));
            o = o > (d < 0 ? -d : d) ? (d < 0 ? -d : d) : o;
            o = d < 0 ? -o : o;
            ev[p] = (uint8_t)few_move(p, ev[p], o);
            continue;
        }
        o = (int32_t)(e * (float)d * (float)(PDEF[p].max + 1u) * (1.0f / 64.0f));
        ev[p] = (uint8_t)named_at(p, mod_fit(p, (int32_t)named_pos(p, ev[p]) + o));
    }
}

/* ---------------------------------------------------------------- settings --- */
#define SET_MAGIC 0x52425331u                /* "RBS1": the settings record; another magic loads defaults */
#define NSCENE 8u                            /* (16 once: OBJ_SC0..7 keep room for them; 9..16 left on the flash) */
typedef struct {
    uint32_t magic;
    uint8_t show_fps, show_load;             /* in the panel's header */
    uint8_t scene;                           /* the last one stored (the start loads it) */
    uint8_t no_master;                       /* 1: MASTER leaves the picture as it is (K4 OFF) */
    uint8_t key[NKEYP];                      /* KEY EFFECTS (P_KSTROBE..: pv's, here when stored) */
} settings_t;
#define SET_OLD_SZ 8u                        /* (the record before KEY EFFECTS: theirs the defaults) */
static settings_t set;
static uint8_t set_dirty;
static uint32_t master_used;                 /* the picture's brightness from MASTER (4096: full) */

static void settings_load(void)               /* (and KEY EFFECTS into pv) */
{
    int n = plat_store_load(OBJ_SETTINGS, &set, sizeof set);
    uint32_t k;
    if ((n != (int)sizeof set && n != (int)SET_OLD_SZ) || set.magic != SET_MAGIC || set.show_fps > 1u
        || set.show_load > 1u || set.no_master > 1u) {
        set.magic = SET_MAGIC;
        set.show_fps = set.show_load = 0;
        set.scene = set.no_master = 0;
        n = 0;
    }
    if (set.scene >= NSCENE)                 /* (stored last in 9..16, when there were 16) */
        set.scene = 0;
    for (k = 0; k < NKEYP; k++) {
        pv[P_N + k] = n == (int)sizeof set && set.key[k] <= PDEF[P_N + k].max ? set.key[k] : PDEF[P_N + k].def;
        set.key[k] = pv[P_N + k];
    }
}

static int settings_put(void)                /* the record to the flash, KEY EFFECTS as they are: 0 ok */
{
    uint32_t k;
    for (k = 0; k < NKEYP; k++)
        set.key[k] = pv[P_N + k];
    return plat_store_save(OBJ_SETTINGS, &set, sizeof set);
}

static void settings_save(void)              /* leaving the page or row: written if changed (no job outstanding
                                              * then) */
{
    if (set_dirty && settings_put() == 0)
        set_dirty = 0;
}

/* ------------------------------------------------------------------ growth --- */
/* The pattern grows while it plays: every EVERY loops, EVOLVE's worth of changes (0..4) at the first step: a step on
 * or off, a lock somewhere (GROW_P: what changes the picture well), or (RETURN) a step back as it was where the growth
 * began. That place is taken at the first change after the pattern was last edited by hand (or a scene came in) */
static const uint8_t GROW_P[] = {P_S1, P_S2, P_S3, P_S4, P_HUE, P_ZOOM, P_ROT, P_RIPPLE, P_TILE, P_SRC, P_PALETTE,
                                 P_FB, P_H1DEPTH, P_H2DEPTH, P_TRAIL};
#define NGROW (sizeof GROW_P / sizeof GROW_P[0])
static struct {
    uint32_t on, loops;                      /* a place to go back to; loops since the last growth */
    uint16_t trig;
    uint8_t lk[NSTEP][P_N];
} grow;

static void grow_change(uint32_t n, int hand)   /* n changes now (by hand, GROW: never a step put back) */
{
    uint32_t i, k, len = pv[P_LENGTH] + 1u;
    if (!grow.on) {
        grow.on = 1;
        grow.trig = pat.trig;
        for (i = 0; i < NSTEP; i++)
            for (k = 0; k < P_N; k++)
                grow.lk[i][k] = pat.lk[i][k];
    }
    for (i = 0; i < n; i++) {
        uint32_t s = rnd() % len, r = rnd() % 128u, m = 1u << s;
        if (!hand && r < pv[P_ELASTIC]) {    /* this step as it was */
            pat.trig = (uint16_t)((pat.trig & ~m) | (grow.trig & m));
            for (k = 0; k < P_N; k++)
                pat.lk[s][k] = grow.lk[s][k];
        } else if (r % 3u == 0u) {
            pat.trig ^= (uint16_t)m;
        } else {
            uint32_t p = GROW_P[rnd() % NGROW], max = PDEF[p].max;
            int32_t w = (int32_t)(max / 5u + 1u);
            if (PDEF[p].kind == PK_ENUM)
                step_lock(s, p, (int32_t)(rnd() % (max + 1u)));
            else                             /* (from the value seen: no change past an end, hidden until later) */
                step_lock(s, p, (int32_t)step_val(s, p) + (int32_t)(rnd() % (uint32_t)(2 * w + 1)) - w);
        }
    }
}

static void grow_back(void)                  /* where it grew from */
{
    uint32_t i, k;
    if (!grow.on)
        return;
    pat.trig = grow.trig;
    for (i = 0; i < NSTEP; i++)
        for (k = 0; k < P_N; k++)
            pat.lk[i][k] = grow.lk[i][k];
    grow.on = 0;
}

static int grow_loop(void)                   /* the first step: grow, if it is time; 1 if it did */
{
    uint32_t e = pv[P_EVOLVE], n;
    if (!e || ++grow.loops < 1u << pv[P_EVERY])
        return 0;
    grow.loops = 0;
    n = e / 32u + (rnd() % 32u < e % 32u);
    if (n)
        grow_change(n, 0);
    return n != 0;
}

/* ------------------------------------------------------------------ scenes --- */
/* 8 scenes (NSCENE): the pattern and every knob. PRESET picks one: a stored one comes in at the next first step
 * while playing; stopped, or an empty one, once PRESET rests; an empty one keeps what is there (a place to store a
 * variation). SAVE stores the scene. Two scenes an object; on the flash a header gives the counts (parameters,
 * sources, steps), so a later version reads an earlier one's scenes: the parameter table only grows at its end */
#define SC_PER_OBJ 2u
#define SC_MAGIC 0x52425343u                 /* "RBSC" */
#define SAVE_HOLD_MS 700u
typedef struct {
    uint8_t used;
    uint16_t trig, bpm10;
    uint8_t pv[P_N], sv[SRC_N][4], svb[SRC_N][4], lk[NSTEP][P_N];
} scene_t;
static scene_t scenes[NSCENE] PLAT_POOL;
#ifdef PLAT_HOST
static uint8_t sim_oldfmt;                   /* `oldscenes 1`: scenes stored as an earlier version did (a test) */
static uint8_t sim_oldhit[4] = {40, 24, 64, 50};   /* `oldhit P F S D`: PUNCH FLASH SHIFT DECAY so stored (2, 3) */
static int32_t sim_oldlk[3] = {-1, 0, 0};    /* `oldhitlock STEP P OFFSET`: that lock so stored too (1: a value) */
#endif
static uint8_t sc_io[PLAT_STORE_MAX] PLAT_POOL;
#define SCENE_REST_MS 300u                   /* PRESET still this long: the scene picked comes in, stopped (or empty) */
static struct {
    uint32_t cur, next, pending;             /* the scene; the one picked, waiting (for the first step, or a rest) */
    uint32_t turn_ms, chk_ms, changed;       /* PRESET last turned; changed (from the stored scene) checked at, and
                                              * so (or the scene empty) */
    uint32_t save_t, save_wait;              /* SAVE pressed at, and not yet taken */
    uint32_t msg_until;                      /* a word in the header until then (ms) */
    const char *msg;
} scn;

static void scene_take(scene_t *c)           /* what plays now -> c */
{
    uint32_t i, k;
    for (k = 0; k < 4u; k++)
        sv[pv[P_SRC]][k] = pv[P_S1 + k];
    for (k = 0; k < 4u; k++)
        svb[pv[P_BSRC]][k] = pv[P_B1 + k];
    c->used = 1;
    c->trig = pat.trig;
    c->bpm10 = pat.bpm10;
    for (i = 0; i < P_N; i++)
        c->pv[i] = pv[i];
    for (i = 0; i < SRC_N; i++)
        for (k = 0; k < 4u; k++) {
            c->sv[i][k] = sv[i][k];
            c->svb[i][k] = svb[i][k];
        }
    for (i = 0; i < NSTEP; i++)
        for (k = 0; k < P_N; k++)
            c->lk[i][k] = pat.lk[i][k];
}

static void seq_set(void);

static void scene_give(const scene_t *c)     /* c -> what plays */
{
    uint32_t i, k;
    pat.trig = c->trig;                      /* (the tempo and AUTO stay: they follow the music, not the scene) */
    for (i = 0; i < P_N; i++)
        if (i != P_AUTO && i != P_ORDER)
            pv[i] = c->pv[i] <= PDEF[i].max || PDEF[i].kind == PK_TEMPO ? c->pv[i] : PDEF[i].def;
    for (i = 0; i < SRC_N; i++)
        for (k = 0; k < 4u; k++) {
            sv[i][k] = c->sv[i][k];
            svb[i][k] = c->svb[i][k];
        }
    for (i = 0; i < NSTEP; i++)
        for (k = 0; k < P_N; k++)
            pat.lk[i][k] = lk_ok(k, c->lk[i][k]) ? c->lk[i][k] : NO_LOCK;
    seq_set();
}

static int scene_same(const scene_t *c)      /* what plays is c as stored (the tempo, AUTO and ORDER aside: they
                                              * follow the music); as scene_take would take it */
{
    uint32_t i, k, sa = pv[P_SRC], sb = pv[P_BSRC];
    if (!c->used || c->trig != pat.trig)
        return 0;
    for (i = 0; i < P_N; i++)
        if (i != P_TEMPO && i != P_AUTO && i != P_ORDER && c->pv[i] != pv[i])
            return 0;
    for (i = 0; i < SRC_N; i++)
        for (k = 0; k < 4u; k++)
            if (c->sv[i][k] != (i == sa ? pv[P_S1 + k] : sv[i][k])
                || c->svb[i][k] != (i == sb ? pv[P_B1 + k] : svb[i][k]))
                return 0;
    for (i = 0; i < NSTEP; i++)
        for (k = 0; k < P_N; k++)
            if (c->lk[i][k] != pat.lk[i][k])
                return 0;
    return 1;
}

static void scene_check(void)                /* changed since stored? (a few times a second, and when it may be) */
{
    scn.changed = !scene_same(&scenes[scn.cur]);
    scn.chk_ms = plat_ms();
}

static void scene_offsets(scene_t *c)        /* an earlier version's scene, its locks values: offsets now, the same
                                              * picture */
{
    uint32_t i, k;
    for (i = 0; i < NSTEP; i++)
        for (k = 0; k < P_N; k++)
            if (lk_rel(k) && c->lk[i][k] != NO_LOCK)
                c->lk[i][k] = (PDEF[k].lock || k == P_SHIFT || k == P_DECAY) && c->lk[i][k] <= PDEF[k].max
                                  ? lk_make(k, base_of(c->pv, c->sv, c->svb, c->lk[i], k), c->lk[i][k])
                                  : (uint8_t)NO_LOCK;
}

static void scene_hits(scene_t *c)          /* a scene from before HIT 1 and 2: of PUNCH, FLASH, SHIFT the two that
                                              * hit hardest (base or a step) as their TARGETs (SHIFT: HUE), the same
                                              * reach (DEPTH: half), their locks too; DECAY for both. The old ones at
                                              * rest, no locks, no LFO on them */
{
    static const uint8_t OLD[3] = {P_PUNCH, P_FLASH, P_SHIFT}, TO[3] = {P_PUNCH, P_FLASH, P_HUE}, ZERO[3] = {0, 0, 64};
    uint32_t amt[3], pick[2], h, i, s;
    for (i = 0; i < 3u; i++) {
        int32_t d = (int32_t)c->pv[OLD[i]] - ZERO[i];
        amt[i] = (uint32_t)(d < 0 ? -d : d) * (i == 2u ? 2u : 1u);
        for (s = 0; s < NSTEP; s++)
            if (c->lk[s][OLD[i]] != NO_LOCK) {
                d = (int32_t)lk_over(OLD[i], c->pv[OLD[i]], c->lk[s][OLD[i]]) - ZERO[i];
                d = (d < 0 ? -d : d) * (i == 2u ? 2 : 1);
                if ((uint32_t)d > amt[i])
                    amt[i] = (uint32_t)d;
            }
    }
    for (h = 0; h < 2u; h++) {
        uint32_t best = 3u, b = P_H1DEST + h * 4u;
        for (i = 0; i < 3u; i++)
            if (amt[i] && (h == 0u || i != pick[0]) && (best == 3u || amt[i] > amt[best]))
                best = i;
        pick[h] = best;
        c->pv[b] = best < 3u ? (uint8_t)(TO[best] + 1u) : 0u;
        c->pv[b + 1u] = c->pv[P_DECAY];
        c->pv[b + 2u] = 0;
        c->pv[b + 3u] = best < 3u ? (uint8_t)(64 + ((int32_t)c->pv[OLD[best]] - ZERO[best]) / 2) : 64u;
        for (s = 0; s < NSTEP; s++) {
            uint32_t l = best < 3u ? c->lk[s][OLD[best]] : NO_LOCK;
            int32_t o = l == NO_LOCK ? 0 : ((int32_t)l - LK_ZERO) / 2;
            c->lk[s][b] = c->lk[s][b + 2u] = NO_LOCK;
            c->lk[s][b + 1u] = c->lk[s][P_DECAY];
            c->lk[s][b + 3u] = o ? (uint8_t)(o + LK_ZERO) : (uint8_t)NO_LOCK;
        }
    }
    for (i = 0; i < 2u; i++) {
        uint32_t t = c->pv[P_L1DEST + i * 4u];
        if (t > P_SRC + 1u && t <= P_DECAY + 1u)
            c->pv[P_L1DEST + i * 4u] = 0;
    }
    c->pv[P_PUNCH] = c->pv[P_FLASH] = 0;
    c->pv[P_SHIFT] = 64;
    c->pv[P_DECAY] = 50;
    for (s = 0; s < NSTEP; s++)
        for (i = P_PUNCH; i <= P_DECAY; i++)
            c->lk[s][i] = NO_LOCK;
}

static uint8_t depth_was(uint32_t t, uint32_t v)   /* a DEPTH as it was before HIT 3 (63: TARGET t's whole range,
                                                    * what it reached cut toward 0) as it is now (depth_of) */
{
    int32_t d = (int32_t)v - 64, n = t ? (int32_t)few_n(t - 1u) : 0, r;
    if (!n)
        return (uint8_t)v;
    r = (d < 0 ? -d : d) * n / 64;
    return (uint8_t)(64 + depth_of(t, (uint32_t)(64 + (d < 0 ? -r : r))));
}

static void scene_depths(scene_t *c)         /* a scene from before HIT 3: the DEPTHs on few values (few_n) counting
                                              * them, as far as they went (a HIT's steps' too, their TARGETs') */
{
    uint32_t i, s;
    for (i = 0; i < NLFO; i++)
        c->pv[LFO_P[i] + 3u] = depth_was(c->pv[LFO_P[i]], c->pv[LFO_P[i] + 3u]);
    for (i = 0; i < NHIT; i++) {
        uint32_t b = HIT_P[i], t0 = c->pv[b], d0 = c->pv[b + 3u], n0 = depth_was(t0, d0);
        for (s = 0; s < NSTEP; s++)
            if (c->lk[s][b] != NO_LOCK || c->lk[s][b + 3u] != NO_LOCK)
                c->lk[s][b + 3u] = lk_make(b + 3u, n0, depth_was(lk_over(b, t0, c->lk[s][b]),
                                                                 lk_over(b + 3u, d0, c->lk[s][b + 3u])));
        c->pv[b + 3u] = n0;
    }
}

static void scenes_load(void)                /* every object into scenes[] (an absent or foreign one: empty) */
{
    uint32_t o, j, i, k;
    for (i = 0; i < NSCENE; i++)
        scenes[i].used = 0;
    for (o = 0; o < NSCENE / SC_PER_OBJ; o++) {
        int n = plat_store_load(OBJ_SC0 + o, sc_io, sizeof sc_io);
        uint32_t np, ns, nt, nb, rel, sz, at = 8;
        if (n < 8 || (uint32_t)(sc_io[0] | sc_io[1] << 8 | sc_io[2] << 16 | (uint32_t)sc_io[3] << 24) != SC_MAGIC)
            continue;
        np = sc_io[4];
        ns = sc_io[5];
        nt = sc_io[6];
        nb = sc_io[7] & 0x7Fu;               /* the knob banks after the sources' (1: layer B's; 0: older) */
        rel = sc_io[7] >> 7;                 /* the locks offsets (0: values, older) */
        sz = 5u + np + ns * 4u * (1u + nb) + nt * np;
        for (j = 0; j < SC_PER_OBJ && at + sz <= (uint32_t)n; j++, at += sz) {
            scene_t *c = &scenes[o * SC_PER_OBJ + j];
            const uint8_t *b = sc_io + at;
            if (!b[0])
                continue;
            c->used = 1;
            c->trig = (uint16_t)(b[1] | b[2] << 8);
            c->bpm10 = (uint16_t)clamp(b[3] | b[4] << 8, 400, 2400);
            b += 5;
            for (i = 0; i < P_N; i++)        /* (parameters it did not have yet, or out of range: their defaults) */
                c->pv[i] = i < np && (b[i] <= PDEF[i].max || PDEF[i].kind == PK_TEMPO) ? b[i] : PDEF[i].def;
            b += np;
            for (i = 0; i < SRC_N; i++)
                for (k = 0; k < 4u; k++) {
                    c->sv[i][k] = i < ns && b[i * 4u + k] <= 127u ? b[i * 4u + k] : SRC_DEF[i][k];   /* (out of
                                              * range: the default) */
                    c->svb[i][k] = i < ns && nb && b[(ns + i) * 4u + k] <= 127u ? b[(ns + i) * 4u + k] : SRC_DEF[i][k];
                }
            b += ns * 4u * (1u + nb);
            for (i = 0; i < NSTEP; i++)
                for (k = 0; k < P_N; k++)
                    c->lk[i][k] = i < nt && k < np ? b[i * np + k] : NO_LOCK;
            if (!rel)
                scene_offsets(c);
            if (np <= P_H1DEST && np > P_DECAY)   /* (before HIT 1 and 2) */
                scene_hits(c);
            if (np <= P_H3DEST)              /* (before HIT 3: a DEPTH all of the range) */
                scene_depths(c);
        }
    }
}

static int scene_store(uint32_t s)           /* scenes[s]'s object to the flash: 0 ok */
{
    uint32_t o = s / SC_PER_OBJ, j, i, k, at = 8, np = P_N;
#ifdef PLAT_HOST
    if (sim_oldfmt == 1u || sim_oldfmt == 2u)   /* (`oldscenes 1`, `2`: as the versions before RATE) */
        np = P_RATE;
    if (sim_oldfmt == 3u)                    /* (`oldscenes 3`: as the version before HIT 1 and 2) */
        np = P_H1DEST;
    if (sim_oldfmt == 4u)                    /* (`oldscenes 4`: as the version before LFO 3) */
        np = P_BPAL;
    if (sim_oldfmt == 6u)                    /* (`oldscenes 6`: as the version before HIT 3, the DEPTHs as they are) */
        np = P_H3DEST;
#endif
    sc_io[0] = (uint8_t)SC_MAGIC;
    sc_io[1] = (uint8_t)(SC_MAGIC >> 8);
    sc_io[2] = (uint8_t)(SC_MAGIC >> 16);
    sc_io[3] = (uint8_t)(SC_MAGIC >> 24);
    sc_io[4] = (uint8_t)np;
    sc_io[5] = SRC_N;
    sc_io[6] = NSTEP;
    sc_io[7] = 0x81u;                        /* (one more bank: layer B's; the locks offsets) */
#ifdef PLAT_HOST
    if (sim_oldfmt == 1u)                    /* (`oldscenes 1`: as an earlier version stored them, the locks values) */
        sc_io[7] = 1;
#endif
    for (j = 0; j < SC_PER_OBJ; j++) {
        const scene_t *c = &scenes[o * SC_PER_OBJ + j];
        sc_io[at++] = c->used;
        sc_io[at++] = (uint8_t)c->trig;
        sc_io[at++] = (uint8_t)(c->trig >> 8);
        sc_io[at++] = (uint8_t)c->bpm10;
        sc_io[at++] = (uint8_t)(c->bpm10 >> 8);
        for (i = 0; i < np; i++) {
            sc_io[at++] = c->pv[i];
#ifdef PLAT_HOST
            if (np <= P_H1DEST && i >= P_PUNCH && i <= P_DECAY)
                sc_io[at - 1u] = sim_oldhit[i - P_PUNCH];
#endif
        }
        for (i = 0; i < SRC_N; i++)
            for (k = 0; k < 4u; k++)
                sc_io[at++] = c->sv[i][k];
        for (i = 0; i < SRC_N; i++)
            for (k = 0; k < 4u; k++)
                sc_io[at++] = c->svb[i][k];
        for (i = 0; i < NSTEP; i++)
            for (k = 0; k < np; k++) {
                sc_io[at++] = c->lk[i][k];
#ifdef PLAT_HOST
                if (sim_oldfmt == 1u && lk_rel(k) && c->lk[i][k] != NO_LOCK)
                    sc_io[at - 1u] = (uint8_t)lk_over(k, base_of(c->pv, c->sv, c->svb, c->lk[i], k), c->lk[i][k]);
                if (np <= P_H1DEST && (int32_t)i == sim_oldlk[0] && (int32_t)k == sim_oldlk[1])
                    sc_io[at - 1u] = (uint8_t)(sim_oldfmt == 1u ? sim_oldlk[2] : sim_oldlk[2] + LK_ZERO);
#endif
            }
    }
    return plat_store_save(OBJ_SC0 + o, sc_io, at);
}

static uint32_t auto_loops;

static int scene_auto(void)                  /* the first step, AUTO on: the next stored scene, if it is time (its
                                              * number + 1; 0 none) */
{
    static const uint8_t LOOPS[6] = {0, 1, 2, 4, 8, 16};
    uint32_t i, n = 0, pick[NSCENE];
    if (!pv[P_AUTO] || ++auto_loops < LOOPS[pv[P_AUTO] % 6u])
        return 0;
    auto_loops = 0;
    for (i = 1; i < NSCENE; i++)             /* the stored ones after this one, in turn */
        if (scenes[(scn.cur + i) % NSCENE].used)
            pick[n++] = (scn.cur + i) % NSCENE;
    if (!n)
        return 0;
    return (int)(pv[P_ORDER] ? pick[rnd() % n] : pick[0]) + 1;
}

static char say_buf[16];
static void say_for(const char *m, uint32_t ms)   /* a word in the header, ms long */
{
    scn.msg = m;
    scn.msg_until = plat_ms() + ms;
}

static void say(const char *m) { say_for(m, 1200u); }   /* (a moment: long enough to read) */

static void scene_reset(void)                /* the scene back to the start, not stored (the tempo and AUTO stay, as
                                              * when a scene comes in: they follow the music) */
{
    uint16_t bpm = pat.bpm10;
    uint8_t au = pv[P_AUTO], ord = pv[P_ORDER];
    params_default();
    seq_clear();
    pat.bpm10 = bpm;
    pv[P_AUTO] = au;
    pv[P_ORDER] = ord;
    seq_set();
    scn.pending = 0;
    grow.on = 0;
    hit_stop();                              /* (the hits from before gone with it) */
}

static void draw_settings(void);
static scene_t sc_was;                       /* (SAVE's: the scene as it was, back if the flash would not take it) */

static void scene_copy(scene_t *d, const scene_t *s)
{
    const uint8_t *a = (const uint8_t *)s;
    uint8_t *b = (uint8_t *)d;
    uint32_t i;
    for (i = 0; i < sizeof *d; i++)
        b[i] = a[i];
}

static void scene_save(void)                 /* SAVE: what plays into this scene, on the flash */
{
    int ok;
    scene_copy(&sc_was, &scenes[scn.cur]);
    scene_take(&scenes[scn.cur]);
    ok = scene_store(scn.cur) == 0;
    if (!ok)                                 /* (not taken: as it was, still changed) */
        scene_copy(&scenes[scn.cur], &sc_was);
    scene_check();
    if (ok) {
        set.scene = (uint8_t)scn.cur;
        if (settings_put() == 0)
            set_dirty = 0;
        say_for("STORED", 600u);
        if (ui.page == PG_SET && ui.reset == 2u) {
            ui.reset = 3;
            lcd_sync();
            draw_settings();
        }
    } else {
        say("NOT STORED");
    }
}

static void reset_off(void)                  /* another scene picked or come in: SETTINGS' RESET (and its word) gone */
{
    if (!ui.reset)
        return;
    ui.reset = 0;
    if (ui.page == PG_SET) {
        lcd_sync();
        draw_settings();
    }
}

static void scene_go(uint32_t n)             /* scene n now (empty: what plays stays, under its number, its growth
                                              * too) */
{
    reset_off();
    scn.cur = n;
    scn.pending = 0;
    if (scenes[n].used) {
        scene_give(&scenes[n]);
        sq.l32_now = 1;                      /* (its RATE at once: it comes in on a first step) */
        grow.on = 0;
        hit_stop();                          /* (the old scene's hits gone: run fires the new one's) */
    }
    scene_check();
}

/* ----------------------------------------------------------------- palette --- */
/* 16 colours a palette; a byte's hue picks one (turned by HUE and CYCLE), its shade the brightness: up from black
 * to the colour, then on towards white (LIGHT: the more, the sooner). MASTER over all of it */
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
static uint64_t pal_key;                     /* what the last build was from (a change: build again) */
static uint32_t split_bp;                    /* B PALETTE as the picture is drawn: 0 the hues A's 16, else B's
                                              * palette + 1 (A 0..11, B 12..15) */
static float hue_acc;

static void palette_build(uint32_t hoff, uint32_t master, uint32_t flash, uint32_t bp)
{                                            /* flash 0..32: towards white; bp 0, A's palette over 16 hues, else B's
                                              * (B PALETTE): hues 0..11 A's (12 of its 16 colours), 12..15 B's (4 of
                                              * its): RB_SPLIT_HUE */
    const uint32_t *P = PALS[ev[P_PALETTE] % NPAL], *PB = bp ? PALS[(bp - 1u) % NPAL] : P;
    uint64_t key = hoff | (uint32_t)ev[P_PALETTE] << 4 | (uint32_t)ev[P_LIGHT] << 8 | (master >> 4) << 15 | flash << 24
                   | (uint64_t)bp << 32;
    uint32_t knee = 14u - ev[P_LIGHT] * 10u / 127u, s, h;   /* 14..4: the shade where the colour is reached (more
                                                            * LIGHT: whiter sooner) */
    if (key == pal_key)
        return;
    pal_key = key;
    for (h = 0; h < 16u; h++) {
        uint32_t c = !bp ? P[(h + hoff) & 15u] : (h < RB_SPLIT_A ? P : PB)[(RB_SPLIT_HUE[h] + hoff) & 15u];
        uint32_t cr = c >> 16 & 255u, cg = c >> 8 & 255u, cb = c & 255u;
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
            r += (255u - r) * flash >> 5;
            g += (255u - g) * flash >> 5;
            b += (255u - b) * flash >> 5;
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

static uint32_t fx_keys(void)
{
    uint32_t keys = plat_keys(), i, m = 0;
    for (i = 0; i < FX_N; i++)
        m |= (keys >> BK[i] & 1u) << i;
    return m;
}

static void ev_build(void)                   /* this frame's values: the held step's, or the playing step's, or the
                                              * base */
{
    int32_t s = show_step();
    uint32_t p;
    if (s >= 0 && !(seq.turned >> s & 1u) && plat_ms() - seq.press_ms[s] < GRAB_MS)
        s = -1;                              /* (maybe a tap: the picture goes on until it is a hold) */
    if (s < 0 && sq.playing)                 /* ROLL: the step it repeats (the steps go on under it) */
        s = fx_act >> FX_ROLL & 1u ? (int32_t)roll_step : seq.pass ? (int32_t)seq.step : -1;
    for (p = 0; p < P_N; p++)
        ev[p] = s < 0 ? pv[p] : (uint8_t)step_val((uint32_t)s, p);
    few_ev = 1;
    lfo_apply();
    few_ev = 0;
}

static uint32_t pic_t3, pics;                /* the last picture's time (thirds of a ms); pictures made */

/* The sources' list (SEL held): every source a picture, as the order goes (SRC_ORDER), TL_COLS a row over the
 * picture's place on the screen (not the camera's); each the stored one (src_thumbs.h), the layers' own sources as
 * drawn now */
#include "src_thumbs.h"
_Static_assert(THUMB_N == SRC_N, "src_thumbs.h: every source's picture (tools/src_thumbs.py)");
#define TL_W THUMB_W                         /* a picture, in a place TL_CW x TL_CH (its frame round it) */
#define TL_H THUMB_H
#define TL_CW 40u
#define TL_CH 22u
#define TL_Y 1u                              /* (the rows' top) */
#define TL_COLS 6u                           /* (sources a row) */
static uint8_t tl_live[2][TL_W * TL_H];      /* A's, B's source as drawn this frame (rb_peek: hues as drawn) */
static uint32_t tl_src[2] = {SRC_N, SRC_N};  /* which (SRC_N: none, B not drawn) */

static void make_frame(void)                 /* the next frame into frm[shown ^ 1], then shown */
{
    uint32_t k;
    float dt = frame_dt();
    rb_frame_t f;
    beat_read();
    ev_build();
    if (fx_act >> FX_ROLL & 1u) {           /* ROLL: its step's hits again each 1/8, 1/16, 1/32 (KEY EFFECTS;
                                              * stopped: the base's, at the tempo), the first at once */
        uint32_t n = (uint32_t)(seq.beat * (float)(2u << pv[P_KROLL]));
        if (n != roll_n) {
            roll_n = n;
            hit_fire(sq.playing ? roll_step : NSTEP, plat_ms());
        }
    }
    few_ev = 1;
    hit_apply();
    few_ev = 0;
    hue_acc += dt * ((float)ev[P_CYCLE] - 64.0f) * (6.0f / 64.0f);   /* up to 6 hues a second either way */
    while (hue_acc >= 16.0f)
        hue_acc -= 16.0f;
    while (hue_acc < 0.0f)
        hue_acc += 16.0f;
    {
        uint32_t fl = ev[P_FLASH] * 32u / 127u, fx = fx_act;   /* (FLASH, PUNCH: 0 but for a hit, an LFO) */
        if (fx >> FX_STROBE & 1u) {          /* (white the first half of each 1/4, 1/8, 1/16, whatever RATE;
                                              * stopped: at the tempo) */
            float b = seq.beat * (float)(1u << pv[P_KSTROBE]);
            if (b - fm_floorf(b) < 0.5f)
                fl = 32u;
        }
        master_used = set.no_master ? 4096u : plat_master();
        if (!(fx >> FX_FREEZE & 1u)) {       /* B PALETTE: B drawn, its colours shown (LIGHTEN, ADD, DIFF, KEY), a
                                              * palette not A's: the hues split (FREEZE: the picture's as it is) */
            uint32_t bp = ev[P_BPAL], sp = bp && ev[P_MIX] && ev[P_BLEND] <= BL_OVER
                                           && bp - 1u != ev[P_PALETTE] ? bp : 0u;
            if (!sp != !split_bp) {          /* the picture shown (fed back, on the screen) into the new layout */
                uint8_t *q = frm[shown];
                uint32_t i;
                for (i = 0; i < FB_N; i++)
                    q[i] = (uint8_t)((q[i] & 0xF0u) | (sp ? RB_SPLIT_OF_A[q[i] & 15u] : RB_SPLIT_HUE[q[i] & 15u]));
            }
            split_bp = sp;
        }
        palette_build((uint32_t)((int32_t)ev[P_HUE] + (int32_t)hue_acc) & 15u, fx >> FX_BLACK & 1u ? 0u : master_used,
                      fl, split_bp);
    }
    f.src = ev[P_SRC];
    f.frame = frame_no++;
    f.dt = dt * (float)ev[P_SPEED] * (1.0f / 64.0f);
    if (fx_act >> FX_RUSH & 1u)             /* RUSH: 2, 4, 8 times as fast; SMEAR: twice; REVERSE: backwards (the
                                              * picture's time only: not the beat's, the hues', the LFOs') */
        f.dt *= (float)(2u << pv[P_KRUSH]);
    if (fx_act >> FX_SMEAR & 1u)
        f.dt *= 2.0f;
    if (fx_act >> FX_REVERSE & 1u)
        f.dt = -f.dt;
    for (k = 0; k < 4u; k++)
        f.sp[k] = ev[P_S1 + k];
    f.fb_amt = ev[P_FB];
    f.fb_zoom = ev[P_ZOOM];
    f.fb_rot = ev[P_ROT];
    f.fb_hue = ev[P_TRAIL];
    f.mirror = f.mosaic = f.glitch = 0;      /* (the black keys': below) */
    f.ripple = ev[P_RIPPLE];
    f.tile = ev[P_TILE];
    f.edge = ev[P_EDGE];
    f.polar = ev[P_POLAR];
    f.punch = ev[P_PUNCH];
    f.src_b = ev[P_BSRC];
    for (k = 0; k < 4u; k++)
        f.sp_b[k] = ev[P_B1 + k];
    f.blend = ev[P_BLEND];
    f.mix = ev[P_MIX];
    f.floor = ev[P_FLOOR];
    f.angle = ev[P_ANGLE];
    f.spread = ev[P_SPREAD];
    f.band = ev[P_BAND];
    f.hue_b = ev[P_BHUE];
    f.split = split_bp != 0u;
    f.shake_x = f.shake_y = 0;
    if (fx_act >> FX_SHAKE & 1u) {          /* SHAKE: the picture somewhere else each 1/16 */
        uint32_t h = (uint32_t)(seq.beat * 4.0f) * 2654435761u;
        h ^= h >> 13;
        h *= 2246822519u;
        h ^= h >> 16;
        f.shake_x = (int8_t)(((int32_t)(h % 33u) - 16) * (int32_t)pv[P_KSHAKE] / 64);   /* (64: as far as
                                              * 16 across, 9 down; 127 twice that) */
        f.shake_y = (int8_t)(((int32_t)(h >> 8 & 15u) + (int32_t)(h >> 12 & 3u) - 9) * (int32_t)pv[P_KSHAKE] / 64);
    }
    if (fx_act >> FX_SMEAR & 1u) {          /* SMEAR: long trails, drawn in and round (and the picture faster);
                                              * KEY EFFECTS' SMEAR how much (64: trails 124, in 92, round 80) */
        uint32_t a = pv[P_KSMEAR], fb = 96u + a * 28u / 64u;
        f.fb_amt = (uint8_t)(fb > 126u ? 126u : fb);
        f.fb_zoom = (uint8_t)(64u + a * 28u / 64u);
        f.fb_rot = (uint8_t)(64u + a * 16u / 64u);
    }
    if (fx_act >> FX_MIRROR & 1u)           /* (KEY EFFECTS' MIRROR, MOSAIC, GLITCH: how) */
        f.mirror = (uint8_t)(pv[P_KMIRROR] + 1u);
    if (fx_act >> FX_MOSAIC & 1u)
        f.mosaic = pv[P_KMOSAIC];
    if (fx_act >> FX_GLITCH & 1u)
        f.glitch = pv[P_KGLITCH];
    if (fx_act >> FX_FREEZE & 1u)
        return;                              /* the picture held (the palette still moves) */
    rb_prepare(&f, frm[shown ^ 1u], frm[shown]);
    split(rb_gen, rb_units(), rb_round());
    if (ui.list) {                           /* (the list: each layer's source as drawn, small, in its place) */
        rb_peek(0u, tl_live[0], TL_W, TL_H);
        tl_src[0] = f.src;
        tl_src[1] = SRC_N;
    }
    if (rb_layer_b()) {
        split(rb_gen, rb_units(), rb_round());
        if (ui.list) {
            rb_peek(1u, tl_live[1], TL_W, TL_H);
            tl_src[1] = f.src_b;
        }
        split(rb_mix, FB_H, 15u);
    }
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
    uint8_t fresh;                           /* a picture made since the screen's last started */
    uint32_t band, left;                     /* the next band; bands of the picture still to send */
    uint32_t parts, ui_run;                  /* panel rows sent; in a row */
    uint32_t ui_dirty;
    uint32_t bands;
    uint32_t t_sec, b_sec, f_sec, c1_sec, c0_acc;
    uint32_t usb10, lcd10, c0, c1;           /* the last second: frame rates (tenths), the cores' load (%) */
    int32_t rnd, enc, bytes;                 /* smoothed: render and encode (us), the JPEG's size */
} scr;

/* --------------------------------------------------------------- the start --- */
/* The first bar at power on (16 steps of 1/16 at 120 BPM: two seconds): the picture of the scene the power found, and
 * the name under it, in blocks finer each step, down to their pixels; the white keys lit one by one. The screen's
 * alone (the camera gets the picture as it is). Whatever is touched ends it, and does what it always does */
#define IN_STEP_MS 125u
#define IN_STEPS 16u
#define IN_HOLD_MS 800u                      /* then the last, sharp, held: the name read */
static const uint8_t IN_BLK[IN_STEPS] = {40, 32, 26, 21, 17, 14, 11, 9, 7, 6, 5, 4, 3, 2, 2, 1};   /* the picture's
                                                                                               * pixels a block */
#include "name_art.h"                        /* NAME_ART: the name, bigger than FONT_L (tools/name_art.py) */
#define IN_NAME_Y 152u                       /* the name's canvas on the screen (under the picture: its middle the
                                              * panel's) */
#define IN_NAME_H 70u
#define IN_VER_H 20u                         /* a release's version under the name: the room it takes */
static struct {
    uint8_t on, step, drawn;                 /* running (from app_init: the boot's alone); its step; the name drawn
                                              * at (step + 1) */
    uint8_t hold;                            /* the bar played: its last step held */
    uint32_t t0;
} intro;

static uint32_t in_at(uint32_t v, uint32_t n, uint32_t k)   /* v's block (k a side, from n's middle): its middle */
{
    int32_t c = (int32_t)(n / 2u), d = (int32_t)v - c, kk = (int32_t)k;
    int32_t s = c + (d >= 0 ? d / kk : -((kk - 1 - d) / kk)) * kk + kk / 2;
    return s < 0 ? 0u : s >= (int32_t)n ? n - 1u : (uint32_t)s;
}

static void in_blocks(uint32_t k)            /* the canvas in blocks k a side from its middle: each its pixels' mean,
                                              * brighter the bigger (thin letters in a big block: still seen) */
{
    int32_t cx = 120, cy = (int32_t)cv_h / 2, kk = (int32_t)k, x0, y0, x, y;
    uint32_t gain = 256u + k * 24u;
    for (y0 = cy - (cy + kk - 1) / kk * kk; y0 < (int32_t)cv_h; y0 += kk)
        for (x0 = cx - (cx + kk - 1) / kk * kk; x0 < 240; x0 += kk) {
            int32_t ya = y0 < 0 ? 0 : y0, yb = y0 + kk > (int32_t)cv_h ? (int32_t)cv_h : y0 + kk;
            int32_t xa = x0 < 0 ? 0 : x0, xb = x0 + kk > 240 ? 240 : x0 + kk;
            uint32_t sr = 0, sg = 0, sb = 0, n = (uint32_t)((yb - ya) * (xb - xa)), r, g, b, c;
            for (y = ya; y < yb; y++)
                for (x = xa; x < xb; x++) {
                    c = swap16(cv_px[(uint32_t)y * 240u + (uint32_t)x]);
                    sr += c >> 11, sg += c >> 5 & 63u, sb += c & 31u;
                }
            r = sr * gain / (n * 256u), g = sg * gain / (n * 256u), b = sb * gain / (n * 256u);
            c = swap16((r > 31u ? 31u : r) << 11 | (g > 63u ? 63u : g) << 5 | (b > 31u ? 31u : b));
            for (y = ya; y < yb; y++)
                for (x = xa; x < xb; x++)
                    cv_px[(uint32_t)y * 240u + (uint32_t)x] = (uint16_t)c;
        }
}

static int ver_shown(void)                    /* a release's version (a build's own: DEV, not shown) */
{
    return !(APP_VERSION[0] == 'D' && APP_VERSION[1] == 'E' && APP_VERSION[2] == 'V' && !APP_VERSION[3]);
}

static void intro_name(void)                 /* the name, from one of the palette's colours across to the next, in
                                              * this step's blocks (as the picture's: 1.5 screen pixels each); a
                                              * release's version under it at the end */
{
    uint32_t k = IN_BLK[intro.step] * 3u / 2u, x, y, ver = (uint32_t)ver_shown();
    uint32_t x0 = (240u - NAME_ART_W) / 2u, y0 = (IN_NAME_H - NAME_ART_H - (ver ? IN_VER_H : 0u)) / 2u;
    uint32_t c0 = swap16(bpal[12u << 4]), c1 = swap16(bpal[12u << 4 | 1u]);
    cv_begin(240, IN_NAME_H, C_BLACK);
    for (x = 0; x < NAME_ART_W; x++) {
        uint32_t t = x * 256u / (NAME_ART_W - 1u), u = 256u - t;
        uint32_t r = ((c0 >> 11) * u + (c1 >> 11) * t) >> 8, g = ((c0 >> 5 & 63u) * u + (c1 >> 5 & 63u) * t) >> 8,
                 b = ((c0 & 31u) * u + (c1 & 31u) * t) >> 8;
        for (y = 0; y < NAME_ART_H; y++) {
            uint32_t a = (uint32_t)(NAME_ART[y][x >> 1] >> (x & 1u ? 0 : 4)) & 15u;
            if (a)
                cv_px[(y0 + y) * 240u + x0 + x] = swap16((uint16_t)((r * a / 15u) << 11 | (g * a / 15u) << 5
                                                                    | (b * a / 15u)));
        }
    }
    if (k > 1u)
        in_blocks(k);
    if (IN_BLK[intro.step] <= 2u && ver) {
        int32_t w = text_w(&FONT_XS, APP_VERSION);
        cv_text((240 - w) / 2, (int32_t)(y0 + NAME_ART_H + 5u), &FONT_XS, APP_VERSION, C_GRAY);
    }
    cv_blit(0, IN_NAME_Y);
}

static void intro_end(void)
{
    intro.on = 0;
    sq.start = 1;                            /* (playing from here on, never stopped) */
    sq.playing = 1;
    scr.ui_dirty |= UI_ALL;
}

static void intro_run(void)                  /* each pass: the step from the clock; the bar played, its last held;
                                              * then the panel */
{
    uint32_t ms = plat_ms() - intro.t0, s = ms / IN_STEP_MS;
    if (ms >= IN_STEPS * IN_STEP_MS + IN_HOLD_MS)
        intro_end();
    else {
        intro.hold = s >= IN_STEPS;
        intro.step = (uint8_t)(intro.hold ? IN_STEPS - 1u : s);
    }
}

#define SET_DIM 88u                          /* SETTINGS: the picture behind its words, this much of 256 as bright */
static uint16_t dpal[256];                   /* (and half as coloured) */
static void dim_palette(void)
{
    uint32_t i;
    for (i = 0; i < 256u; i++) {
        uint32_t c = (uint32_t)(bpal[i] >> 8 | (bpal[i] & 0xFFu) << 8), r = (c >> 11) << 3, g = (c >> 5 & 63u) << 2,
                 b = (c & 31u) << 3, y = (r * 77u + g * 150u + b * 29u) >> 8;
        r = (r + y) * SET_DIM >> 9, g = (g + y) * SET_DIM >> 9, b = (b + y) * SET_DIM >> 9;
        dpal[i] = swap16((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3));
    }
}

static void settings_text(void);
static void rates_text(void);

static void list_band(uint32_t b, uint16_t *out, const uint16_t *pl)   /* band b of the sources' list -> out */
{
    uint32_t cur[2], ly, y, c, x;
    uint16_t fc[2];
    const uint8_t *hm = rb_hue_map(ui.grab);  /* (the stored pictures: as the grabbed layer's hues go) */
    cur[0] = shown_val(P_SRC);               /* (framed: what ALGORITHM moves, the held step's or the base) */
    cur[1] = shown_val(P_BSRC);
    for (ly = 0; ly < 2u; ly++)              /* (the grabbed one orange; the other white, B dark when not drawn) */
        fc[ly] = swap16(ly == ui.grab ? C_AMB : ly && !shown_val(P_MIX) ? C_DIM : C_WHITE);   /* (as the
                                              * palette's: byte-swapped) */
    for (y = 0; y < BAND; y++) {
        uint16_t *o = out + y * 240u;
        uint32_t sy = b * BAND + y, r = (sy - TL_Y) / TL_CH, ty = (sy - TL_Y) % TL_CH;
        for (x = 0; x < 240u; x++)
            o[x] = 0;
        if (sy < TL_Y || r * TL_COLS >= SRC_N)
            continue;
        for (c = 0; c < TL_COLS && r * TL_COLS + c < SRC_N; c++) {
            uint16_t *oc = o + c * TL_CW;
            uint32_t s = SRC_ORDER[r * TL_COLS + c], fl = cur[ui.grab] == s ? ui.grab : cur[ui.grab ^ 1u] == s
                                                                                      ? ui.grab ^ 1u : 2u;
            const uint8_t *px;
            if (ty == 0u || ty == TL_CH - 1u) {   /* (the frame's top and foot) */
                if (fl < 2u)
                    for (x = 0; x < TL_CW; x++)
                        oc[x] = fc[fl];
                continue;
            }
            if (fl < 2u)
                oc[0] = oc[TL_CW - 1u] = fc[fl];
            if (ty - 1u >= TL_H)
                continue;
            if (tl_src[ui.grab] == s || tl_src[ui.grab ^ 1u] == s) {   /* (a layer's own: as drawn, its hues so) */
                px = tl_live[tl_src[ui.grab] == s ? ui.grab : ui.grab ^ 1u] + (ty - 1u) * TL_W;
                for (x = 0; x < TL_W; x++)
                    oc[1u + x] = pl[px[x]];
            } else {
                px = SRC_THUMB[s] + (ty - 1u) * TL_W;
                for (x = 0; x < TL_W; x++)
                    oc[1u + x] = pl[(px[x] & 0xF0u) | hm[px[x] & 15u]];
            }
        }
    }
}

static void pic_band(uint32_t b)             /* band b of frm[shown], scaled, to the screen (SETTINGS: darker, its
                                              * words over it; the rates on: over the top band). The screen's
                                              * alone: the camera gets frm[] as drawn */
{
    const uint8_t *src = frm[shown] + b * 30u * FB_W;
    const uint16_t *pl = bpal;
    uint16_t *out = band_px;
    uint32_t r, x, set_pg = ui.page == PG_SET, rates = b == 0u && (set.show_fps || set.show_load);
    if (set_pg) {
        dim_palette();
        pl = dpal;
    }
    if (set_pg || rates) {
        cv_begin(240, BAND, C_BLACK);
        out = cv_px;
    }
    if (intro.on && IN_BLK[intro.step] > 1u) {   /* the start: each pixel its block's middle's */
        static uint8_t col[FB_W];
        uint32_t k = IN_BLK[intro.step];
        for (x = 0; x < FB_W; x++)
            col[x] = (uint8_t)in_at(x, FB_W, k);
        for (r = 0; r < 30u; r += 2u) {
            uint16_t *o0 = out + (r / 2u * 3u) * 240u, *o1 = o0 + 240u, *o2 = o1 + 240u;
            const uint8_t *s0 = frm[shown] + in_at(b * 30u + r, FB_H, k) * FB_W;
            const uint8_t *s1 = frm[shown] + in_at(b * 30u + r + 1u, FB_H, k) * FB_W;
            for (x = 0; x < FB_W; x += 2u) {
                uint16_t a = pl[s0[col[x]]], c = pl[s0[col[x + 1u]]], d = pl[s1[col[x]]], e = pl[s1[col[x + 1u]]];
                uint32_t ox = x / 2u * 3u;
                o0[ox] = o0[ox + 1u] = o1[ox] = o1[ox + 1u] = a;
                o0[ox + 2u] = o1[ox + 2u] = c;
                o2[ox] = o2[ox + 1u] = d;
                o2[ox + 2u] = e;
            }
        }
        src = 0;
    }
    if (src && ui.list) {                    /* the sources' list in its place */
        list_band(b, out, pl);
        src = 0;
    }
    for (r = 0; src && r < 30u; r += 2u) {
        uint16_t *o0 = out + (r / 2u * 3u) * 240u, *o1 = o0 + 240u, *o2 = o1 + 240u;
        const uint8_t *s0 = src + r * FB_W, *s1 = s0 + FB_W;
        for (x = 0; x < FB_W; x += 2u) {     /* 2 pixels -> 3, 2 rows -> 3 */
            uint16_t a = pl[s0[x]], c = pl[s0[x + 1u]], d = pl[s1[x]], e = pl[s1[x + 1u]];
            uint32_t ox = x / 2u * 3u;
            o0[ox] = o0[ox + 1u] = o1[ox] = o1[ox + 1u] = a;
            o0[ox + 2u] = o1[ox + 2u] = c;
            o2[ox] = o2[ox + 1u] = d;
            o2[ox + 2u] = e;
        }
    }
    if (set_pg || rates) {
        cv_oy = -(int32_t)(b * BAND);
        if (set_pg)
            settings_text();
        if (rates)
            rates_text();
        cv_oy = 0;
        cv_blit(0, b * BAND);
    } else
        lcd_blit(0, b * BAND, 240, BAND, band_px);
}

static void ui_draw(uint32_t part);

static int lcd_free(void);
#ifdef PLAT_HOST
static struct {
    uint32_t lcd_ms, lcd_until;              /* `slowlcd MS`: the screen busy this long after each part */
    uint8_t nocam;                           /* `cam 0`: no app has the camera open */
} sim;
static void sim_sent(void) { sim.lcd_until = plat_ms() + sim.lcd_ms; }
#else
#define sim_sent() ((void)0)
#endif

static void scr_feed(void)                   /* one part to the screen, if it has taken the last: the rest of the
                                              * picture, else a panel row that changed, else a new picture's first band */
{
    uint32_t p;
    if (!lcd_free())
        return;
    if (!scr.left && scr.fresh && (intro.on || !(scr.ui_dirty & UI_ALL) || scr.ui_run >= 3u)) {
        scr.fresh = 0;
        scr.left = 3u;
        scr.band = 0;
        scr.ui_run = 0;
    }
    if (scr.left) {
        scr.left--;
        pic_band(scr.band++);
        scr.bands++;
        sim_sent();
        return;
    }
    if (intro.on) {                          /* the start: the name, not the panel */
        if (pics && intro.drawn != intro.step + 1u) {
            intro.drawn = (uint8_t)(intro.step + 1u);
            intro_name();
            sim_sent();
        }
        return;
    }
    for (p = 1u; p <= UI_KNOBS; p <<= 1)
        if (scr.ui_dirty & p) {
            scr.ui_dirty &= ~p;
            ui_draw(p);
            scr.parts++;
            scr.ui_run++;                    /* (three in a row: the next picture before more) */
            sim_sent();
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

/* the console (development): lines kept until it takes them (the host prints them at once; the browser's emulator has
 * nowhere to print, and its stdout takes nothing: a printf there never returns) */
#ifndef PLAT_HOST
static char out_buf[2048];
static uint32_t out_w, out_r;
#endif
static void out_line(const char *s)
{
#ifdef PLAT_WEB
    (void)s;
#elif defined(PLAT_HOST)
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
static uint32_t shown_val(uint32_t p)        /* the panel's value: the held step's, or the base */
{
    int32_t s = show_step();
    return s < 0 || p >= P_N ? pv[p] : step_val((uint32_t)s, p);
}

static const char *pname(uint32_t p)         /* a knob's name: the (shown) source's own for P_S1..P_S4, B's */
{
    if (p >= P_S1 && p <= P_S4)
        return SRC_KNOB[shown_val(P_SRC)][p - P_S1];
    if (p >= P_B1 && p <= P_B4)
        return SRC_KNOB[shown_val(P_BSRC)][p - P_B1];
    return PDEF[p].name;
}

static void put_pname(char **q, uint32_t p)  /* the name, the sources' knobs marked with their layer */
{
    if (p >= P_S1 && p <= P_S4)
        put_str(q, LAYER_A);
    if (p >= P_B1 && p <= P_B4)
        put_str(q, LAYER_B);
    put_str(q, pname(p));
}

static void pvalue(char *t, uint32_t p)
{
    char *q = t;
    uint32_t v = shown_val(p);
    const rb_steps_t *st = steps_at(p, show_step());
    if (PDEF[p].kind == PK_TEMPO)
        put_tenths(&q, pat.bpm10);
    else if (PDEF[p].kind == PK_DEST)
        if (v) {
            if (hit_of(v - 1u)) {            /* (an LFO on a HIT's knob: which HIT) */
                put_str(&q, "H");
                put_uint(&q, hit_of(v - 1u));
                put_str(&q, " ");
            }
            put_pname(&q, v - 1u);
        } else
            put_str(&q, "OFF");
    else if (PDEF[p].kind == PK_ENUM)
        put_str(&q, PDEF[p].names[v]);
    else if (depth_target(p) != P_NONE)
        put_int(&q, depth_of(shown_val(depth_target(p)), v));
    else if (PDEF[p].kind == PK_CENTER)
        put_int(&q, (int32_t)v - 64);
    else if (st && st->name)                 /* (a source's knob counting a few steps: its name, its count) */
        put_str(&q, st->name[v * st->n / 128u]);
    else if (st)
        put_uint(&q, st->first + v * st->n / 128u);
    else
        put_int(&q, (int32_t)v + PDEF[p].show);
    *q = 0;
}

static uint32_t pbar_at(uint32_t p, uint32_t v)   /* value v's bar, 0..52 px */
{
    uint32_t t = depth_target(p) != P_NONE ? shown_val(depth_target(p)) : 0u;
    const rb_steps_t *st = steps_at(p, show_step());
    if (st)                                  /* (a few steps: even) */
        return v * st->n / 128u * 52u / (st->n - 1u);
    if (few_n_t(t) && depth_lim(t) > 0)      /* (a DEPTH counting few values (its TARGET's, shown): as far as all) */
        return (uint32_t)(depth_of(t, v) + depth_lim(t)) * 52u / (uint32_t)(2 * depth_lim(t));
    return named_pos(p, v) * 52u / PDEF[p].max;   /* (a source: its place in the knob's order) */
}

static uint32_t pbar(uint32_t p)             /* the value's bar, 0..52 px */
{
    if (PDEF[p].kind == PK_TEMPO)
        return (uint32_t)clamp((int32_t)pat.bpm10 - 400, 0, 2000) * 52u / 2000u;   /* (a clock's: past the ends) */
    return pbar_at(p, shown_val(p));
}

/* A layer's letter boxed, set apart from the name after it: in the header, and wherever a name is layer B's
 * (LAYER_B at its start: put_pname, B's own names); the box the text's colour, the letter cut out of it (dim:
 * framed). In the knobs' font (FONT_S) and the small one (FONT_XS) */
#define BADGE_PAD 2
#define BADGE_GAP 2                          /* (the box to its name) */
static const felucca_font_t *badge_font(const felucca_font_t *f) { return f == &FONT_S ? &FONT_XS : &FONT_T; }

static int32_t badge_w(const felucca_font_t *f, const char *l)
{
    return (int32_t)text_w(badge_font(f), l) + 2 * BADGE_PAD;
}

/* by f's text at y; its end */
static int32_t badge_box(int32_t x, int32_t y, const felucca_font_t *f, const char *l, uint16_t c, int framed)
{
    int big = f == &FONT_S;
    int32_t w = badge_w(f, l), by = y + (big ? 1 : 2), bh = big ? 12 : 10;   /* (its foot on the text's) */
    if (framed) {
        cv_rect(x, by, w, 1, c);
        cv_rect(x, by + bh - 1, w, 1, c);
        cv_rect(x, by, 1, bh, c);
        cv_rect(x + w - 1, by, 1, bh, c);
    } else
        cv_rect(x, by, w, bh, c);
    cv_text(x + BADGE_PAD, y + (big ? 0 : 1), badge_font(f), l, framed ? c : C_BLACK);
    return x + w;
}

static int32_t badge_draw(int32_t x, int32_t y, const felucca_font_t *f, const char *l, uint16_t c)   /* (dim:
                                                                                                     * framed) */
{
    return badge_box(x, y, f, l, c, c == C_DIM);
}

/* cv_text, a LAYER_B or LAYER_A at the start boxed */
static int32_t lb_text(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    if (s[0] == LAYER_B[0] || s[0] == LAYER_A[0]) {
        x = badge_draw(x, y, f, s[0] == LAYER_B[0] ? "B" : "A", c) + BADGE_GAP;
        s++;
    }
    return cv_text(x, y, f, s, c);
}

static int32_t lb_w(const felucca_font_t *f, const char *s)
{
    return s[0] == LAYER_B[0] || s[0] == LAYER_A[0]
               ? badge_w(f, s[0] == LAYER_B[0] ? "B" : "A") + BADGE_GAP + (int32_t)text_w(f, s + 1)
               : (int32_t)text_w(f, s);
}

/* KEY EFFECTS: the black keys as they lie on the keyboard (3 2 3 2 1, over the steps: a white key 15 dots), each a
 * tall box, its effect's name in it upwards; held: filled orange; the one pressed last framed white, its setting in
 * one line under them (K1) */
#define KEYB_Y 14                            /* the boxes: from, how high, how wide */
#define KEYB_H 41                            /* (REVERSE, the longest: 35) */
#define KEYB_W 14
_Static_assert(KEYB_Y + KEYB_H + KEYB_W <= 69, "room under them to write a name in, before it is turned");
static void key_box(uint32_t i, uint16_t bg, uint16_t c, int frame)
{
    static const uint8_t AT[FX_N] = {1, 2, 3, 5, 6, 8, 9, 10, 12, 13, 15};   /* white keys to its left */
    int32_t x0 = (int32_t)AT[i] * 15 - KEYB_W / 2 + 1, y0 = KEYB_Y + KEYB_H, x, y;
    cv_rect(0, y0, KEYB_H, KEYB_W, frame ? C_WHITE : bg);   /* lying, in the rows under them; then turned up */
    if (frame)
        cv_rect(1, y0 + 1, KEYB_H - 2, KEYB_W - 2, bg);
    cv_text(3, y0 + 1, &FONT_T, FX_NAME[i], c);
    for (y = 0; y < KEYB_W; y++)
        for (x = 0; x < KEYB_H; x++)
            cv_px[(y0 - 1 - x) * 240 + x0 + y] = cv_px[(y0 + y) * 240 + x];
    cv_rect(0, y0, KEYB_H, KEYB_W, C_BLACK);
}

static void draw_keys(void)
{
    uint32_t i, p = KEY_P[fx_sel];
    char t[24], *q;
    for (i = 0; i < FX_N; i++) {             /* (held: lit; kept on: orange) */
        int on = (fx_act >> i & 1u) != 0;
        key_box(i, !on ? C_LINE : fx_latch >> i & 1u ? C_AMB : C_HI, on ? C_BLACK : i == fx_sel ? C_WHITE : C_GRAY,
                i == fx_sel && !on);
    }
    q = t;                                   /* (the same foot: FONT_T two lower than FONT_XS) */
    put_str(&q, FX_NAME[fx_sel]);
    *q = 0;
    i = (uint32_t)cv_text(4, 56, &FONT_T, t, C_GRAY) + 5u;
    if (p == P_NONE) {
        cv_text((int32_t)i, 54, &FONT_XS, "-", C_DIM);
        return;
    }
    pvalue(t, p);
    cv_text((int32_t)i, 54, &FONT_XS, t, C_WHITE);
    cv_rect(4, 67, 52, 2, C_LINE);
    cv_rect(4, 67, (int32_t)pbar(p), 2, C_HI);
}

/* ZOOM, ROTATE, TRAIL HUE act on the feedback only: as bright as it is, 0..FB_LIT (FEEDBACK 0: darkest; FB_LIT and
 * over, trails plain to see: as the rest). Lit all the same where something raises it: a lock on another step (no step
 * held), an LFO's or a HIT's TARGET */
#define FB_LIT 64u
static uint32_t fb_level(uint32_t p)
{
    uint32_t i, s, v;
    int32_t st = show_step();
    if (p != P_ZOOM && p != P_ROT && p != P_TRAIL)
        return FB_LIT;
    v = shown_val(P_FB);
    if (v >= FB_LIT)
        return FB_LIT;
    for (i = 0; i < NLFO; i++)
        if (pv[LFO_P[i]] == P_FB + 1u)
            return FB_LIT;
    for (s = 0; s < NSTEP; s++) {
        if (st >= 0 && s != (uint32_t)st)
            continue;
        if (st < 0 && pat.lk[s][P_FB] != NO_LOCK && step_val(s, P_FB) > v)
            return FB_LIT;
        for (i = 0; i < NHIT; i++)
            if (step_val(s, HIT_P[i]) == P_FB + 1u)
                return FB_LIT;
    }
    return v;
}

static uint16_t fb_dim(uint16_t c, uint32_t l)   /* colour c at level l (fb_level): from just over the rules' (C_LINE)
                                                 * at 0 to itself at FB_LIT, evenly */
{
    uint32_t r0 = (uint32_t)(C_LINE >> 11), g0 = (uint32_t)(C_LINE >> 5 & 63u), b0 = (uint32_t)(C_LINE & 31u);
    uint32_t r1 = (uint32_t)(C_DIM >> 11), g1 = (uint32_t)(C_DIM >> 5 & 63u), b1 = (uint32_t)(C_DIM & 31u);
    uint32_t r = (uint32_t)(c >> 11), g = (uint32_t)(c >> 5 & 63u), b = (uint32_t)(c & 31u);
    if (l >= FB_LIT)
        return c;
    r0 += (r1 - r0) / 4u;                    /* (the floor: a quarter of the way to C_DIM) */
    g0 += (g1 - g0) / 4u;
    b0 += (b1 - b0) / 4u;
    r = (r0 * (FB_LIT - l) + r * l) / FB_LIT;
    g = (g0 * (FB_LIT - l) + g * l) / FB_LIT;
    b = (b0 * (FB_LIT - l) + b * l) / FB_LIT;
    return (uint16_t)(r << 11 | g << 5 | b);
}

/* An LFO's or a HIT's SHAPE drawn in its bar's place: the motion itself (lfo_wave, hit_env), two cycles (RANDOM
 * seven, DRIFT four), a hit from its step on; upside down when its DEPTH is under 0. Its middle (a hit's rest) a dim line */
#define CURVE_Y 56
#define CURVE_H 9
static uint32_t shape_of(uint32_t p)         /* p an LFO's SHAPE: 1; a HIT's: 2; else 0 */
{
    uint32_t i;
    for (i = 0; i < NLFO; i++)
        if (p == LFO_P[i] + 2u)
            return 1u;
    for (i = 0; i < NHIT; i++)
        if (p == HIT_P[i] + 2u)
            return 2u;
    return 0;
}

static void draw_curve(int32_t x0, uint32_t p, uint16_t c)
{
    uint32_t kind = shape_of(p), sh = shown_val(p), n = kind != 1u || sh < 4u ? 2u : sh == 4u ? 7u : 4u;
    int flip = depth_of(shown_val(p - 2u), shown_val(p + 1u)) < 0;
    int32_t x, y, prev = -1, mid = kind == 1u ? CURVE_Y + CURVE_H / 2 : flip ? CURVE_Y : CURVE_Y + CURVE_H - 1;
    cv_rect(x0, mid, 52, 1, C_LINE);
    for (x = 0; x < 52; x++) {
        float v;
        if (kind == 1u) {                    /* -1..1 */
            float ph = (float)x * (float)n * (1.0f / 52.0f);
            int32_t cyc = (int32_t)ph;
            v = 0.5f + 0.5f * lfo_wave(sh, cyc, ph - (float)cyc, 151u);   /* (a seed whose values spread) */
        } else                               /* (from 3 px on) */
            v = x < 3 ? 0.0f : hit_env(sh, 64u, (float)(x - 3) * 15.3f);   /* (DROP: its pace a fifth of the bar) */
        if (flip)
            v = 1.0f - v;
        y = CURVE_Y + CURVE_H - 1 - (int32_t)(v * (float)(CURVE_H - 1) + 0.5f);
        if (prev < 0)
            prev = y;
        cv_rect(x0 + x, y < prev ? y : prev, 1, (y < prev ? prev - y : y - prev) + 1, c);
        prev = y;
    }
}

/* the rule over the knobs (as HYP-1's, PaperLagoon's): at its left what the page needs saying (LAYER: B not drawn),
 * at its right the page's name, then a short bar for each stop on SELECT's road, this one lit, the page's other rows
 * a little brighter */
static void draw_rule(void)
{
    const char *ctx = 0, *name = ui.page == PG_FX && ui.row == KEY_ROW ? "KEY EFFECTS" : PAGE_NAME[ui.page];
    char nb[12];
    if (ui.page == PG_LFO || ui.page == PG_ENV || ui.page == PG_SRC) {   /* (which one: LFO 1 .. 3, HIT 1, 2,
                                              * SOURCE A, B) */
        char *q = nb;
        put_str(&q, name);
        put_str(&q, " ");
        if (ui.page == PG_SRC)
            put_str(&q, ui.row ? "B" : "A");
        else
            put_uint(&q, ui.row + 1u);
        *q = 0;
        name = nb;
    }
    int32_t xd = 231 - (int32_t)NWALK * 5, xt = xd - 6 - (int32_t)text_w(&FONT_XS, name), xs = 0, i;
    uint32_t w = walk_at();
    if (ui.page == PG_LAYER || ((ui.page == PG_COLOR || ui.page == PG_SRC) && ui.row == 1u))   /* (B's: not
                                              * drawn, and why) */
        ctx = !shown_val(P_MIX) ? LAYER_B "MIX 0" : 0;
    if (ctx)
        xs = lb_text(6, 0, &FONT_XS, ctx, C_GRAY) + 6;
    if (xt - 6 > xs)
        cv_rect(xs, 5, xt - 6 - xs, 1, C_LINE);
    cv_text(xt, 0, &FONT_XS, name, C_HI);
    for (i = 0; i < (int32_t)NWALK; i++) {
        int cur = (uint32_t)i == w, page = WALK[i][0] == ui.page;
        cv_rect(xd + i * 5, cur ? 2 : 3, 3, cur ? 7 : 5, cur ? C_HI : page ? C_GRAY : C_LINE);
    }
    cv_rect(xd + (int32_t)NWALK * 5, 5, 240 - xd - (int32_t)NWALK * 5, 1, C_LINE);
}

/* The header's layers: A (the main source) and B, each its letter and its source's name; the ones what is touched
 * acts on lit and underlined (one line under both: the picture they make together); B's MIX a thin bar under it,
 * dark when B is not drawn */
#define LY_A 1u
#define LY_B 2u
static uint32_t layers_of(uint32_t p)        /* the layers a parameter acts on (0: neither, the sequence's) */
{
    if (p == P_SRC || (p >= P_S1 && p <= P_S4))
        return LY_A;
    if (p == P_BSRC || (p >= P_B1 && p <= P_B4) || p == P_BLEND || p == P_MIX || p == P_FLOOR || p == P_ANGLE
        || p == P_SPREAD || p == P_BAND || p == P_BHUE || p == P_BPAL)
        return LY_B;
    return PDEF[p].lock && p != P_CHANCE ? LY_A | LY_B : 0u;
}

static uint32_t layers_lit(void)             /* a knob just turned: its layers; else the page's */
{
    uint32_t pg = ui.page;
    if (ui.touch && plat_ms() - ui.touch_ms < LANE_MS && layers_of(ui.touch - 1u))
        return layers_of(ui.touch - 1u);
    return pg == PG_SRC ? (ui.grab ? LY_B : LY_A) : pg == PG_LAYER || (pg == PG_COLOR && ui.row == 1u) ? LY_B
         : pg == PG_HOME || pg == PG_FX || pg == PG_COLOR || pg == PG_ENV ? LY_A | LY_B : 0u;
}

static void touched(uint32_t p)
{
    ui.touch = p + 1u;
    ui.touch_ms = plat_ms();
}

static uint32_t head_layers(uint32_t *a, uint32_t *b, uint32_t *q)   /* what the strip shows: the sources, B's MIX
                                                                      * in eighths (0: not drawn); the lit ones */
{
    int32_t st = show_step();
    uint32_t m = st >= 0 ? shown_val(P_MIX) : ev[P_MIX];
    *a = st >= 0 ? shown_val(P_SRC) : ev[P_SRC];
    *b = st >= 0 ? shown_val(P_BSRC) : ev[P_BSRC];
    *q = m ? 1u + m * 7u / 127u : 0u;
    return layers_lit();
}

#define HEAD_TY 1                            /* (the header's text: its foot a pixel over the lines under it) */
#define LAYER_GAP 6                          /* (A's name to B's box) */

static int32_t name_w(const char *nm, uint32_t n)   /* the first n letters' width (0: none, nor the gap before) */
{
    char t[16];
    uint32_t j;
    for (j = 0; nm[j] && j < n && j < sizeof t - 1u; j++)
        t[j] = nm[j];
    t[j] = 0;
    return j ? BADGE_GAP + (int32_t)text_w(&FONT_XS, t) : 0;
}

static uint64_t head_drawn = ~0ull;          /* what the header last drew (head_key) */
_Static_assert(SRC_N + 1u < 64u && NSCENE <= 16u, "head_key: a source in 6 bits, a scene in 4");
static uint64_t head_key(void)                /* what the header shows that may change by itself: the strip; the
                                              * scenes, stored, picked (blinking), changed */
{
    uint32_t a, b, q, lit = head_layers(&a, &b, &q), i, used = 0;
    for (i = 0; i < NSCENE; i++)
        used |= (uint32_t)scenes[i].used << i;
    return (uint64_t)(lit | a << 2 | b << 8 | q << 14 | (uint32_t)(show_step() >= 0) << 18 | scn.cur << 19
                      | scn.next << 23 | scn.pending << 27 | (scn.pending && (plat_ms() / 200u & 1u)) << 28
                      | scn.changed << 29 | (pv[P_AUTO] != 0) << 30)
           | (uint64_t)used << 32 | (uint64_t)ui.grab << 40;
}

static void ui_draw(uint32_t part)
{
    char t[96], *p = t;
    if (part == UI_HEAD) {                   /* y 135..152: the layers (a held step: its number, its sources), then
                                              * the effects held (white: the layers' names shorter
                                              * for them); the scenes; at the right a word (first: the rest keeps
                                              * left of it, the layers' names shorter, SCENE gone, the numbers) */
        int32_t st = show_step(), x = 4, cx[2], ce[2], xr = 240, xl;
        uint32_t a, b, q, lit = head_layers(&a, &b, &q), ly, lim[2];
        const char *nm[2];
        char r[96], *pr = r;
        head_drawn = head_key();
        cv_begin(240, 18, C_BLACK);
        if (scn.msg)
            put_str(&pr, scn.msg);
        *pr = 0;
        if (r[0]) {
            xr = 236 - (int32_t)text_w(&FONT_XS, r);
            cv_text(xr, HEAD_TY, &FONT_XS, r, C_WHITE);
            xr -= 6;
        }
        xl = xr < 116 ? xr : 116;
        if (st >= 0) {                       /* a step held: its number, framed as its key (and how many more) */
            uint32_t n = 0, i;
            int32_t w;
            for (i = 0; i < NSTEP; i++)
                n += seq.held >> i & 1u;
            put_uint(&p, (uint32_t)st + 1u);
            *p = 0;
            w = (int32_t)text_w(&FONT_XS, t) + 7;   /* (framed white, as the held keys in the steps' row) */
            cv_rect(2, 0, w, 1, C_WHITE);
            cv_rect(2, 16, w, 1, C_WHITE);
            cv_rect(2, 0, 1, 17, C_WHITE);
            cv_rect(1 + w, 0, 1, 17, C_WHITE);
            x = cv_text(6, HEAD_TY, &FONT_XS, t, C_WHITE) + 5;
            if (n > 1u) {
                p = t;
                put_str(&p, "+");
                put_uint(&p, n - 1u);
                *p = 0;
                x = cv_text(x, HEAD_TY, &FONT_XS, t, C_WHITE) + 2;
            }
            x += 5;
        }
        if (fx_act) {                        /* the effects on, ending where the scenes begin; too many: the first
                                              * ones and +n (room left for the layers' letters) */
            uint32_t i, n = 0, k, fl[FX_N];
            int32_t room = xl - x - badge_w(&FONT_XS, "A") - badge_w(&FONT_XS, "B") - LAYER_GAP - 8, w = 0, ex;
            for (i = 0; i < FX_N; i++)
                if (fx_act >> i & 1u)
                    fl[n++] = i;
            for (k = n;; k--) {              /* k names, the rest as +n */
                w = 0;
                for (i = 0; i < k; i++)
                    w += (int32_t)text_w(&FONT_XS, FX_NAME[fl[i]]) + (i ? 5 : 0);
                if (k < n) {
                    p = t;
                    put_str(&p, "+");
                    put_uint(&p, n - k);
                    *p = 0;
                    w += (int32_t)text_w(&FONT_XS, t) + (k ? 5 : 0);
                }
                if (w <= room || !k)
                    break;
            }
            ex = xl - w;
            for (i = 0; i < k; i++)          /* (the ones kept on: orange) */
                ex = cv_text(ex, HEAD_TY, &FONT_XS, FX_NAME[fl[i]], fx_latch >> fl[i] & 1u ? C_AMB : C_WHITE) + 5;
            if (k < n)
                cv_text(ex, HEAD_TY, &FONT_XS, t, C_WHITE);
            xl -= w + 8;
        }
        nm[0] = SRC_NAME[a];                 /* the names whole; else a letter off the wider one at a time, to two
                                              * letters each; then the letters alone */
        nm[1] = SRC_NAME[b];
        for (ly = 0; ly < 2u; ly++)
            for (lim[ly] = 0; nm[ly][lim[ly]]; lim[ly]++)
                ;
        for (;;) {
            int32_t w0 = name_w(nm[0], lim[0]), w1 = name_w(nm[1], lim[1]);
            if (x + badge_w(&FONT_XS, "A") + badge_w(&FONT_XS, "B") + LAYER_GAP + w0 + w1 <= xl || (!lim[0] && !lim[1]))
                break;
            if (lim[0] <= 2u && lim[1] <= 2u)
                lim[0] = lim[1] = 0;
            else if (lim[1] > 2u && (lim[0] <= 2u || w1 > w0))
                lim[1]--;
            else
                lim[0]--;
        }
        for (ly = 0; ly < 2u; ly++) {        /* its letter in a box (filled; B not drawn: framed), then its name */
            uint32_t j, hl = lit >> ly & 1u;
            uint16_t c = ly && !q ? C_DIM : st >= 0 ? C_HI : hl ? C_WHITE : C_GRAY;
            cx[ly] = x;
            x = badge_box(x, HEAD_TY, &FONT_XS, ly ? "B" : "A", ly == ui.grab ? C_AMB : c, ly && !q);   /* (the
                                              * grabbed one's orange; B not drawn: framed) */
            if (lim[ly]) {
                p = t;
                for (j = 0; nm[ly][j] && j < lim[ly]; j++)
                    *p++ = nm[ly][j];
                *p = 0;
                x = cv_text(x + BADGE_GAP, HEAD_TY, &FONT_XS, t, c);
            }
            ce[ly] = x;
            x += LAYER_GAP;
        }
        if (lit) {                           /* what is touched: under it (both: one line, the two together) */
            int32_t x0 = lit & LY_A ? cx[0] : cx[1], x1 = lit & LY_B ? ce[1] : ce[0];
            cv_rect(x0, 14, x1 - x0, 2, C_HI);
        }
        if (q)                               /* B's MIX: a grey level under it */
            cv_rect(cx[1], 17, (ce[1] - cx[1]) * (int32_t)q / 8, 1, C_GRAY);
        {                                    /* the scenes: SCENE (AUTO on: AUTO) and their numbers; this one
                                              * white, underlined (a dot: changed since stored, or empty); stored
                                              * grey, empty dim; the one picked blinking. No room: the word gone,
                                              * then all */
            const char *lb = pv[P_AUTO] ? "AUTO" : "SCENE";
            int32_t dw = (int32_t)text_w(&FONT_XS, "8"), step = dw + 4, wl = (int32_t)text_w(&FONT_XS, lb) + 5;
            int32_t xs = 120, wn = step * (int32_t)NSCENE - 4 + 3, lim = xr < 236 ? xr : 236;   /* (+ the dot) */
            uint32_t i, blink = plat_ms() / 200u & 1u;
            if (xs + wl + wn <= lim) {
                cv_text(xs, HEAD_TY, &FONT_XS, lb, pv[P_AUTO] ? C_HI : C_GRAY);
                xs += wl;
            }
            if (xs + wn <= lim)
                for (i = 0; i < NSCENE; i++) {
                    uint16_t c = i == scn.cur ? C_WHITE : scenes[i].used ? C_GRAY : C_DIM;
                    int32_t xd = xs + (int32_t)i * step;
                    if (scn.pending && i == scn.next)
                        c = blink ? C_HI : c;
                    t[0] = (char)('1' + i);
                    t[1] = 0;
                    cv_text(xd, HEAD_TY, &FONT_XS, t, c);
                    if (i == scn.cur) {
                        cv_rect(xd, 14, dw, 1, C_WHITE);
                        if (scn.changed)
                            cv_rect(xd + dw + 1, HEAD_TY, 2, 2, C_WHITE);
                    }
                }
        }
        cv_blit(0, PIC_H);
    } else if (part == UI_STEPS) {           /* y 153..170: the sixteen steps: on filled, off framed; a dot under a
                                              * step with locks; a bar over the playing one; held ones white */
        uint32_t i, len = pv[P_LENGTH] + 1u;
        cv_begin(240, 18, C_BLACK);
        for (i = 0; i < NSTEP; i++) {
            int32_t x = (int32_t)i * 15 + 2;
            uint16_t c = seq.held >> i & 1u ? C_WHITE : i < len ? C_GRAY : C_LINE;
            if (pat.trig >> i & 1u)
                cv_rect(x, 5, 11, 8, seq.held >> i & 1u ? C_WHITE : i < len ? C_AMB : C_DIM);
            else {
                cv_rect(x, 5, 11, 1, c);
                cv_rect(x, 12, 11, 1, c);
                cv_rect(x, 5, 1, 8, c);
                cv_rect(x + 10, 5, 1, 8, c);
            }
            if (step_locked(i))
                cv_rect(x + 4, 15, 3, 2, C_HI);
            if (sq.playing && i == seq.step)
                cv_rect(x, 1, 11, 2, C_WHITE);
        }
        cv_blit(0, PIC_H + 18u);
    } else {                                 /* y 171..239: the rule (draw_rule), the four knobs */
        uint32_t k;
        cv_begin(240, 69, C_BLACK);
        draw_rule();
        if (ui.page == PG_FX && ui.row == KEY_ROW) {
            draw_keys();
            cv_blit(0, PIC_H + 36u);
            return;
        }
        for (k = 0; k < 4u; k++) {
            int32_t x = (int32_t)k * 60 + 4;
            uint32_t pp = page_p(ui.page, ui.row, k);
            if (ui.page == PG_SET) {
                static const char *const SL[4] = {"FPS", "LOAD", "RESET", "MASTER"};
                uint32_t v = k == 0u ? set.show_fps : k == 1u ? set.show_load : k == 2u ? ui.reset == 1u : !set.no_master;
                cv_text(x, 22, &FONT_XS, SL[k], C_GRAY);
                cv_text(x, 40, &FONT_S, v == 2u ? "-" : !v ? "OFF" : k == 2u ? "SCENE" : "ON",
                        v == 1u ? C_HI : v == 0u ? C_WHITE : C_DIM);
                continue;
            }
            if (ui.page == PG_GROW && ui.row == 1u && k == 3u) {   /* GROW (knob_turn): just turned, what it
                                                                  * did, a moment */
                cv_text(x, 22, &FONT_XS, "GROW", C_GRAY);
                cv_text(x, 40, &FONT_S, ui.chg_word ? ui.chg_word : "-", ui.chg_word ? C_HI : C_DIM);
                continue;
            }
            if (pp == P_NONE) {
                cv_text(x, 40, &FONT_S, "-", C_DIM);
                continue;
            }
            {                                /* a held step: its locks bright (an offset: +24, its bar the step's
                                              * value, a tick at the base), the rest as the base, dim */
                int32_t st = show_step();
                int lockable = PDEF[pp].lock, locked = st >= 0 && lockable && pat.lk[st][pp] != NO_LOCK;
                const rb_steps_t *sp = locked ? steps_at(pp, st) : 0;   /* (a few steps: a name's lock the
                                              * name, a count's the steps) */
                int ofs = locked && lk_rel(pp) && !(sp && sp->name);
                uint32_t fl = fb_level(pp);  /* (the feedback's knobs: as bright as the feedback, fb_level) */
                uint16_t vc = fb_dim(st < 0 ? C_WHITE : locked ? C_HI : lockable ? C_DIM : C_WHITE, fl);
                lb_text(x, 22, &FONT_XS, pp == P_TEMPO && ck.on ? "MIDI BPM" : pname(pp),
                        fb_dim(locked ? C_HI : C_GRAY, fl));   /* (no layer's box: SOURCE's name says it) */
                if (ofs) {
                    int32_t o = sp ? lk_steps(sp, pat.lk[st][pp]) : (int32_t)pat.lk[st][pp] - LK_ZERO;
                    uint32_t dt = depth_target(pp);
                    if (dt != P_NONE && few_n_t(step_val((uint32_t)st, dt)))   /* (a DEPTH counting few values: as
                                              * it counts) */
                        o = depth_of(step_val((uint32_t)st, dt), step_val((uint32_t)st, pp))
                          - depth_of(step_val((uint32_t)st, dt), step_base((uint32_t)st, pp));
                    p = t;
                    if (o > 0)
                        *p++ = '+';
                    put_int(&p, o);
                    *p = 0;
                } else
                    pvalue(t, pp);
                if (lb_w(&FONT_S, t) > 55)   /* (too wide for its column, e.g. a long TARGET: the small font, on
                                              * the same foot) */
                    lb_text(x, 41, &FONT_XS, t, vc);
                else
                    lb_text(x, 40, &FONT_S, t, vc);
                if (shape_of(pp)) {
                    draw_curve(x, pp, locked ? C_WHITE : C_HI);
                    continue;
                }
                cv_rect(x, 62, 52, 2, C_LINE);
                cv_rect(x, 62, (int32_t)pbar(pp), 2, fb_dim(locked ? C_WHITE : C_HI, fl));
                if (ofs)
                    cv_rect(x + (int32_t)(pbar_at(pp, step_base((uint32_t)st, pp)) * 51u / 52u), 58, 1, 8, C_GRAY);
            }
        }
        cv_blit(0, PIC_H + 36u);
    }
}

/* -------------------------------------------------------------------- video --- */
/* While a computer takes the camera: the frame just made as a JPEG into a free buffer of two (the other may still be
 * going out), the rows split between the cores; a frame the platform cannot take yet is held and offered again,
 * without encoding another */
/* the JPEG's quality: up to VQ_MAX, lower while the pictures are busy (a busy picture at 75 can pass the 32 KB a
 * frame can be) */
#define VQ_MAX 75u
#define VQ_MIN 35u
static uint8_t vbuf[2][PLAT_VIDEO_MAX] PLAT_POOL;
static uint8_t enc_tmp[8192] PLAT_POOL;      /* the second core's row */
static volatile int32_t enc_tmp_n;
static struct {
    int32_t held;
    uint32_t held_n;
    uint32_t encoded, over;
    uint32_t q;                              /* the quality now */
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
    int32_t pos = rb_jpeg_head(frm[shown], vid.q, out, cap), n;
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
    if (n <= 0) {                            /* too big: this frame lost, the next ones much lower */
        vid.over++;
        vid.q = vid.q > VQ_MIN + 12u ? vid.q - 12u : VQ_MIN;
        return;
    }
    if (n > 26000 && vid.q > VQ_MIN)         /* towards 20..26 KB */
        vid.q -= n > 29000 && vid.q >= VQ_MIN + 6u ? 6u : 1u;
    else if (n < 20000 && vid.q < VQ_MAX)
        vid.q++;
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
        put_str(&p, " B  q ");
        put_uint(&p, vid.q);
        put_str(&p, "  cpu ");
        put_uint(&p, scr.c0);
        put_str(&p, "% ");
        put_uint(&p, scr.c1);
        put_str(&p, "%  over ");
        put_uint(&p, vid.over);
        put_str(&p, "  dropped ");
        put_uint(&p, cpu2_dropped);
        *p = 0;
        out_line(t);
        if (ck.on) {                         /* the MIDI clock: its count, its tempo in 1/1000 BPM; the beat's place less
                                              * its, in 1/1000 of a clock; the steps begun, playing; the longest the
                                              * tick was held up */
            uint32_t f0 = plat_lock(), s = sq.s16, ph = sq.ph16, n = sq.count, held = ck.held;
            int32_t pos = ck.pos;
            float x = ck_since(), per = ck.per;
            ck.held = 0;
            plat_unlock(f0);
            p = t;
            put_str(&p, "CLOCK ");
            put_int(&p, pos);
            put_str(&p, " at ");
            put_uint(&p, (uint32_t)(CK_GAP(0.01f) / per + 0.5f));
            put_str(&p, " off ");
            put_int(&p, (int32_t)(((float)((int32_t)(s * 6u) - pos) + (float)ph * (6.0f / (float)STEP_Q) - x)
                                  * 1000.0f));
            put_str(&p, " steps ");
            put_uint(&p, n);
            put_str(&p, sq.playing ? " playing held " : " stopped held ");
            put_uint(&p, held);
            *p = 0;
            out_line(t);
        }
    }
}

/* ------------------------------------------------------------- settings page --- */
static void rates_text(void)                 /* the rates over the picture's top: the frames at the left, the load at
                                              * the right, each on a black plate (pic_band) */
{
    char t[40], *p = t;
    int32_t w;
    if (set.show_fps) {
        if (plat_video_on()) {
            put_str(&p, "USB ");
            put_tenths(&p, scr.usb10);
            put_str(&p, "  ");
        }
        put_str(&p, "LCD ");
        put_tenths(&p, scr.lcd10);
        *p = 0;
        w = (int32_t)text_w(&FONT_XS, t);
        cv_rect(2, 2, w + 7, 15, C_BLACK);  /* (3 px round the figures: they start 3 below y) */
        cv_text(5, 2, &FONT_XS, t, C_AMB);
    }
    if (set.show_load) {
        p = t;
        put_uint(&p, scr.c0);
        put_str(&p, "% ");
        put_uint(&p, scr.c1);
        put_str(&p, "%");
        *p = 0;
        w = (int32_t)text_w(&FONT_XS, t);
        cv_rect(231 - w, 2, w + 7, 15, C_BLACK);
        cv_text(234 - w, 2, &FONT_XS, t, C_AMB);
    }
}

static void settings_text(void)              /* SETTINGS' words, over the picture (pic_band: a band of them; under
                                              * the rates' row) */
{
    cv_text(8, 26, &FONT_M, "SETTINGS", C_WHITE);
    cv_text(8, 62, &FONT_XS, plat_video_on() ? "USB CAMERA: SENDING" : "USB CAMERA: NOT TAKEN", C_GRAY);
    if (ui.reset) {                          /* K3 SCENE: what a long SAVE does; done: what was done */
        char t[40], *p = t;
        put_str(&p, "SCENE ");
        put_uint(&p, scn.cur + 1u);
        put_str(&p, ui.reset == 1u ? ": HOLD SAVE TO RESET" : ui.reset == 2u ? " RESET, NOT STORED" : " STORED");
        *p = 0;
        cv_text(8, 92, &FONT_XS, t, ui.reset == 1u ? C_HI : C_WHITE);
        if (ui.reset == 2u)
            cv_text(8, 110, &FONT_XS, "PRESS SAVE TO STORE IT", C_GRAY);
    }
}

static void draw_settings(void)              /* the picture goes on under the words (pic_band), the header and the
                                              * steps as on the other pages; the knobs at once, the words with the
                                              * picture's next pass */
{
    ui_draw(UI_KNOBS);
    scr.fresh = 1;
}

/* ------------------------------------------------------------------- input --- */
static int clock_has(void)                   /* a MIDI clock has the tempo: not ours to set (said why) */
{
    if (!ck.on)
        return 0;
    seq.tap_n = 0;                           /* (the taps before forgotten: after it, a new count) */
    seq.tap_last = plat_ms() - 10000u;
    say("MIDI CLOCK");
    scr.ui_dirty |= UI_HEAD;
    return 1;
}

static void clock_in(void)                   /* the MIDI clock as the tick has it: its tempo ours, what shows it */
{
    static uint32_t was;
    uint32_t on = ck.on, b = ck.bpm10;
    if (on != was) {
        was = on;
        if (!intro.on)
            say(on ? "MIDI CLOCK" : "CLOCK LOST");
        scr.ui_dirty |= UI_HEAD | UI_KNOBS;
    }
    if (on && pat.bpm10 != b) {              /* (and the last one goes on when it is gone) */
        pat.bpm10 = (uint16_t)b;
        seq_set();
        if (ui.page == PG_SEQ)
            scr.ui_dirty |= UI_KNOBS;
    }
}

static void page_to(uint32_t pg, uint32_t row)
{
    if (set_dirty && (pg != ui.page || row != ui.row))   /* (SETTINGS, KEY EFFECTS) */
        settings_save();
    ui.reset = 0;
    ui.touch = 0;                            /* (the header's layers: the new page's) */
    ui.row = row;
    ui.page = pg;
    ui.list = 0;
    if (pg == PG_SRC)                        /* (SOURCE's row: the layer grabbed) */
        ui.grab = row;
    scr.ui_dirty = UI_ALL;
    if (pg == PG_SET) {
        lcd_sync();
        draw_settings();
    }
}

static void page_go(uint32_t pg)             /* a page's button: its first row (SOURCE: the grabbed layer's); again,
                                              * the next one */
{
    page_to(pg, pg == ui.page && PAGE_NROWS[pg] > 1u ? (ui.row + 1u) % PAGE_NROWS[pg] : pg == PG_SRC ? ui.grab : 0u);
}

/* a knob's pace, by the time between its detents (Walzwerk's): slow, one a detent, so a value is met exactly; faster,
 * 2, 4, 8, 16 a detent (each value takes no more than its own top). A turn begun (after a quarter second's rest) or
 * turned back starts slow; a pace that slows is taken at once, one that quickens halfway */
static struct {
    uint32_t at;                             /* (the last detent) */
    float ms;                                /* (the time between detents) */
    int32_t dir;
} pace_st[5];                                 /* (K1..K4, SELECT's tempo) */

/* The TARGETs' order (a parameter + 1; 0 OFF): by number, but FLOOR, ANGLE, SPREAD after MIX, HIT 3's after HIT
 * 2's (B PALETTE still the last) */
static uint8_t dest_ord[P_N], dest_inv[P_N];   /* the TARGETs' order (parameters), each one's place in it */

static void dest_order(void)                 /* by number, but HIT 3's after HIT 2's, B PALETTE the last */
{
    uint32_t n = 0, p;
    for (p = 0; p <= P_H2DEPTH; p++) {
        dest_ord[n++] = (uint8_t)p;
        if (p == P_MIX) {                    /* (LAYER's together) */
            dest_ord[n++] = P_FLOOR;
            dest_ord[n++] = P_ANGLE;
            dest_ord[n++] = P_SPREAD;
            dest_ord[n++] = P_BAND;
        }
    }
    for (p = P_H3DEST; p <= P_H3DEPTH; p++)
        dest_ord[n++] = (uint8_t)p;
    for (p = P_H2DEPTH + 1u; p < P_N; p++)
        if ((p < P_H3DEST || p > P_H3DEPTH) && p != P_BPAL && p != P_FLOOR && p != P_ANGLE && p != P_SPREAD
            && p != P_BAND)
            dest_ord[n++] = (uint8_t)p;
    dest_ord[n++] = P_BPAL;
    for (p = 0; p < P_N; p++)
        dest_inv[dest_ord[p]] = (uint8_t)p;
}

static uint32_t dest_at(uint32_t i)          /* the i-th (0: OFF) */
{
    return !i || i > P_N ? i : dest_ord[i - 1u] + 1u;
}

static uint32_t dest_pos(uint32_t t)         /* t's place (dest_at's i) */
{
    return !t || t > P_N ? t : dest_inv[t - 1u] + 1u;
}

static uint32_t dest_next(uint32_t p, uint32_t v, int32_t d)   /* the next TARGET of p's from v (d's way; none
                                                                * that way: v) */
{
    int32_t w = (int32_t)dest_pos(v);
    do
        w += d > 0 ? 1 : -1;
    while (w > 0 && w <= (int32_t)P_N && !dest_ok(p, dest_at((uint32_t)w)));
    return w >= 0 && w <= (int32_t)P_N ? dest_at((uint32_t)w) : v;
}

static int32_t knob_pace(uint32_t k, int32_t d)
{
    uint32_t now = plat_ms(), gap = now - pace_st[k].at;
    int32_t dir = d < 0 ? -1 : 1;
    float each = (float)gap / (float)(d < 0 ? -d : d), ms = pace_st[k].ms;
    if (dir != pace_st[k].dir || gap > 250u)
        ms = 100.0f;
    else
        ms = each >= ms ? each : 0.5f * (ms + each);
    pace_st[k].at = now, pace_st[k].ms = ms, pace_st[k].dir = dir;
#ifdef PLAT_HOST
    if (plat_host_exact)                     /* (a script's spin: exactly as given) */
        return 1;
#endif
    return ms > 50.0f ? 1 : ms > 33.0f ? 2 : ms > 20.0f ? 4 : ms > 12.5f ? 8 : 16;
}

#define PACE_TOP 8                           /* a 0..127 value's (and an offset's): 16 detents end to end at
                                              * the fastest */
#define PACE_TEMPO 4                         /* TEMPO's, in BPM */

static void knob_turn(uint32_t k, int32_t d)
{
    uint32_t p = page_p(ui.page, ui.row, k);
    int32_t v, step, pace = knob_pace(k, d);
    if (ui.page == PG_SET) {
        if (k == 0u)
            set.show_fps = d > 0;
        else if (k == 1u)
            set.show_load = d > 0;
        else if (k == 2u) {                  /* RESET: OFF, SCENE (then a long SAVE) */
            ui.reset = d > 0;
            lcd_sync();
            draw_settings();
            return;
        } else
            set.no_master = d < 0;           /* MASTER: ON (the picture's brightness), OFF (left alone) */
        set_dirty = 1;
        lcd_sync();
        ui_draw(UI_KNOBS);
        return;
    }
    if (ui.page == PG_GROW && ui.row == 1u && k == 3u) {   /* GROW: right, the pattern grown now (one a
                                                         * detent); left, back to where it grew from */
        if (d > 0) {                         /* (the word in GROW's place a moment: the header's scenes stay) */
            grow_change((uint32_t)d, 1);
            ui.chg_word = "GREW";
            ui.chg_ms = plat_ms();
        } else if (grow.on) {                /* (nothing grown: nothing to say) */
            grow_back();
            ui.chg_word = "BACK";
            ui.chg_ms = plat_ms();
        }
        scr.ui_dirty |= UI_ALL;
        return;
    }
    if (p == P_NONE)
        return;
    touched(p);
    if (PDEF[p].kind == PK_TEMPO && clock_has())
        return;
    if (PDEF[p].kind == PK_TEMPO) {          /* a BPM a detent, more when spun; a tempo between (128.7, from
                                              * OCT- and SELECT) to the whole one either side first */
        pat.bpm10 = (uint16_t)clamp((int32_t)pat.bpm10 / 10 * 10 + d * 10 * (pace < PACE_TEMPO ? pace : PACE_TEMPO)
                                        + (d < 0 && pat.bpm10 % 10u ? 10 : 0), 400, 2400);
        seq_set();
        scr.ui_dirty |= UI_KNOBS;
        return;
    }
    /* the wide values one a detent, more when spun; the names and the narrow ones (HUE, LENGTH, SWING) always one */
    step = PDEF[p].kind == PK_ENUM || PDEF[p].max < 32u ? 1 : pace < PACE_TOP ? pace : PACE_TOP;
    if (PDEF[p].kind == PK_ENUM || PDEF[p].max < 32u)
        d = d > 0 ? 1 : -1;
    if (PDEF[p].kind == PK_DEST) {           /* the TARGETs (and OFF), in order (dest_ok); a HIT's held steps:
                                              * theirs, locked */
        uint32_t s;
        if (seq.held && PDEF[p].lock) {
            for (s = 0; s < NSTEP; s++)
                if (seq.held >> s & 1u)
                    step_lock(s, p, (int32_t)dest_next(p, step_val(s, p), d));
            seq.turned |= seq.held;
            grow.on = 0;
            scr.ui_dirty |= UI_KNOBS | UI_STEPS;
        } else {
            pv[p] = (uint8_t)dest_next(p, pv[p], d);
            scr.ui_dirty |= UI_KNOBS;
        }
        return;
    }
    if (seq.held && PDEF[p].lock) {           /* steps held: their locks, each one's own offset (back to 0: no
                                              * lock) */
        uint32_t s, dt = depth_target(p);
        for (s = 0; s < NSTEP; s++)
            if (seq.held >> s & 1u) {
                uint32_t t = dt != P_NONE ? step_val(s, dt) : 0u;
                const rb_steps_t *st = steps_at(p, (int32_t)s);
                if (st)                      /* (a source's knob counting a few steps: one a detent, the step's) */
                    step_lock(s, p, (int32_t)step_rep(st, step_val(s, p), d > 0 ? 1 : -1));
                else if (t && few_n(t - 1u))      /* (a DEPTH counting few values, the step's TARGET's: one a detent,
                                              * as far as all of them) */
                    step_lock(s, p, 64 + depth_of(t, (uint32_t)(64 + depth_of(t, step_val(s, p)) + d)));
                else
                    step_nudge(s, p, d * step);
            }
        seq.turned |= seq.held;
        grow.on = 0;
        scr.ui_dirty |= UI_KNOBS | UI_STEPS;
        return;
    }
    v = (int32_t)pv[p] + d * step;
    if (steps_at(p, -1))                     /* (a source's knob counting a few steps: one a detent) */
        v = (int32_t)step_rep(steps_at(p, -1), pv[p], d > 0 ? 1 : -1);
    if (depth_target(p) != P_NONE && pv[depth_target(p)] && few_n(pv[depth_target(p)] - 1u))   /* (a DEPTH counting
                                              * few values: one a detent from what it shows, as far as all of them) */
        v = 64 + depth_of(pv[depth_target(p)], (uint32_t)(64 + depth_of(pv[depth_target(p)], pv[p]) + d));
    pv[p] = (uint8_t)(v < 0 ? 0 : v > (int32_t)PDEF[p].max ? PDEF[p].max : v);
    if (PDEF[p].lock)
        lane_set(p);
    if (p >= P_N)                            /* KEY EFFECTS: the settings' */
        set_dirty = 1;
    if (p == P_LENGTH || p == P_SWING || p == P_RATE)
        seq_set();
    scr.ui_dirty |= UI_KNOBS | (p == P_LENGTH ? UI_STEPS : 0u) | (p == P_AUTO ? UI_HEAD : 0u);
}

static void step_keys(void)                  /* the white keys: tap a step on or off; hold to grab it. HOME held:
                                              * a key pressed clears its step's locks (along the keys: many) */
{
    uint32_t keys = plat_keys(), now = plat_ms(), i, k, held = 0;
    for (i = 0; i < NSTEP; i++)
        held |= (keys >> WK[i] & 1u) << i;
    for (i = 0; i < NSTEP; i++) {
        uint32_t m = 1u << i;
        if (held & m & ~seq.held & ~seq.wipe) {
            if (ui.btn >> B_HOME & 1u) {     /* (the key then nothing else till let go: no tap, no grab) */
                for (k = 0; k < P_N; k++)
                    pat.lk[i][k] = NO_LOCK;
                seq.wipe |= m;
                grow.on = 0;
                scr.ui_dirty |= UI_ALL;
                continue;
            }
            seq.press_ms[i] = now;
            seq.turned &= ~m;
        } else if (seq.held & m & ~held) {   /* let go: a tap (short, nothing turned) turns it on or off */
            if (!(seq.turned & m) && now - seq.press_ms[i] < 500u) {
                pat.trig ^= (uint16_t)m;
                grow.on = 0;
            }
            seq.turned &= ~m;
        }
    }
    seq.wipe &= held;
    held &= ~seq.wipe;
    if (held != seq.held) {
        seq.held = held;
        scr.ui_dirty |= UI_ALL;
    }
}

static uint32_t mids;                        /* the steps lit for their locks (half; a knob just turned: its, lit):
                                              * a test's */
static void lights(void)
{
    uint32_t i, lit = 1u << PAGE_BTN[ui.page], dim, klit = 0, kdim = 0, kmid = 0, len = pv[P_LENGTH] + 1u;
    int lane = lane_p();
    mids = 0;
    if (intro.on) {                          /* the start: its step lit, the ones before at the third level (held:
                                              * all at it) */
        for (i = 0; i < NSTEP; i++)
            if (i < intro.step || intro.hold)
                kmid |= 1u << WK[i];
            else if (i > intro.step)
                kdim |= 1u << WK[i];
        for (i = 0; i < FX_N; i++)
            kdim |= 1u << BK[i];
        plat_lights(0, intro.hold ? 0u : 1u << WK[intro.step], (((1u << NB) - 1u) & ~(1u << B_PLAY)) | LED_PLAY_GREEN,
                    kdim, 2);
        plat_lights_mid(0, kmid);
        return;
    }
    for (i = 0; i < NSTEP && i < len; i++) {
        uint32_t m = 1u << WK[i];
        if (lane >= 0) {                     /* a knob just turned: only the steps that lock it, lit */
            if (pat.lk[i][lane] != NO_LOCK) {
                klit |= m;
                mids |= 1u << i;
            } else
                kdim |= m;
        } else if (pat.trig >> i & 1u)
            klit |= m;
        else if (step_locked(i)) {
            kmid |= m;
            mids |= 1u << i;
        } else
            kdim |= m;
        if (sq.playing && i == seq.step) {   /* the playing step: the other way round */
            if (klit & m)
                klit &= ~m;
            else
                klit |= m;
            kdim &= ~m;
            kmid &= ~m;
        }
    }
    for (i = 0; i < NSTEP; i++)              /* (and the ones clearing, HOME held) */
        if ((seq.held | seq.wipe) >> i & 1u)
            klit |= 1u << WK[i];
    for (i = 0; i < FX_N; i++)               /* the effects: dim, lit while on */
        if (fx_act >> i & 1u)
            klit |= 1u << BK[i];
        else
            kdim |= 1u << BK[i];
    if (sq.playing && seq.beat - fm_floorf(seq.beat) < 0.25f)
        lit |= 1u << B_OCTDN;                /* the tap button on the beat (its first 1/16) */
    if (ui.grab)
        lit |= 1u << B_OCTUP;                /* B grabbed */
    dim = ((1u << NB) - 1u) & ~lit & ~(1u << B_PLAY);
    if (sq.playing && !seq.step)
        lit |= LED_PLAY_GREEN;               /* (the first step: where PLAY takes it) */
    else if (sq.playing)
        dim |= LED_PLAY_GREEN;               /* (stopped: off) */
    plat_lights(lit, klit, dim, kdim, 2);
    plat_lights_mid(0, kmid);
}

static uint32_t list_row(uint32_t i, int32_t d)   /* the list: the place a row on (d > 0) or back, its column kept,
                                              * round (the last row short: its column's first or last) */
{
    uint32_t c = i % TL_COLS;
    if (d > 0)
        return i + TL_COLS < SRC_N ? i + TL_COLS : c;
    return i >= TL_COLS ? i - TL_COLS : c + TL_COLS * ((SRC_N - 1u - c) / TL_COLS);
}

/* ALGORITHM (rows 0: one source on or back, round the order) and SELECT in the list (rows 1: a row of them): the
 * grabbed layer's source, or the held steps' locks of it */
static void src_move(int32_t d, int rows)
{
    uint32_t sp = ui.grab ? P_BSRC : P_SRC, s;
    touched(sp);
#define SRC_ON(v) named_at(sp, rows ? list_row(named_pos(sp, v), d) : named_pos(sp, v) + (d > 0 ? 1u : SRC_N - 1u))
    if (seq.held) {                          /* steps held: their source locked */
        for (s = 0; s < NSTEP; s++)
            if (seq.held >> s & 1u)
                pat.lk[s][sp] = (uint8_t)SRC_ON(step_val(s, sp));
        seq.turned |= seq.held;
        grow.on = 0;
        scr.ui_dirty |= UI_ALL;
    } else {
        if (ui.grab)
            bsrc_set(SRC_ON(pv[P_BSRC]));
        else
            src_set(SRC_ON(cur_src));
        lane_set(sp);
        scr.ui_dirty |= UI_HEAD | UI_KNOBS;
    }
#undef SRC_ON
    if (ui.grab && !ev[P_MIX])               /* (B not drawn: why nothing changes) */
        say("B MIX 0");
}

static void input(void)
{
    uint32_t btn = plat_buttons(), down = btn & ~ui.btn, k;
    int32_t e[NE];
    for (k = 0; k < NE; k++)
        e[k] = plat_enc((int)k);
    ui.btn = btn;
    if ((down >> B_HOME & 1u) && seq.held)   /* HOME with steps held: not their tap when let go (a finger left on
                                              * a key going home) */
        seq.turned |= seq.held;
    step_keys();
    if (down >> B_FX & 1u) {                 /* FX on its page: the next row when let go (FX held, a black key
                                              * pressed: kept on, no row) */
        fxb.wait = ui.page == PG_FX;
        fxb.used = 0;
    }
    k = fx_keys();
    {                                        /* the black keys */
        uint32_t on = k, nd = on & ~fx_held, act;
        if ((nd & ~fx_act) >> FX_ROLL & 1u) {   /* ROLL down (not on already): this step, its hits now */
            roll_step = seq.step;
            roll_n = ~0u;
        }
        if (nd) {                            /* (the last one down: KEY EFFECTS' choice) */
            uint32_t i = FX_N;
            while (i-- && !(nd >> i & 1u))
                ;
            fx_sel = i;
            if (btn >> B_FX & 1u) {          /* FX held: kept on, or let go */
                fx_latch ^= nd;
                fxb.used = 1;
            } else
                fx_latch &= ~nd;             /* one kept, pressed again: on while held, then off */
        }
        act = on | fx_latch;
        if (on != fx_held || act != fx_act) {
            fx_held = on;
            fx_act = act;
            scr.ui_dirty |= UI_HEAD | (ui.page == PG_FX && ui.row == KEY_ROW ? UI_KNOBS : 0u);
        }
    }
    if (intro.on) {                          /* the start: anything touched ends it (and does what it does) */
        int any = down || seq.held || fx_held;
        for (k = 0; k < NE; k++)
            any |= e[k] != 0;
        if (any)
            intro_end();
    }
    if (e[EN_PRESET]) {                      /* a scene picked: stored, playing, at the next first step; stopped,
                                              * or empty (the picture stays), once PRESET rests (run): the ones
                                              * passed on the way not loaded. Back where it is: nothing waits */
        reset_off();
        scn.next = (uint32_t)clamp((int32_t)(scn.pending ? scn.next : scn.cur) + e[EN_PRESET], 0, NSCENE - 1);
        scn.pending = scn.next != scn.cur;
        scn.turn_ms = plat_ms();
        scr.ui_dirty |= UI_HEAD;
    }
    if ((down >> B_SAVE & 1u) && ui.page == PG_SET && ui.reset == 1u) {   /* SETTINGS, K3 SCENE: a hold resets
                                                                       * the scene instead (at the threshold) */
        scn.save_wait = 1;
        scn.save_t = plat_ms();
    } else if (down >> B_SAVE & 1u) {        /* a press: stored now */
        scene_save();
        scr.ui_dirty |= UI_HEAD;
    }
    if (scn.save_wait && !(btn >> B_SAVE & 1u)) {   /* let go too soon */
        scn.save_wait = 0;
        say("HOLD SAVE TO RESET");
        scr.ui_dirty |= UI_HEAD;
    }
    if (scn.save_wait && (ui.page != PG_SET || ui.reset != 1u)) {   /* (RESET put down while held: nothing) */
        scn.save_wait = 0;
        scr.ui_dirty |= UI_HEAD;
    }
    if (scn.save_wait && plat_ms() - scn.save_t >= SAVE_HOLD_MS) {
        scn.save_wait = 0;
        scene_reset();
        ui.reset = 2;
        lcd_sync();
        draw_settings();
        scr.ui_dirty |= UI_ALL;
    }
    if (down >> B_SEL & 1u) {                /* SEL: SOURCE (from elsewhere at once); there a tap the other layer's
                                              * row; held (from anywhere), the sources' list; the list open, a
                                              * press shuts it */
        down &= ~(1u << B_SEL);
        if (ui.list) {
            ui.list = 0;
            scr.ui_dirty |= UI_ALL;
        } else {
            ui.sel_came = ui.page != PG_SRC;
            if (ui.sel_came)
                page_go(PG_SRC);
            ui.sel_wait = 1;
            ui.sel_t = plat_ms();
        }
    }
    if (ui.sel_wait && !(btn >> B_SEL & 1u)) {
        ui.sel_wait = 0;
        if (!ui.sel_came && ui.page == PG_SRC)
            page_go(PG_SRC);
    }
    if (ui.sel_wait && plat_ms() - ui.sel_t >= SAVE_HOLD_MS) {
        ui.sel_wait = 0;
        if (ui.page == PG_SRC) {
            ui.list = 1;
            scr.ui_dirty |= UI_ALL;
        }
    }
    if (ui.page == PG_GROW && (down >> B_ARP & 1u)) {   /* ARP on its page: a tap the other row (as the other
                                                        * pages' buttons), a hold back to where it grew from */
        ui.arp_wait = 1;
        ui.arp_t = plat_ms();
        down &= ~(1u << B_ARP);
    }
    if (ui.arp_wait && !(btn >> B_ARP & 1u)) {
        ui.arp_wait = 0;
        if (ui.page == PG_GROW)
            page_go(PG_GROW);
    }
    if (ui.arp_wait && plat_ms() - ui.arp_t >= SAVE_HOLD_MS) {
        ui.arp_wait = 0;
        say(grow.on ? "BACK" : "NOTHING GREW");
        grow_back();
        scr.ui_dirty |= UI_ALL;
    }
    if (ui.plays != sq.plays) {              /* PLAY: the first step again (the tick's), a scene picked in with it */
        ui.plays = sq.plays;
        ui.play_wait = sq.holds == ui.plays; /* (it was playing: held, it stops) */
        ui.play_t = plat_ms();
        scr.ui_dirty |= UI_STEPS | UI_HEAD;
    }
    if (ui.play_wait && !(btn >> B_PLAY & 1u))
        ui.play_wait = 0;
    if (ui.play_wait && plat_ms() - ui.play_t >= SAVE_HOLD_MS) {   /* PLAY held: stopped, at the hold */
        ui.play_wait = 0;
        sq.stopped = 1;
        sq.playing = 0;
        if (scn.pending)                     /* (a scene picked: now, as stopped) */
            scene_go(scn.next);
        hit_stop();
        say("STOPPED");
        scr.ui_dirty |= UI_ALL;
    }
    if (down >> B_OCTUP & 1u) {              /* OCT+: the other layer grabbed (SOURCE: its row; the list stays) */
        ui.grab ^= 1u;
        if (ui.page == PG_SRC)
            ui.row = ui.grab;
        scr.ui_dirty |= UI_ALL;
    }
    if (fxb.wait && !(btn >> B_FX & 1u)) {
        if (!fxb.used && ui.page == PG_FX)
            page_go(PG_FX);
        fxb.wait = 0;
    }
    for (k = 0; k < PG_N; k++)
        if ((down >> PAGE_BTN[k] & 1u) && !(k == PG_FX && fxb.wait)) {
            page_go(k == PG_SET && ui.page == PG_SET ? PG_HOME : k);
            break;
        }
    if (e[EN_SELECT] && (btn >> B_OCTDN & 1u)) {   /* OCT- held: SELECT the tempo, 0.1 BPM a detent (spun: up to
                                                   * 1.6); the taps before forgotten */
        if (!clock_has()) {
            pat.bpm10 = (uint16_t)clamp((int32_t)pat.bpm10 + e[EN_SELECT] * knob_pace(4u, e[EN_SELECT]), 400, 2400);
            seq_set();
            seq.tap_n = 0;
            seq.tap_last = plat_ms() - 10000u;
        }
    } else if (e[EN_SELECT] && ui.list) {    /* the list: a row of sources on or back (its column kept) */
        src_move(e[EN_SELECT], 1);
    } else if (e[EN_SELECT]) {               /* along the road, stopping at its ends (far left: HOME) */
        int32_t w = clamp((int32_t)walk_at() + e[EN_SELECT], 0, (int32_t)NWALK - 1);
        if ((uint32_t)w != walk_at())
            page_to(WALK[w][0], WALK[w][1]);
    }
    if (e[EN_ALGO])                          /* the grabbed layer's source, from any page, round the order */
        src_move(e[EN_ALGO], 0);
    for (k = 0; k < 4u; k++)
        if (e[EN_K1 + k])
            knob_turn(k, e[EN_K1 + k]);
    lights();
}

static void run(void);
void app_input_only(void) { run(); }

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
    uint32_t i;
    for (i = 0; i < SRC_N; i++)
        SRC_RANK[SRC_ORDER[i]] = (uint8_t)i;
    plat_cpu2_set(1);                        /* the one time it may start (fallback: one core if it cannot) */
    vid.held = -1;
    vid.q = VQ_MAX;
    dest_order();
    settings_load();
    params_default();
    seq_clear();
    seq_set();
    seq.tap_last = plat_ms() - 10000u;       /* (the first OCT- a first tap, however soon after power on) */
    scenes_load();
    scene_go(set.scene);
    rb_init();
    intro.on = 1;                            /* (the first screen's: not a screen drawn again after an update's) */
}

void app_say(const char *a, const char *b) { (void)a, (void)b; }

void app_splash(void) { lcd_fill(0, 0, 240, 240, C_BLACK); }   /* the platform's paper: black, the start's first */

void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    scr.t_sec = plat_ticks24();
    frame_dt();
    scr.ui_dirty = UI_ALL;
    pal_key = ~0ull;
    intro.t0 = plat_ms();
    intro.step = 0;
    intro.hold = 0;
    intro.drawn = 0;
}

void app_frame(void) { run(); }

static int lcd_free(void)                   /* the screen has taken the last part */
{
#ifdef PLAT_HOST
    if (sim.lcd_ms && (int32_t)(plat_ms() - sim.lcd_until) < 0)
        return 0;
#endif
    return lcd_idle();
}

static int cam_on(void)
{
#ifdef PLAT_HOST
    if (sim.nocam)
        return 0;
#endif
    return plat_video_on();
}

static void run(void)                        /* every pass of the main loop: the input, the sequencer, the screen; a
                                              * picture every 1/30 s */
{
    uint32_t t0, st = seq.step, bpm, now3;
    clock_in();
    bpm = pat.bpm10;
    if (intro.on)
        intro_run();
    input();
    seq_frame();
    if (scn.pending && (seq.first || ((!sq.playing || !scenes[scn.next].used)
                                       && plat_ms() - scn.turn_ms >= SCENE_REST_MS))) {
        uint32_t n = scn.next;               /* a scene picked: in on the first step (stopped, or empty: PRESET
                                              * at rest); stored, playing: the step begun again, as the new one's */
        scene_go(n);
        if (seq.first && sq.playing && scenes[n].used)
            step_begin();
        scr.ui_dirty |= UI_ALL;
    } else if (seq.wrap && sq.playing) {     /* a loop played: AUTO, or growth */
        int a = scene_auto();
        if (a) {
            scene_go((uint32_t)a - 1u);
            step_begin();
            scr.ui_dirty |= UI_ALL;
        } else if (grow_loop()) {
            scr.ui_dirty |= UI_STEPS | UI_KNOBS;
        }
    }
    if (pat.bpm10 != bpm) {                  /* a tempo tapped */
        char *q = say_buf;
        put_uint(&q, pat.bpm10 / 10u);
        *q++ = '.';
        put_uint(&q, pat.bpm10 % 10u);
        put_str(&q, " BPM");
        *q = 0;
        say(say_buf);
        scr.ui_dirty |= UI_HEAD | UI_KNOBS;
    }
    if (ui.chg_word && plat_ms() - ui.chg_ms >= CHG_MS) {
        ui.chg_word = 0;
        if (ui.page == PG_GROW)
            scr.ui_dirty |= UI_KNOBS;
    }
    if (scn.msg && (int32_t)(plat_ms() - scn.msg_until) >= 0) {
        scn.msg = 0;
        scr.ui_dirty |= UI_HEAD;
    }
    if (seq.step != st)
        scr.ui_dirty |= UI_STEPS;
    if (plat_ms() - scn.chk_ms >= 250u)
        scene_check();
    if (head_key() != head_drawn)            /* the strip (a touch run out), the scenes (a blink, a change) */
        scr.ui_dirty |= UI_HEAD;
    now3 = plat_ms() * 3u;                   /* (thirds of a millisecond: 100 a picture) */
    if (now3 - pic_t3 >= 100u) {
        pic_t3 = now3 - pic_t3 >= 200u ? now3 : pic_t3 + 100u;   /* (late: from now) */
        t0 = plat_ticks24();
        make_frame();
        t0 = plat_ticks24() - t0;
        scr.c0_acc += t0;
        scr.rnd += ((int32_t)(t0 / PLAT_TICKS_PER_US) - scr.rnd) / 8;
        scr.fresh = 1;
        pics++;
        if (cam_on())
            video_step();
        else
            vid.held = -1;
    }
    scr_feed();
    scr_second();
    out_flush();
}

#ifdef PLAT_HOST
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    if (!strcmp(cmd, "hold"))
        sim_hold = plat_ms() + (uint32_t)atoi(a);
    else if (!strcmp(cmd, "slowlcd"))
        sim.lcd_ms = (uint32_t)atoi(a);
    else if (!strcmp(cmd, "cam"))
        sim.nocam = !atoi(a);
    else if (!strcmp(cmd, "oldscenes"))
        sim_oldfmt = (uint8_t)atoi(a);
    else if (!strcmp(cmd, "oldsettings")) {  /* the record as the version before KEY EFFECTS stored it (FPS a) */
        settings_t o = {0};
        o.magic = SET_MAGIC;
        o.show_fps = (uint8_t)atoi(a);
        plat_store_save(OBJ_SETTINGS, &o, SET_OLD_SZ);
    }
    else if (!strcmp(cmd, "oldhit")) {
        sim_oldhit[0] = (uint8_t)atoi(a), sim_oldhit[1] = (uint8_t)atoi(b), sim_oldhit[2] = (uint8_t)atoi(c);
        sim_oldhit[3] = (uint8_t)atoi(d);
    } else if (!strcmp(cmd, "oldhitlock")) {
        sim_oldlk[0] = atoi(a), sim_oldlk[1] = atoi(b), sim_oldlk[2] = atoi(c);
    }
    else if (!strcmp(cmd, "src")) {         /* `src N`: SOURCE to source N (its number), as ALGORITHM would */
        src_set((uint32_t)atoi(a));
        lane_set(P_SRC);
        scr.ui_dirty |= UI_HEAD | UI_KNOBS;
    } else if (!strcmp(cmd, "set")) {        /* `set N V`: parameter N to V (not SOURCE, B SOURCE: src, bsrc) */
        uint32_t pn = (uint32_t)atoi(a);
        if (pn < P_N && pn != P_SRC && pn != P_BSRC)
            pv[pn] = (uint8_t)clamp(atoi(b), 0, (int32_t)PDEF[pn].max);
        scr.ui_dirty |= UI_ALL;
    } else if (!strcmp(cmd, "rawdump")) {    /* `rawdump FILE`: layer A as last drawn, 160 x 90 bytes (before the mix
                                              * and the post pass: tools/src_thumbs.py) */
        FILE *fo = fopen(a, "wb");
        if (fo) {
            fwrite(rb_genbuf, 1, FB_N, fo);
            fclose(fo);
        }
    } else if (!strcmp(cmd, "bsrc")) {       /* `bsrc N`: B SOURCE to source N (its number) */
        bsrc_set((uint32_t)atoi(a));
        lane_set(P_BSRC);
        scr.ui_dirty |= UI_HEAD | UI_KNOBS;
    }
    else if (!strcmp(cmd, "rates")) {        /* `rates USB LCD CPU0 CPU1`: the header's, as a device shows them (tenths,
                                              * %; till the next second's) */
        scr.usb10 = (uint32_t)atoi(a), scr.lcd10 = (uint32_t)atoi(b), scr.c0 = (uint32_t)atoi(c);
        scr.c1 = (uint32_t)atoi(d);
    } else
        return 0;
    return 1;
}

int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "page"))
        *got = (int)ui.page;
    else if (!strcmp(what, "src"))
        *got = (int)cur_src;
    else if (!strcmp(what, "grab"))          /* the layer grabbed: 0 A, 1 B */
        *got = (int)ui.grab;
    else if (!strcmp(what, "row"))
        *got = (int)ui.row;
    else if (!strcmp(what, "fxsel"))         /* KEY EFFECTS' black key (FX_*) */
        *got = (int)fx_sel;
    else if (!strcmp(what, "fxlatch"))       /* the black keys kept on (bits FX_*) */
        *got = (int)fx_latch;
    else if (!strcmp(what, "list"))          /* the sources' list open */
        *got = (int)ui.list;
    else if (!strcmp(what, "fblevel"))       /* ZOOM, ROTATE, TRAIL HUE: how bright (0 darkest .. 64 as the rest) */
        *got = (int)fb_level(P_ZOOM);
    else if (what[0] == 'p' && what[1] >= '0' && what[1] <= '9')
        *got = pv[(uint32_t)atoi(what + 1) % P_NALL];
    else if (what[0] == 'e' && what[1] >= '0' && what[1] <= '9')
        *got = ev[(uint32_t)atoi(what + 1) % P_N];
    else if (!strcmp(what, "pics"))
        *got = (int)pics;
    else if (!strcmp(what, "bands"))
        *got = (int)scr.bands;
    else if (!strcmp(what, "uidirty"))
        *got = (int)scr.ui_dirty;
    else if (!strcmp(what, "lcdbehind"))     /* 1: the screen more than a picture behind */
        *got = pics * 3u > scr.bands + 6u;
    else if (!strcmp(what, "vover"))
        *got = (int)vid.over;
    else if (!strcmp(what, "vq"))
        *got = (int)vid.q;
    else if (!strcmp(what, "vframes"))
        *got = plat_video_frames() > 0u;
    else if (!strcmp(what, "split"))         /* B PALETTE as drawn: 0 none, else its palette + 1 */
        *got = (int)split_bp;
    else if (!strcmp(what, "intro"))         /* the start running: its step + 1 (0: over) */
        *got = intro.on ? intro.step + 1 + intro.hold : 0;
    else if (!strcmp(what, "showfps"))
        *got = set.show_fps;
    else if (!strcmp(what, "showload"))
        *got = set.show_load;
    else if (!strcmp(what, "playing"))
        *got = (int)sq.playing;
    else if (!strcmp(what, "step"))
        *got = (int)seq.step;
    else if (!strcmp(what, "trig"))
        *got = pat.trig;
    else if (!strcmp(what, "bpm"))
        *got = pat.bpm10;
    else if (!strcmp(what, "lit"))           /* the header's layers lit: 1 A, 2 B, 3 both */
        *got = (int)layers_lit();
    else if (!strcmp(what, "headok"))        /* the header shows the layers as they are */
        *got = head_key() == head_drawn;
    else if (!strcmp(what, "clock"))         /* 1: a MIDI clock carries the beat */
        *got = (int)ck.on;
    else if (!strcmp(what, "beat100"))       /* the beat at this moment, in hundredths */
        *got = (int)(((float)sq.s16 + (float)sq.ph16 / (float)STEP_Q) * 25.0f + 0.5f);
    else if (!strcmp(what, "count"))         /* the steps started */
        *got = (int)sq.count;
    else if (!strcmp(what, "beat32"))        /* the LFOs' beat, in 1/32s */
        *got = (int)(seq.beat * 8.0f);
    else if (!strcmp(what, "fx"))            /* the effects on (bit FX_*) */
        *got = (int)fx_held;
    else if (!strcmp(what, "hitn"))          /* the hits fired */
        *got = (int)hit_fires;
    else if (!strcmp(what, "grown"))
        *got = (int)grow.on;
    else if (!strcmp(what, "chg"))           /* GROW's word showing (GREW, BACK) */
        *got = ui.chg_word != 0;
    else if (!strcmp(what, "scene"))
        *got = (int)scn.cur;
    else if (!strcmp(what, "next"))
        *got = scn.pending ? (int)scn.next : -1;
    else if (!strcmp(what, "msg"))           /* a word in the header */
        *got = scn.msg != 0;
    else if (!strcmp(what, "changed"))       /* the scene changed since stored (or empty) */
        *got = (int)scn.changed;
    else if (!strcmp(what, "used")) {
        uint32_t i, m = 0;
        for (i = 0; i < NSCENE; i++)
            m |= (uint32_t)scenes[i].used << i;
        *got = (int)m;
    }
    else if (!strcmp(what, "held"))
        *got = (int)seq.held;
    else if (!strncmp(what, "lk", 2) && strchr(what, '_')) {   /* lkS_P: step S's value of parameter P, locked; -1
                                                                * none */
        uint32_t st = (uint32_t)atoi(what + 2) % NSTEP, pp = (uint32_t)atoi(strchr(what, '_') + 1) % P_N;
        *got = pat.lk[st][pp] == NO_LOCK ? -1 : (int)step_val(st, pp);
    } else if (!strncmp(what, "ofs", 3) && strchr(what, '_')) {   /* ofsS_P: the lock itself: its offset (0 none),
                                                                  * or a name's number (-1 none) */
        uint32_t st = (uint32_t)atoi(what + 3) % NSTEP, pp = (uint32_t)atoi(strchr(what, '_') + 1) % P_N;
        uint32_t l = pat.lk[st][pp];
        *got = !lk_rel(pp) ? (l == NO_LOCK ? -1 : (int)l) : l == NO_LOCK ? 0 : (int)l - LK_ZERO;
    } else if (!strcmp(what, "lane"))        /* the parameter whose locked steps the keys show (-1: every lock) */
        *got = lane_p();
    else if (!strcmp(what, "master"))        /* the brightness the picture got from MASTER (4096 full) */
        *got = (int)master_used;
    else if (!strcmp(what, "locksteps"))     /* the steps whose keys are lit for their locks */
        *got = (int)mids;
    else if (!strcmp(what, "nomaster"))
        *got = set.no_master;
    else
        return 0;
    return 1;
}
#endif
