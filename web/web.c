/* the firmware's own code in a browser: web/index.html draws SCR and plays what h_out hands over */
#include "platstub.h"
#include "app.c"
__attribute__((import_module("env"), import_name("out"))) void js_out(uint32_t p);
void h_out(uint32_t p)                           /* ABLETON mode: the page is Live here, and its instruments are the same sounds */
{
    uint32_t st = p >> 8 & 0xF0u, ch = p >> 8 & 15u, n = p >> 16 & 127u, v = p >> 24;
    int i, k = 0;
    js_out(p);
    if (st != 0x90u && st != 0x80u)
        return;
    for (i = NT - 1; i >= 0; i--)
        if (trk[i].c[C_CH] == (int)ch + 1 && (!trk[i].mute || i == ui.tr))
            k = i;
    i = trk[k].mode;
    syn_note(k, (int)n, st == 0x90u ? (int)v : 0, trk[k].c[C_SOUND] ? trk[k].c[C_SOUND] - 1 : i == M_EUCLID || i == M_DRUMS ? 2 : i > 1, 0, trk[k].c[C_CUT], trk[k].c[C_DEC], trk[k].c[C_LEVEL]);
}
static uint8_t RGBA[240 * 240 * 4];
#define X(n) __attribute__((export_name(#n)))
X(boot) void w_boot(void) { app_init(); app_ui_init(); }
X(ms) void w_ms(int n) { while (n--) { H_ms++; H_t24 = H_ms * 24000u; H_room = 64; app_tick(); if (H_ms % 16u == 0u) app_frame(); } }
X(now) uint32_t w_now(void) { return H_ms; }
X(midi) void w_midi(uint32_t s, uint32_t a, uint32_t b, double ms_) { h_midi(s, a, b, (uint32_t)(int64_t)(ms_ * 24000.0)); }
X(btn) void w_btn(int b, int d) { if (d) H_btn |= 1u << b; else H_btn &= ~(1u << b); }
X(key) void w_key(int k, int d) { if (d) H_keys |= 1u << k; else H_keys &= ~(1u << k); }
X(enc) void w_enc(int e, int d) { H_enc[e] += d; }
X(lb) uint32_t w_lb(void) { return H_lb; }
X(lk) uint32_t w_lk(void) { return H_lk; }
X(dk) uint32_t w_dk(void) { return H_dk; }
static float AU[256];
X(audio) float *w_audio(void) { int32_t o[512]; int i; app_render(o, 256, 2600); for (i = 0; i < 256; i++) AU[i] = (float)o[2 * i] / 8388608.0f; return AU; }
X(alone) int w_alone(void) { return S.want; }
X(setalone) void w_setalone(int a) { to_mode(a); }
X(mode) int w_mode(int ch) { int i; for (i = 0; i < NT; i++) if (trk[i].c[C_CH] == ch + 1 && !trk[i].mute) return trk[i].mode; return 0; }
X(scr) uint8_t *w_scr(void) { int i; for (i = 0; i < 57600; i++) { uint32_t c = SCR[i]; RGBA[i * 4] = (uint8_t)((c >> 11) * 255 / 31); RGBA[i * 4 + 1] = (uint8_t)((c >> 5 & 63) * 255 / 63); RGBA[i * 4 + 2] = (uint8_t)((c & 31) * 255 / 31); RGBA[i * 4 + 3] = 255; } return RGBA; }
