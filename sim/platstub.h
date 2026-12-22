/* The host's stand-in for fm1-base, written for BASH SEQ's tests and preview: just what the app calls. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __wasm__
void *memset(void *d, int v, size_t n) { volatile unsigned char *p = d; while (n--) *p++ = (unsigned char)v; return d; }
void *memcpy(void *d, const void *s, size_t n) { volatile unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
#else
#include <string.h>
#endif
#include "plat.h"
#include "app.h"
#define RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
#define C_BLACK 0x0000u
#define C_WHITE 0xFFFFu
static uint16_t SCR[240 * 240], CV[240 * 144];
static int cvw, cvh;
static uint32_t H_ms, H_t24, H_keys, H_btn, H_lb, H_lk, H_dk, H_outn, H_drop;
static int32_t H_enc[NE];
static uint32_t H_in[4096], H_int[4096], H_iw, H_ir, H_now_in;
static uint32_t H_room = 64;
static uint8_t H_flash[OBJ_NOBJ][3840];
static int H_flen[OBJ_NOBJ];
void h_out(uint32_t pkt);
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c) { uint32_t i, j; for (j = y; j < y + h; j++) for (i = x; i < x + w; i++) SCR[j * 240 + i] = c; }
static void cv_begin(uint32_t w, uint32_t h, uint16_t bg) { uint32_t i; cvw = (int)w; cvh = (int)h; for (i = 0; i < w * h; i++) CV[i] = bg; }
static void cv_blit(uint32_t x, uint32_t y) { int i, j; for (j = 0; j < cvh; j++) for (i = 0; i < cvw; i++) SCR[(y + (uint32_t)j) * 240 + x + (uint32_t)i] = CV[j * cvw + i]; }
static void cv_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{ int i, j; for (j = y; j < y + h; j++) for (i = x; i < x + w; i++) if (i >= 0 && j >= 0 && i < cvw && j < cvh) CV[j * cvw + i] = c; }
static void cv_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)
{ int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1, dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1, err = dx + dy, g = 2000;
  while (g--) { int e2 = 2 * err; cv_rect(x0, y0, 1, 1, c); if (x0 == x1 && y0 == y1) break; if (e2 >= dy) { err += dy; x0 += sx; } if (e2 <= dx) { err += dx; y0 += sy; } } }
uint32_t plat_ms(void) { return H_ms; }
uint32_t plat_ticks24(void) { return H_t24; }
uint32_t plat_buttons(void) { return H_btn; }
uint32_t plat_keys(void) { return H_keys; }
int32_t plat_enc(int r) { int32_t e = H_enc[r]; H_enc[r] = 0; return e; }
void plat_lights(uint32_t b, uint32_t k, uint32_t db, uint32_t dk, int g) { (void)db; (void)g; H_lb = b; H_lk = k; H_dk = dk; }
uint32_t plat_lock(void) { return 0; }
void plat_unlock(uint32_t f) { (void)f; }
int plat_midi_in(uint32_t *p, int *port) { if (H_ir == H_iw) return 0; *p = H_in[H_ir % 4096]; H_now_in = H_int[H_ir++ % 4096]; if (port) *port = PORT_USB; return 1; }
uint32_t plat_midi_in_t24(void) { return H_now_in; }
uint32_t plat_midi_out_room(uint32_t to) { (void)to; return H_room; }
void plat_midi_send(uint32_t p, uint32_t to) { (void)to; H_outn++; if (!H_room) { H_drop++; return; } H_room--; h_out(p); }
int plat_store_load(uint32_t o, void *d, uint32_t m) { if (!H_flen[o] || (uint32_t)H_flen[o] > m) return -1; memcpy(d, H_flash[o], (size_t)H_flen[o]); return H_flen[o]; }
int plat_store_save(uint32_t o, const void *s, uint32_t n) { if (n > 3840u) return -1; memcpy(H_flash[o], s, n); H_flen[o] = (int)n; return 0; }
static void h_midi(uint32_t st, uint32_t a, uint32_t b, uint32_t t24)
{ uint32_t cin = st >= 0xF0u ? (st == 0xF2u ? 3u : 15u) : st >> 4; H_in[H_iw % 4096] = cin | st << 8 | a << 16 | b << 24; H_int[H_iw++ % 4096] = t24; }
