/* a make-believe Ableton Live: clock with jitter, transport, jumps, the key link; and random hands on the panel */
#include <stdio.h>
#include <stdlib.h>
#include "platstub.h"
static uint32_t rnd = 1; static uint32_t R(uint32_t n) { rnd ^= rnd << 13; rnd ^= rnd >> 17; rnd ^= rnd << 5; return rnd % n; }
static int on[16][128], offbad, rt_out, ons, badkey, chk_key; static uint32_t t_on[4096], n_on; static uint8_t v_on[4096], c_on[4096];
static double L_next, L_per; static int L_run; static long L_clk; static int fails;
#include "app.c"
void h_out(uint32_t p) { uint32_t st = p >> 8 & 0xFF, n = p >> 16 & 0xFF, c = st & 15;
  if (st >= 0xF0) rt_out++;
  if ((st & 0xF0) == 0x90) { ons++; on[c][n]++; if (n_on < 4096) { t_on[n_on] = H_t24; c_on[n_on] = (uint8_t)c; v_on[n_on++] = (uint8_t)n; } if (chk_key && !(KEY.mask >> pmod((int)n - KEY.root, 12) & 1)) badkey++; }
  if ((st & 0xF0) == 0x80) { if (on[c][n] <= 0) offbad++; on[c][n] = 0; } }
#define CHECK(x, ...) do { if (!(x)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)
static int jit = 0, frames = 0;
static void ms(int n) { while (n--) { double t0 = (double)H_ms * 24000.0, t1 = t0 + 24000.0;
    while (L_next < t1 && L_per > 0) { double t = L_next + (jit ? (double)R((uint32_t)jit) : 0); if (t < t0) t = t0; if (t >= t1) t = t1 - 1; h_midi(0xF8, 0, 0, (uint32_t)t); L_next += L_per; if (L_run) L_clk++; }
    H_ms++; H_t24 = H_ms * 24000u; app_tick(); H_room = H_room + 32 > 64 ? 64 : H_room + 32; if (frames && H_ms % 16 == 0) app_frame(); } }
