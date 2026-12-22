/* STANDALONE: no computer at all (the USB queue has no room), the FM-1's own clock and sounds. Writes a WAV a sequencer to argv[1] */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "platstub.h"
static int midi_n, fails;
#include "app.c"
void h_out(uint32_t p) { (void)p; midi_n++; }
#define CHECK(x, ...) do { if (!(x)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)
static float buf[44100 * 40]; static int nb; static double au; static float pk;
static void ms(int n) { while (n--) { H_ms++; H_t24 = H_ms * 24000u; app_tick(); if (H_ms % 16 == 0) app_frame(); au += 44.1;
    while (au >= 256) { int32_t o[512]; int i; au -= 256; app_render(o, 256, 4096); for (i = 0; i < 256; i++) { float x = (float)o[2 * i] / 8388608.0f; CHECK(x == x && x <= 1.0f && x >= -1.0f, "sample %f", x); if (fails > 5) exit(1); if (x > pk) pk = x; if (nb < 44100 * 40) buf[nb++] = x; } } } }
static float rms(int a, int b) { double s = 0; int i; for (i = a; i < b; i++) s += buf[i] * buf[i]; s /= b - a; { float r = (float)s, x = r > 0 ? r : 0; int k; if (!x) return 0; for (k = 0; k < 40; k++) x = .5f * (x + r / x); return x; } }
static void press(int b, int t) { H_btn |= 1u << b; ms(t); H_btn &= ~(1u << b); ms(40); }
static void wav(const char *dir, const char *n) { char f[200]; FILE *w; int i, r = 44100, by = 88200, sz = nb * 2, t = sz + 36, q = 16; short a = 1, bl = 2, bt = 16; snprintf(f, 200, "%s/%s.wav", dir, n); w = fopen(f, "wb"); if (!w) return;
  fwrite("RIFF", 1, 4, w); fwrite(&t, 4, 1, w); fwrite("WAVEfmt ", 1, 8, w); fwrite(&q, 4, 1, w); fwrite(&a, 2, 1, w); fwrite(&a, 2, 1, w); fwrite(&r, 4, 1, w); fwrite(&by, 4, 1, w); fwrite(&bl, 2, 1, w); fwrite(&bt, 2, 1, w); fwrite("data", 1, 4, w); fwrite(&sz, 4, 1, w); for (i = 0; i < nb; i++) { short s = (short)(buf[i] * 32767); fwrite(&s, 2, 1, w); } fclose(w); }
int main(int argc, char **argv) {
  int i, m; H_room = 0; app_init(); app_ui_init(); ms(100);
  CHECK(!set.alone, "first start: ABLETON"); nb = 0; H_keys = 1; ms(300); H_keys = 0; ms(300); CHECK(rms(0, nb) == 0, "ABLETON mode made a sound");
  press(B_HOME, 900); CHECK(set.alone, "HOME held did not switch"); ms(50); { settings_t s; CHECK(plat_store_load(OBJ_SET, &s, sizeof s) == (int)sizeof s && s.alone, "the mode was not kept"); }
  app_init(); ms(20); CHECK(set.alone, "the mode was lost at power-on");
  /* the beat: a kick on every quarter at 120, timed in the audio itself */
  set.bpm = 120; for (i = 0; i < NT; i++) trk[i].mute = i != 0; eng_mode(0, M_EUCLID); for (i = 1; i < 8; i++) trk[0].ln[i].hits = 0; trk[0].ln[0] = (lane_t){16, 4, 0, 36}; trk[0].p[M_EUCLID][EU_ACC] = 0;
  nb = 0; press(B_PLAY, 30); ms(8000); { int last = -1, n = 0, worst = 0; for (i = 400; i < nb; i++) { int j, q = 1; if (buf[i] > -0.02f && buf[i] < 0.02f) continue; for (j = 1; j < 400; j++) if (buf[i - j] > 0.004f || buf[i - j] < -0.004f) q = 0; if (!q) continue; if (last >= 0 && i - last > 11025) { int e = abs(i - last - 22050); if (e > worst) worst = e; n++; } last = i; } CHECK(n >= 13 && worst < 90, "kicks: %d, off by %d samples", n, worst); printf("kicks at 120 bpm: %d intervals, each within %.2f ms of half a second\n", n, worst / 44.1); }
  press(B_PLAY, 30); ms(600); i = nb; ms(300); CHECK(rms(i, nb) == 0, "not silent after stop"); CHECK(!S.run, "PLAY did not stop it");
  for (m = 0; m < NM; m++) { eng_mode(0, m); trk[0].p[M_ARP][AR_HOLD] = 1; rt[0].np = rt[0].nd = 0; if (m == M_ARP) { pool_add(0, 48); pool_add(0, 51); pool_add(0, 55); } pk = 0; nb = 0; press(B_PLAY, 30); ms(6000); press(B_PLAY, 30); ms(500); CHECK(rms(0, nb) > 0.01f, "%s is silent", MODE_NAME[m]); CHECK(pk < 1.0f, "clips"); printf("%-7s rms %.3f peak %.2f\n", MODE_NAME[m], rms(0, nb), pk); if (argc > 1) wav(argv[1], MODE_NAME[m]); for (i = 0; i < NV; i++) CHECK(!vo[i].on, "%s: a voice hangs", MODE_NAME[m]); }
  /* all eight tracks as they come, and what it costs */
  project_new(); for (i = 0; i < NT; i++) trk[i].mute = 0; pk = 0; nb = 0; { clock_t c = clock(); press(B_PLAY, 30); ms(16000); printf("eight tracks: rms %.3f peak %.2f, %.0fx real time here\n", rms(0, nb), pk, 16.0 / ((double)(clock() - c) / CLOCKS_PER_SEC)); } if (argc > 1) wav(argv[1], "ALL");
  /* every note, by hand, and an LFO flat out: the filter stays stable */
  trk[0].c[C_CC] = 74; trk[0].c[C_DEPTH] = 127; trk[0].c[C_LRATE] = 7; trk[0].c[C_CUT] = 50; for (i = 0; i < 400; i++) { H_keys = 1u << (i % 27); ms(7); } H_keys = 0; press(B_PLAY, 30); ms(700);
  CHECK(!midi_n, "STANDALONE sent %d MIDI messages", midi_n);
  H_room = 64; h_midi(0xF8, 0, 0, H_t24); h_midi(0xFA, 0, 0, H_t24); ms(20); CHECK(!S.run, "Live started it in STANDALONE");
  eng_play(); ms(500); to_mode(0); ms(100); CHECK(!set.alone && !S.run, "back to ABLETON"); ms(500); nb = 0; H_keys = 1; ms(200); H_keys = 0; ms(200); CHECK(rms(0, nb) == 0 && midi_n == 2, "ABLETON again: sound, or %d messages", midi_n);
  puts(fails ? "FAILED" : "all passed"); return fails != 0; }
