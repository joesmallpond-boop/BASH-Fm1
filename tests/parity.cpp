// the firmware's acid engine against BASH!'s own core: the same notes for the same seed
#include "bash/Sequencer.h"
#include <cstdio>
#include <cmath>
extern "C" { typedef struct { unsigned char active, accent, slide, nch, bass_on; int note, vel, ch[6], bass; float gate; } acid_t;
void fw_key(int root, unsigned mask); void fw_acid(acid_t*, unsigned i, unsigned seed, int algo, float d, float t, float g, float a, float j, int base, int lock, const unsigned char* h, int nh);
unsigned fw_groove(unsigned seed, unsigned i, int cells, float d, float t); unsigned fw_dir(unsigned m, unsigned len, int dir, unsigned seed); unsigned fw_mask(int s); }
using namespace bash;
int main() {
  static const Algorithm A[6] = {Algorithm::CoreAcidV1, Algorithm::CoreAcidV2, Algorithm::Counterpoint, Algorithm::Arpeggiator, Algorithm::DedicatedBass, Algorithm::Chords};
  long n = 0, bad = 0; const unsigned char held[4] = {48, 51, 55, 60};
  for (unsigned c = 0; c < 6000; ++c) {
    uint64_t r = mix64(c + 99); int al = c % 6, sc = (r >> 8) % 15, root = (r >> 16) % 12;
    SequencerParams p; p.algorithm = A[al]; p.density = ((r >> 20) % 101) * 0.01f; p.type = ((r >> 30) % 101) * 0.01f; p.gate = (1 + (r >> 38) % 40) * 0.05f;
    p.accentAmount = ((r >> 44) % 101) * 0.01f; p.jazz = ((r >> 50) % 101) * 0.01f; p.baseNote = 30 + (r >> 57) % 12; p.scaleLock = c % 7 != 0;
    p.heldCount = 4; for (int i = 0; i < 4; ++i) p.held[i] = held[i];
    p.length = 1 + (r >> 5) % 64;
    unsigned seed = (unsigned) mix64(c); Pattern pat(seed); Scale s(root, sc); fw_key(root, fw_mask(sc));
    for (unsigned i = 0; i < 128; ++i) {
      StepData x = pat.step(i, p, s); acid_t y; fw_acid(&y, i, seed, al, p.density, p.type, p.gate, p.accentAmount, p.jazz, p.baseNote, p.scaleLock, held, 4);
      bool ok = x.active == !!y.active && x.note == y.note && x.accent == !!y.accent && x.slide == !!y.slide && x.velocity == y.vel && std::fabs(x.gate - y.gate) < 1e-4f && x.chordExtra == y.nch && x.bassActive == !!y.bass_on && (!x.bassActive || x.bassNote == y.bass);
      for (int k = 0; k < x.chordExtra; ++k) ok = ok && x.chord[k] == y.ch[k];
      for (int d = 0; d < 4; ++d) { p.direction = (Direction) d; ok = ok && pat.indexForPosition(i, p) == fw_dir(i, p.length, d, seed); }
      ++n; if (!ok && ++bad < 6) printf("algo %d step %u: note %d/%d act %d/%d ch %d/%d gate %f/%f vel %d/%d\n", al, i, x.note, y.note, x.active, y.active, x.chordExtra, y.nch, x.gate, y.gate, x.velocity, y.vel);
    }
  }
  long gb = 0; for (unsigned c = 0; c < 500; ++c) { SequencerParams p; p.drumTrack = true; p.sliceMode = SliceMode::Groove; p.sliceCount = 16; p.windowSize = 1 + c % 8; p.density = (c % 101) * .01f; p.type = (c * 7 % 101) * .01f; Pattern pat(c); Scale s(0, 0);
    for (unsigned i = 0; i < 32; ++i) { StepData x = pat.generate(i, p, s); unsigned m = 0; if (x.active) { m |= 1u << x.slice; for (int k = 0; k < x.chordExtra; ++k) m |= 1u << (x.chord[k] - 36); } if (m != fw_groove(c, i, 1 + c % 8, p.density, p.type)) ++gb; } }
  printf("acid: %ld steps compared, %ld differ; groove: 16000 steps, %ld differ\n", n, bad, gb); return bad || gb;
}