static void bpm(double b) { L_per = 60.0 * 24e6 / b / 24.0; }
static void st(uint32_t s, uint32_t a, uint32_t b) { h_midi(s, a, b, H_t24); }
static void key(int r, uint32_t m) { uint32_t a = m & 127, b = m >> 7; st(0xB4, 102, (uint32_t)r); st(0xB4, 103, a); st(0xB4, 104, b); st(0xB4, 105, ((uint32_t)r ^ a ^ b ^ 0x55) & 127); }
static int stuck(void) { int c, n, k = 0; for (c = 0; c < 16; c++) for (n = 0; n < 128; n++) k += on[c][n] != 0; return k; }
static void solo(int ti, int mode) { int i; for (i = 0; i < NT; i++) trk[i].mute = i != ti; if (trk[ti].mode != mode) eng_mode(ti, mode); }
int main(void) {
  int i, m; double worst = 0; long cnt = 0;
  app_init(); app_ui_init(); bpm(128); L_next = 5000; jit = 0;
  /* 1: a step pattern of straight sixteenths lands on Live's grid at three tempos, with a jittery clock */
  solo(0, M_STEP); for (i = 0; i < NS; i++) trk[0].st[i] = (step_t){60, 100, S_ON | 7, 0};
  static const double T[3] = {87.5, 128, 174};
  for (m = 0; m < 3; m++) { double base; uint32_t k; jit = 12000; bpm(T[m]); ms(400); CHECK(live_bpm10() + 6 > (uint32_t)(T[m] * 10) && live_bpm10() < (uint32_t)(T[m] * 10) + 7, "tempo %u for %f", live_bpm10(), T[m]);
    n_on = 0; L_next = H_t24 + 30000.0; base = L_next; st(0xFA, 0, 0); L_run = 1; ms(12000); st(0xFC, 0, 0); L_run = 0; ms(5); CHECK(!stuck(), "stuck %d", stuck());
    CHECK(n_on >= 69, "only %u notes", n_on); for (k = 0; k < n_on; k++) { double e = ((double)t_on[k] - base) / 24000.0 - k * 60000.0 / T[m] / 4; if (e > worst) worst = e; if (e < -0.1) CHECK(0, "early %f", e); cnt++; } }
  printf("timing: %ld sixteenths at 87.5 / 128 / 174 bpm, clock jitter 0.5 ms: latest %.2f ms after Live's grid\n", cnt, worst); CHECK(worst < 2.1, "late %f", worst);
  /* 2: no clock or transport of ours, ever; PLAY never starts it while Live is the master */
  jit = 6000; eng_play(); ms(200); CHECK(!S.run, "PLAY ran the FM-1"); eng_play(); CHECK(!S.off, "off");
  /* 3: a jump in the arrangement: bar 5 sounds the same reached by playing or by jumping, in every mode */
  for (m = 0; m < NM; m++) { uint8_t a[4096]; uint32_t na, k, j; solo(0, m); trk[0].p[M_ARP][AR_HOLD] = 1; if (m == M_ARP) { pool_add(0, 60); pool_add(0, 63); pool_add(0, 67); }
    if (m == M_TURING) trk[0].p[m][TU_CHG] = 0;
    L_next = H_t24 + 24000.0; st(0xFA, 0, 0); L_clk = 0; L_run = 1; while (L_clk < 4 * 96) ms(1); n_on = 0; while (L_clk < 6 * 96) ms(1); st(0xFC, 0, 0); L_run = 0; ms(50); na = n_on; memcpy(a, v_on, sizeof a); CHECK(!stuck(), "%s stuck", MODE_NAME[m]); CHECK(na > 3, "%s silent (%u)", MODE_NAME[m], na);
    L_next = H_t24 + 24000.0; st(0xF2, 64, 0); st(0xFB, 0, 0); L_clk = 4 * 96; L_run = 1; n_on = 0; while (L_clk < 6 * 96) ms(1); st(0xFC, 0, 0); L_run = 0; ms(50);
    for (k = j = 0; k < na && k < n_on; k++) j += a[na - 1 - k] == v_on[n_on - 1 - k]; CHECK(abs((int)na - (int)n_on) <= 8 && j + 8 >= na, "%s: jump differs (%u of %u, %u)", MODE_NAME[m], j, na, n_on); CHECK(!stuck(), "stuck");
    /* and a loop: a position sent while playing */
    st(0xFA, 0, 0); L_run = 1; ms(900); st(0xF2, 0, 0); ms(900); CHECK(S.run && S.clk < 80, "loop: clk %u", S.clk); st(0xFC, 0, 0); L_run = 0; ms(20); }
  /* 4: the key is Live's: every mode, every key, nothing out of it */
  chk_key = 1; for (m = 0; m < NM; m++) for (i = 0; i < 12; i++) { solo(0, m); trk[0].p[M_SERIA][SE_TONES] = 0; if (m == M_ARP || m == M_EUCLID || m == M_DRUMS) continue; if (m == M_ACID) trk[0].p[m][AC_TYPE] = 80, trk[0].p[m][AC_ALGO] = (int8_t)(i % 6 == 3 ? 0 : i % 6);
    key(i, SCALE[i].mask); ms(3); CHECK(KEY.root == i && KEY.mask == SCALE[i].mask && key_live(), "key not taken"); st(0xFA, 0, 0); L_run = 1; ms(1500); st(0xFC, 0, 0); L_run = 0; ms(10); }
  CHECK(!badkey, "%d notes out of key", badkey); chk_key = 0;
  key(5, 0xAB5); ms(2); st(0xB0, 102, 9); st(0xB0, 105, 1); ms(2); CHECK(KEY.root == 5, "a stray controller changed the key");
  ui.view = V_GLO; ui.page = 0; turn_knob(2, 1); CHECK(KEY.root == 5, "the knob moved a locked key"); turn_knob(1, 5); CHECK(set.bpm == 130, "the knob moved a locked tempo");
  /* 5: the cable pulled: it stops itself */
  st(0xFA, 0, 0); L_run = 1; ms(500); { double p = L_per; L_per = 0; ms(1200); CHECK(!S.run && !stuck(), "ran on without a clock"); L_per = p; L_next = H_t24; }
  /* 6: save, forget, load */
  ms(50); trk[3].p[M_ORBIT][OR_PITCH] = 9; trk[7].st[63].note = 77; CHECK(!project_save(2), "save"); project_new(); app_init(); CHECK(trk[3].p[M_ORBIT][OR_PITCH] == 9 && trk[7].st[63].note == 77 && set.slot == 2, "load"); H_flash[OBJ_P2A][8 + 9] = 0x7F; memset(H_flash[OBJ_P2A] + 4, 0x7F, 300); app_init(); CHECK(trk[3].mode < NM, "a broken project");
  /* 7: twelve-tone: a dice row has all twelve notes */
  solo(0, M_SERIA); trk[0].p[M_SERIA][SE_TONES] = 1; for (i = 0; i < 50; i++) { uint32_t s = 0; int k; eng_dice(0, 0); for (k = 0; k < 12; k++) s |= 1u << pmod(seria_deg(&trk[0], (uint32_t)k, 12), 12); CHECK(s == 0xFFF, "not a row %x", s); }
  /* 8: random hands, 20 minutes of it, with a busy USB queue */
  CHECK(!rt_out, "we sent %d clock or transport messages", rt_out);
  frames = 1; project_new(); for (i = 0; i < NT; i++) trk[i].mute = 0; st(0xFA, 0, 0); L_run = 1;
  for (i = 0; i < 60000; i++) { uint32_t x = R(100); if (x < 25) H_keys ^= 1u << R(NKEYS); else if (x < 28) H_keys = 0; else if (x < 40) H_btn ^= 1u << R(NB); else if (x < 50) H_btn = 0; else if (x < 85) H_enc[R(NE)] += (int)R(9) - 4;
    else if (x < 87) st(0xF2, R(128), R(4)); else if (x == 87) st(0xFA, 0, 0); else if (x == 88) st(0xFC, 0, 0); else if (x == 89) st(0xFB, 0, 0); else if (x == 90) bpm(60 + R(160)); else if (x == 91) key((int)R(12), (R(4096) | 1)); else if (x == 92) H_room = R(3); else if (x < 95) st(0x90 | R(16), R(128), R(128)); else if (x == 95) st(0x80 | R(16), R(128), 0);
    if (set.alone && R(40) == 0) S.want = 0; ms((int)R(40)); }
  H_keys = 0; H_btn = 0; ms(100); st(0xFC, 0, 0); L_run = 0; ms(300); S.want = 0; { uint32_t f = 0; (void)f; stop(); } ms(300); H_keys = 0; ms(100);
  CHECK(!stuck(), "%d notes left on after the fuzz", stuck()); CHECK(!H_drop, "%u messages dropped", H_drop);
  for (i = 0; i < NT; i++) CHECK(track_ok(&trk[i]), "track %d out of range", i);
  printf("fuzz: %d notes, %d offs without a note, %d realtime sent\n", ons, offbad, rt_out);
  puts(fails ? "FAILED" : "all passed"); return fails != 0; }
