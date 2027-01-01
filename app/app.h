/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * Changes Copyright (C) 2026 hacha */
/* Rasterbloom's half of the contract with the platform (device/unity.c, host/plat_host.c), from fm1-base's template.
 * The picture is the engine's (engine/); app.c the frame, the palette, the pages and the USB camera. */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "RASTERBLOOM"
#define APP_SPLASH_RGB RGB(120, 200, 230)
#define APP_SPLASH                       /* app_splash: black (the start, app.c, then plays its first bar) */
void app_splash(void);
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz */
#define APP_CPU_KHZ                      /* plat_cpu_khz: the clock */
#define APP_CANVAS_PX (240u * 70u)       /* the canvas (gfx.c): the panel's parts under the picture */

/* the store: the app's objects and the panel calibration (the platform's), and their flash offsets */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_SC0, OBJ_SC7 = OBJ_SC0 + 7, OBJ_NOBJ };   /* OBJ_SC0..7: two scenes each */
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0x97000u, 0x99000u, 0x9B000u, 0x9D000u, 0x9F000u, 0xA1000u, 0xA3000u, \
                       0xA5000u}

/* the contract: the platform calls these */
void app_init(void);                     /* boot: the engine, then the saved settings (or defaults) */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);   /* audio interrupt: n stereo frames, 24-bit */
void app_panic(void);                    /* silence now (before an update rewrites the flash) */
void app_ui_init(void);                  /* the first screen, after the splash */
void app_frame(void);                    /* the UI: input and a redraw, about 60 times a second */
void app_input_only(void);               /* between frames: input only */
void app_say(const char *a, const char *b);   /* a short message on the screen and to a screen reader */
#define APP_TICK
void app_tick(void);                     /* 1 kHz, in the timer interrupt: the sequencer's clock, the MIDI clock, the tap tempo */

/* the host simulator's checks (host/plat_host.c "expect"): page, src, row, pN (parameter N's value), eN (its
 * value this frame: locks, LFOs), vframes (1 once
 * a frame went to the camera), vover (frames too big for it), vq (the JPEG's quality now), pics (pictures made), bands (picture bands sent to the screen),
 * uidirty (panel rows waiting), lcdbehind (1: the screen more than a picture behind), showfps, showload; playing,
 * step, trig (the steps on, a bit each), bpm (tenths), clock (1: a MIDI clock has the beat), beat100 (the beat now, in
 * hundredths), count (the steps started), held,
 * fx (the black keys' effects held, a bit each), scene, next (-1 none), used (the scenes stored, a bit each),
 * grown (a place to go back to), lkS_P (step S's lock of parameter P, -1 none), intro (the start: its step + 1,
 * 17 its last held, 0 over), split (B PALETTE as drawn: 0 none, else its palette + 1) */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
/* its own commands: `slowlcd MS` (the screen busy this long after each part it is sent, as the FM-1's: a band about
 * 4 ms; 0 = never busy), `cam 0|1` (an app has the camera open or not), `hold MS` (no app_tick that long, as while
 * the flash is written) */
#define APP_HOST_CMD
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d);
