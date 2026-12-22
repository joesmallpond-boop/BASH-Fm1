/* SPDX-License-Identifier: MPL-2.0 */
/* BASH SEQ: a ten-mode MIDI sequencer for the M-VAVE FM-1, by Kalabash. This header is the app's half of the
 * contract with fm1-base (https://github.com/charlesvestal/fm1-base). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "BASH SEQ"
#define APP_SPLASH_RGB RGB(255, 184, 0)
#define APP_BLOCK 256u
#define APP_TICK                         /* the clock follower and every sequencer: 1 kHz timer interrupt */
void app_tick(void);

/* storage: 4 projects of two objects each (tracks 1-4, tracks 5-8), the settings, the panel's calibration */
enum { OBJ_P0A, OBJ_P0B, OBJ_P1A, OBJ_P1B, OBJ_P2A, OBJ_P2B, OBJ_P3A, OBJ_P3B, OBJ_SET, OBJ_PANEL, OBJ_NOBJ };
#define APP_STORE_MAP {0x98000u, 0x9A000u, 0x9C000u, 0x9E000u, 0xA0000u, 0xA2000u, 0xA4000u, 0xA6000u, \
                       0xFC000u, 0xDC000u}

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);
