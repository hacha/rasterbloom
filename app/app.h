/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * Changes Copyright (C) 2026 hacha */
/* Rasterbloom's half of the contract with the platform (device/unity.c, host/plat_host.c), from fm1-base's template.
 * For now the app is the bench (app.c, bench/): what the FM-1 can draw, and how fast. */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "RASTERBLOOM"
#define APP_SPLASH_RGB RGB(120, 200, 230)
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz */
#define APP_CPU_KHZ                      /* plat_cpu_khz: the clock, in the bench's report */
#define APP_CANVAS_PX (240u * 60u)       /* the canvas (gfx.c) for text only: the pictures have their own bands */

/* the store: the app's objects and the panel calibration (the platform's), and their flash offsets */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u}

/* the contract: the platform calls these */
void app_init(void);                     /* boot: the engine, then the saved settings (or defaults) */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);   /* audio interrupt: n stereo frames, 24-bit */
void app_panic(void);                    /* silence now (before an update rewrites the flash) */
void app_ui_init(void);                  /* the first screen, after the splash */
void app_frame(void);                    /* the UI: input and a redraw, about 60 times a second */
void app_input_only(void);               /* between frames: input only */
void app_say(const char *a, const char *b);   /* a short message on the screen and to a screen reader */

/* the host simulator's checks (host/plat_host.c "expect"): sweep (1 while it runs), done (configs measured),
 * sumN (config N's checksum, low 31 bits), kernel, res, cores */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
