#include "platstub.h"
#include "app.c"
void h_out(uint32_t p) { (void)p; }
void fw_key(int r, unsigned m) { key_set(r, m); }
unsigned fw_mask(int s) { return SCALE[s].mask; }
void fw_acid(acid_t *a, unsigned i, unsigned seed, int al, float d, float t, float g, float ac, float j, int base, int lock, const uint8_t *h, int nh) { acid_gen(a, i, seed, al, d, t, g, ac, j, base, &KEY, lock, h, nh); }
unsigned fw_groove(unsigned s, unsigned i, int c, float d, float t) { return groove(s, i, c, d, t); }
unsigned fw_dir(unsigned m, unsigned l, int d, unsigned s) { return dir_step(m, l, d, s); }
