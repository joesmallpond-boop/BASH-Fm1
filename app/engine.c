/* SPDX-License-Identifier: MPL-2.0 */
/* BASH SEQ engine. app_tick (1 kHz, timer interrupt) reads MIDI in, follows Live's clock (or runs its own), and
 * plays eight tracks, each on one of ten sequencers.
 *
 *   time      192 parts a quarter note ("subticks"), 8 to a MIDI clock. Everything is worked out from the song
 *             position, so a jump in Live's arrangement lands every track in the right place.
 *   mode      ABLETON (the default): start, stop, position and tempo are Live's, the notes go out over USB, and the FM-1
 *             is silent. Nothing of ours is ever sent as clock or transport.
 *             STANDALONE: the FM-1's own tempo, key and sounds (synth.c), and nothing goes out over USB.
 *   key       in ABLETON mode root and scale come from the "BASH SEQ Key Link" Max for Live device as four
 *             controllers, on any channel: CC 102 root, 103 / 104 the scale's 12 bits, 105 a check of the three. */

#define NT 8                             /* tracks */
#define NS 64                            /* steps a track */
#define PPQ 192u
#define SPC 8u                           /* subticks a MIDI clock */

enum { M_STEP, M_ACID, M_ORBIT, M_SERIA, M_EUCLID, M_DRUMS, M_METRO, M_CARTES, M_TURING, M_ARP, NM };
static const char *const MODE_NAME[NM] = {"STEP", "ACID", "ORBIT", "SERIA", "EUCLID", "DRUMS", "METRO", "CARTES",
                                          "TURING", "ARP"};

/* ---------------------------------------------------------------- parameters --- */
enum { F_NUM, F_SGN, F_PCT, F_LIST, F_NOTE, F_ONOFF, F_CC };
typedef struct { const char *name; int8_t lo, hi, def; uint8_t fmt; const char *const *list; } param_t;

static const char *const L_DIR[] = {"FWD", "REV", "PING", "RAND"};
static const char *const L_ALGO[] = {"ACID 1", "ACID 2", "CNTRPT", "ARP", "BASS", "CHORDS"};
static const char *const L_HARM[] = {"SINGLE", "5TH", "OCTAVE", "TRIAD", "SUS4", "7TH", "9TH"};
static const char *const L_PHR[] = {"FLAT", "UP", "DOWN", "TRI", "ZIGZAG", "LEAP", "WAVE", "RANDOM"};
static const char *const L_RTIME[] = {"1/2", "1/3", "1/4", "1/6", "1/8", "1 STEP"};
static const char *const L_FORM[] = {"PRIME", "RETRO", "INVERT", "RET-INV", "CYCLE"};
static const char *const L_TONES[] = {"IN KEY", "12-TONE"};
static const char *const L_BARS[] = {"NEVER", "1 BAR", "2 BARS", "4 BARS", "8 BARS"};
static const char *const L_SGATE[] = {"REST", "ONCE", "REPEAT", "HOLD"};
static const char *const L_PATH[] = {"X-Y", "SNAKE", "SPIRAL", "DIAG", "RANDOM"};
static const char *const L_ORDER[] = {"UP", "DOWN", "UPDOWN", "CONVRG", "RANDOM", "CHORD"};
static const char *const L_RATE[] = {"1/1", "1/2", "1/4", "1/4T", "1/8D", "1/8", "1/8T", "1/16D", "1/16", "1/16T",
                                     "1/32", "1/32T"};
static const uint16_t RATE_ST[] = {768, 384, 192, 128, 144, 96, 64, 72, 48, 32, 24, 16};
static const char *const L_SHAPE[] = {"SINE", "TRI", "SAW UP", "SAW DN", "SQUARE", "S+H"};
static const char *const L_LRATE[] = {"8 BAR", "4 BAR", "2 BAR", "1 BAR", "1/2", "1/4", "1/8", "1/16"};
static const uint16_t LRATE_ST[] = {6144, 3072, 1536, 768, 384, 192, 96, 48};
static const char *const L_SOUND[] = {"AUTO", "SAW", "TRI", "DRUMS"};
static const char *const L_COND[] = {"ALWAYS", "10%", "25%", "33%", "50%", "66%", "75%", "90%", "1:2", "2:2", "1:3",
                                     "2:3", "3:3", "1:4", "2:4", "3:4", "4:4", "1:8", "1ST", "NOT 1ST"};
#define NCOND 20

#define P_(n, lo, hi, d, f) {n, lo, hi, d, f, 0}
#define PL(n, l, d) {n, 0, (int8_t)(sizeof(l) / sizeof((l)[0]) - 1), d, F_LIST, l}
#define PX {0, 0, 0, 0, 0, 0}
enum { ST_LEN, ST_DIR, ST_ROT, ST_PROB };
enum { AC_ALGO, AC_DENS, AC_TYPE, AC_LEN, AC_GATE, AC_ACC, AC_JAZZ, AC_DIR };
enum { OR_STEPS, OR_PULSES, OR_ROT, OR_PROB, OR_PITCH, OR_HARM, OR_VOICE, OR_RANGE, OR_PHRASE, OR_REP, OR_TIME, OR_PACE,
       OR_SUS, OR_ACC, OR_RAMP, OR_RAND };
enum { SE_LEN, SE_FORM, SE_RANGE, SE_TONES, SE_STEPS, SE_PULSES, SE_ROT, SE_CHORD, SE_RESET, SE_GATE, SE_ACC, SE_PROB };
enum { EU_LANE, EU_STEPS, EU_PULSES, EU_ROT, EU_NOTE, EU_PROB, EU_ACC, EU_GATE };
enum { DR_DENS, DR_CHAOS, DR_KIT, DR_BASE, DR_LEN, DR_ACC, DR_GATE };
enum { ME_STAGE, ME_PITCH, ME_PULSES, ME_GATE, ME_STAGES, ME_DIR, ME_SLIDE, ME_RATCH };
enum { CA_XR, CA_YR, CA_PATH, CA_GATE, CA_CELL, CA_NOTE, CA_ON, CA_PROB };
enum { TU_LEN, TU_CHG, TU_RANGE, TU_DENS, TU_GATE, TU_ACC };
enum { AR_ORDER, AR_OCT, AR_STEPS, AR_PULSES, AR_ROT, AR_GATE, AR_ACC, AR_HOLD };
static const param_t PM[NM][16] = {
    {P_("LENGTH", 1, 64, 16, F_NUM), PL("DIR", L_DIR, 0), P_("ROTATE", 0, 63, 0, F_NUM), P_("CHANCE", 0, 100, 100, F_PCT)},
    {PL("ALGO", L_ALGO, 0), P_("DENSITY", 0, 100, 60, F_PCT), P_("TYPE", 0, 100, 0, F_PCT), P_("LENGTH", 1, 64, 16, F_NUM),
     P_("GATE", 1, 40, 10, F_NUM), P_("ACCENT", 0, 100, 60, F_PCT), P_("JAZZ", 0, 100, 0, F_PCT), PL("DIR", L_DIR, 0)},
    {P_("STEPS", 1, 16, 16, F_NUM), P_("PULSES", 0, 16, 5, F_NUM), P_("ROTATE", 0, 15, 0, F_NUM),
     P_("CHANCE", 0, 100, 100, F_PCT), P_("PITCH", -14, 14, 0, F_SGN), PL("HARMONY", L_HARM, 0),
     P_("VOICING", 0, 6, 0, F_NUM), P_("RANGE", 0, 14, 4, F_NUM), PL("PHRASE", L_PHR, 3), P_("REPEATS", 0, 7, 0, F_NUM),
     PL("TIME", L_RTIME, 0), P_("PACE", -5, 5, 0, F_SGN), P_("SUSTAIN", 5, 100, 50, F_PCT),
     P_("ACCENT", 0, 100, 30, F_PCT), P_("RAMP", -5, 5, -2, F_SGN), P_("RANDOM", 0, 100, 0, F_PCT)},
    {P_("ROW LEN", 1, 12, 8, F_NUM), PL("FORM", L_FORM, 0), P_("RANGE", 1, 4, 2, F_NUM), PL("TONES", L_TONES, 0),
     P_("STEPS", 1, 16, 16, F_NUM), P_("PULSES", 0, 16, 8, F_NUM), P_("ROTATE", 0, 15, 0, F_NUM), PL("CHORD", L_HARM, 0),
     PL("RESET", L_BARS, 0), P_("GATE", 5, 100, 50, F_PCT), P_("ACCENT", 0, 100, 25, F_PCT),
     P_("CHANCE", 0, 100, 100, F_PCT)},
    {P_("LANE", 1, 8, 1, F_NUM), P_("STEPS", 1, 32, 16, F_NUM), P_("PULSES", 0, 32, 4, F_NUM), P_("ROTATE", 0, 31, 0, F_NUM),
     P_("NOTE", 0, 127, 36, F_NOTE), P_("CHANCE", 0, 100, 100, F_PCT), P_("ACCENT", 0, 100, 20, F_PCT),
     P_("GATE", 5, 100, 50, F_PCT)},
    {P_("DENSITY", 0, 100, 45, F_PCT), P_("CHAOS", 0, 100, 0, F_PCT), P_("KIT", 1, 8, 6, F_NUM),
     P_("1ST NOTE", 0, 120, 36, F_NOTE), P_("LENGTH", 1, 64, 16, F_NUM), P_("ACCENT", 0, 100, 25, F_PCT),
     P_("GATE", 5, 100, 40, F_PCT)},
    {P_("STAGE", 1, 8, 1, F_NUM), P_("PITCH", -14, 21, 0, F_SGN), P_("PULSES", 1, 8, 2, F_NUM), PL("GATE", L_SGATE, 1),
     P_("STAGES", 1, 8, 8, F_NUM), PL("DIR", L_DIR, 0), P_("SLIDE", 0, 1, 0, F_ONOFF), P_("RATCHET", 1, 4, 1, F_NUM)},
    {PL("X RATE", L_RATE, 8), PL("Y RATE", L_RATE, 2), PL("PATH", L_PATH, 0), P_("GATE", 5, 100, 50, F_PCT),
     P_("CELL", 1, 16, 1, F_NUM), P_("NOTE", -14, 21, 0, F_SGN), P_("CELL ON", 0, 1, 1, F_ONOFF),
     P_("CHANCE", 0, 100, 100, F_PCT)},
    {P_("LENGTH", 2, 16, 8, F_NUM), P_("CHANGE", 0, 100, 15, F_PCT), P_("RANGE", 1, 21, 9, F_NUM),
     P_("DENSITY", 0, 100, 70, F_PCT), P_("GATE", 5, 100, 50, F_PCT), P_("ACCENT", 0, 100, 25, F_PCT)},
    {PL("ORDER", L_ORDER, 0), P_("OCTAVES", 1, 4, 2, F_NUM), P_("STEPS", 1, 16, 16, F_NUM), P_("PULSES", 1, 16, 16, F_NUM),
     P_("ROTATE", 0, 15, 0, F_NUM), P_("GATE", 5, 100, 50, F_PCT), P_("ACCENT", 0, 100, 20, F_PCT),
     P_("HOLD", 0, 1, 0, F_ONOFF)},
};
/* every track, whatever its mode */
enum { C_CH, C_RATE, C_OCT, C_LOCK, C_SWING, C_HUMAN, C_VEL, C_GATEX, C_CC, C_SHAPE, C_LRATE, C_DEPTH,
       C_SOUND, C_CUT, C_DEC, C_LEVEL, NC };
static const param_t PC[NC] = {
    P_("CHANNEL", 1, 16, 1, F_NUM), PL("RATE", L_RATE, 8), P_("OCTAVE", -3, 4, 0, F_SGN), P_("KEYLOCK", 0, 1, 1, F_ONOFF),
    P_("SWING", 0, 75, 0, F_PCT), P_("HUMAN", 0, 100, 0, F_PCT), P_("VELOCITY", 1, 127, 100, F_NUM),
    P_("GATE X", 10, 100, 100, F_PCT), P_("MOD CC", 0, 119, 0, F_CC), PL("SHAPE", L_SHAPE, 0), PL("SPEED", L_LRATE, 3),
    P_("DEPTH", 0, 127, 64, F_NUM), PL("SOUND", L_SOUND, 0), P_("CUTOFF", -50, 50, 0, F_SGN), P_("DECAY", 1, 100, 33, F_NUM),
    P_("LEVEL", 0, 100, 80, F_NUM)};

/* ---------------------------------------------------------------------- state --- */
#define S_ON 0x80u                       /* step_t a: on, accent, slide, gate 0..15 (16ths of a step, less one) */
#define S_ACC 0x40u
#define S_SLD 0x20u
typedef struct { uint8_t note, vel, a, b; } step_t;     /* b: ratchets - 1 (bits 0-1), condition (bits 2-6) */
typedef struct { int8_t pitch; uint8_t pulses, gate, flags; } stage_t;   /* flags: slide, ratchets - 1 << 1 */
typedef struct { uint8_t len, hits, rot, note; } lane_t;
typedef struct {
    uint32_t seed;
    uint32_t lockm[2], lockv[2];         /* ACID: steps held on or off by hand, whatever the seed says */
    uint8_t mode, mute, lmute;           /* lmute: EUCLID / DRUMS lanes muted */
    int8_t c[NC];
    uint8_t rsv;
    int8_t p[NM][16];
    step_t st[NS];
    stage_t sg[8];
    lane_t ln[8];
    int8_t cell[16];
    uint16_t cellon;
    int8_t row[12];
    uint8_t rsv2[2];
} track_t;
static track_t trk[NT];

typedef struct {
    uint32_t magic;
    uint8_t alone, slot, rsv[2];         /* alone: STANDALONE, else ABLETON */
    uint8_t root, scale;                 /* STANDALONE's key */
    uint16_t bpm;                        /* and tempo */
} settings_t;
#define SET_MAGIC 0x33534253u
#define PRJ_MAGIC 0x34534253u
static settings_t set;

typedef struct { uint32_t at, len; uint8_t note, vel, slide; } ev_t;     /* one note: when and how long, in subticks */
#define NQ 48
#define NH 16
static struct {
    ev_t q[NQ];                          /* notes to come */
    uint8_t nq, nh;
    struct { uint8_t note, ch; uint32_t off; } h[NH];     /* notes on */
    uint8_t pool[16], np;                /* ARP: the notes held, low to high */
    uint8_t down[16], nd;                /* and those physically down now (the rest is HOLD's) */
    uint32_t reg, reg_n;                 /* TURING: the register, and the step it is for */
    int32_t last_step;                   /* the screen's playhead: a step, stage, cell or row index; -1 */
    uint8_t lit;                         /* counts notes: the screen's activity light */
    uint8_t cc_sent, flush;
} rt[NT];

static struct {
    volatile uint8_t want;               /* the mode asked for: app_tick changes over once every note is off */
    uint8_t want_ms;
    volatile uint8_t run, off;           /* off: PLAY has silenced the output */
    uint8_t wait;                        /* the next clock is the position itself (after start, continue, a jump) */
    uint32_t clk;                        /* the song position in MIDI clocks */
    uint32_t next;                       /* the next subtick to play */
    uint32_t t_last, period;             /* Live's clock: the last one's time, their spacing (1/24 us) */
    uint8_t have, alive;                 /* a clock seen; ms since, in 4s (255: none) */
    uint32_t phase;                      /* the internal clock */
    uint32_t t_ms;
    uint32_t live_ms;                    /* when the key last came from Live, 0 never */
    uint8_t cc[3];
    volatile uint8_t key_new;
} S;

/* --------------------------------------------------------------------- random --- */
/* BASH!'s random numbers, bit for bit (bash/Rng.h): a pure function of (seed, index, salt). The 64-bit multiply is made
 * of 16 x 16 ones: the FM-1's compiler has trouble with 64-bit multiplies (felucca-bsp docs/CPU.md) */
static uint32_t mulhi32(uint32_t a, uint32_t b)
{
    uint32_t al = a & 0xFFFFu, ah = a >> 16, bl = b & 0xFFFFu, bh = b >> 16;
    uint32_t t = al * bl, m = ah * bl + (t >> 16), k = al * bh + (m & 0xFFFFu);
    return ah * bh + (m >> 16) + (k >> 16);
}
typedef struct { uint32_t l, h; } u64_t;
static u64_t mul64(u64_t a, uint32_t bh, uint32_t bl)
{
    u64_t r;
    r.l = a.l * bl;
    r.h = mulhi32(a.l, bl) + a.l * bh + a.h * bl;
    return r;
}
static u64_t mix64(u64_t z)
{
    uint32_t l = z.l + 0x7F4A7C15u;
    z.h += 0x9E3779B9u + (l < 0x7F4A7C15u);
    z.l = l;
    l = z.l ^ (z.l >> 30 | z.h << 2);
    z.h ^= z.h >> 30;
    z.l = l;
    z = mul64(z, 0xBF58476Du, 0x1CE4E5B9u);
    l = z.l ^ (z.l >> 27 | z.h << 5);
    z.h ^= z.h >> 27;
    z.l = l;
    z = mul64(z, 0x94D049BBu, 0x133111EBu);
    l = z.l ^ (z.l >> 31 | z.h << 1);
    z.h ^= z.h >> 31;
    z.l = l;
    return z;
}
static uint32_t hash3h(uint32_t seed, uint32_t index, uint32_t salt)     /* the hash's upper 32 bits */
{
    u64_t z;
    z.l = salt;
    z.h = 0;
    z = mix64(z);
    z.l ^= index;
    z = mix64(z);
    z.l ^= seed;
    return mix64(z).h;
}
static uint32_t hash3l(uint32_t seed, uint32_t index, uint32_t salt)
{
    u64_t z;
    z.l = salt;
    z.h = 0;
    z = mix64(z);
    z.l ^= index;
    z = mix64(z);
    z.l ^= seed;
    return mix64(z).l;
}
static float unitf(uint32_t seed, uint32_t i, uint32_t salt) { return (float)(hash3h(seed, i, salt) >> 8) * (1.0f / 16777216.0f); }
static uint32_t uni(uint32_t seed, uint32_t i, uint32_t salt, uint32_t n) { return hash3h(seed, i, salt) % n; }
static int chance(uint32_t seed, uint32_t i, uint32_t salt, int pct) { return pct >= 100 || (int)uni(seed, i, salt, 100) < pct; }

enum { sa_rhythm = 0x1001, sa_rhythmJitter, sa_pitchPick, sa_pitchChaos, sa_pitchChaosRange, sa_chromatic,
       sa_chromaticAmount, sa_octaveUp, sa_octaveDown, sa_accent, sa_slide, sa_gateVar, sa_direction, sa_reseed,
       sa_slicePick, sa_sliceChaos, sa_harmony, sa_harmonyChaos, sa_chordRhythm, sa_chordExtra, sa_bassRhythm,
       sa_bassPick, sa_arpPick, sa_arpChaos, sa_grooveJitter, sa_grooveChaos, sa_jitter, sa_motifChaos,
       sa_prob = 0x2001, sa_hvel, sa_rnd, sa_flip, sa_dice };

/* ------------------------------------------------------------------------ key --- */
#define NSCALES 15
static const struct { const char *name; uint16_t mask; } SCALE[NSCALES] = {
    {"MINOR", 0x5AD}, {"MAJOR", 0xAB5}, {"DORIAN", 0x6AD}, {"PHRYG", 0x5AB}, {"LYDIAN", 0xAD5}, {"MIXO", 0x6B5},
    {"LOCRIAN", 0x56B}, {"H.MINOR", 0x9AD}, {"M.MINOR", 0xAAD}, {"PHR.DOM", 0x5B3}, {"MIN PENT", 0x4A9},
    {"MAJ PENT", 0x295}, {"BLUES", 0x4E9}, {"WHOLE", 0x555}, {"CHROMA", 0xFFF}};

static int fdiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
static int pmod(int a, int b) { int m = a % b; return m < 0 ? m + b : m; }

typedef struct { uint8_t root, n, iv[12]; uint16_t mask; } key_t_;
static key_t_ CHROMA = {0, 12, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}, 0xFFF};
static key_t_ KEY;                       /* the key in use */

static void key_set(int root, uint32_t mask)
{
    uint32_t f, i;
    key_t_ k;
    mask = (mask & 0xFFFu) | 1u;
    k.root = (uint8_t)pmod(root, 12);
    k.mask = (uint16_t)mask;
    k.n = 0;
    for (i = 0; i < 12u; i++)
        k.iv[i] = 0;
    for (i = 0; i < 12u; i++)
        if (mask >> i & 1u)
            k.iv[k.n++] = (uint8_t)i;
    f = plat_lock();
    KEY = k;
    CHROMA.root = k.root;                /* (its notes are all notes; its root is the key's) */
    S.key_new = 1;
    plat_unlock(f);
}
static int key_live(void) { return !set.alone && S.live_ms; }
static void key_manual(void) { if (!key_live()) key_set(set.root, SCALE[set.scale % NSCALES].mask); }

static int k_deg(const key_t_ *k, int d) { return fdiv(d, k->n) * 12 + k->iv[pmod(d, k->n)]; }
static int k_has(const key_t_ *k, int note) { return k->mask >> pmod(note - k->root, 12) & 1; }
static int k_quant(const key_t_ *k, int note)
{
    int d;
    if (k_has(k, note))
        return note;
    for (d = 1; d < 12; d++) {
        if (k_has(k, note - d))
            return note - d;
        if (k_has(k, note + d))
            return note + d;
    }
    return note;
}
static int k_step(const key_t_ *k, int note, int degs)
{
    int rel = k_quant(k, note) - k->root, pc = pmod(rel, 12), i, idx = 0;
    for (i = 0; i < k->n; i++)
        if (k->iv[i] == pc) {
            idx = i;
            break;
        }
    return k->root + fdiv(rel, 12) * 12 + k_deg(k, idx + degs);
}
static const key_t_ *t_key(const track_t *t) { return t->c[C_LOCK] ? &KEY : &CHROMA; }
static int t_base(const track_t *t) { return 36 + (KEY.root > 6 ? KEY.root - 12 : KEY.root) + 12 * t->c[C_OCT]; }

/* ----------------------------------------------------------------- BASH! acid --- */
/* the generative engine of BASH! (core/src/Sequencer.cpp, Pattern::generate), the same notes for the same seed */
typedef struct { uint8_t active, accent, slide, nch, bass_on; int note, vel, ch[6], bass; float gate; } acid_t;
typedef struct { int8_t s; uint8_t w; } wt_t;
static const float G_ACID[16] = {0.00f, 0.80f, 0.45f, 0.70f, 0.20f, 0.85f, 0.40f, 0.65f, 0.10f, 0.90f, 0.50f, 0.60f, 0.25f, 0.75f, 0.35f, 0.55f};
static const float G_BASS[16] = {0.00f, 0.70f, 0.20f, 0.75f, 0.05f, 0.70f, 0.25f, 0.75f, 0.02f, 0.70f, 0.20f, 0.75f, 0.08f, 0.70f, 0.30f, 0.80f};
static const float G_CHORD[16] = {0.05f, 0.90f, 0.60f, 0.35f, 0.85f, 0.80f, 0.25f, 0.90f, 0.15f, 0.90f, 0.30f, 0.50f, 0.85f, 0.80f, 0.40f, 0.95f};
static const float G_CPB[16] = {0.00f, 0.85f, 0.45f, 0.80f, 0.20f, 0.85f, 0.50f, 0.80f, 0.10f, 0.85f, 0.50f, 0.80f, 0.25f, 0.85f, 0.55f, 0.90f};
static const wt_t W_V1[] = {{0, 6}, {12, 3}, {7, 2}, {3, 1}, {10, 1}, {5, 1}, {2, 1}, {-2, 1}, {0, 0}};
static const wt_t W_V2[] = {{0, 8}, {12, 3}, {7, 3}, {-5, 1}, {10, 1}, {0, 0}};
static const wt_t W_BASS[] = {{0, 10}, {12, 3}, {7, 2}, {10, 1}, {0, 0}};
static const wt_t W_WILD[] = {{0, 2}, {3, 1}, {5, 1}, {7, 2}, {10, 1}, {12, 2}, {-5, 1}, {0, 0}};
static const wt_t W_PROG[] = {{0, 4}, {5, 2}, {3, 2}, {4, 2}, {1, 1}, {2, 1}, {0, 0}};
static int pickw(const wt_t *p, float u)
{
    int tot = 0, i, x;
    for (i = 0; p[i].w; i++)
        tot += p[i].w;
    x = (int)(u * (float)tot);
    for (i = 0; p[i].w; i++) {
        if (x < p[i].w)
            return p[i].s;
        x -= p[i].w;
    }
    return p[0].s;
}
static float clf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float prio(const float *g, uint32_t seed, uint32_t i, float t, float ja, uint32_t s1, uint32_t s2)
{
    float a = clf(g[i % 16u] + (unitf(seed, i, s1) - 0.5f) * ja, 0.0f, 0.999f);
    return a * (1.0f - t) + unitf(seed, i, s2) * t;
}
static void sort_i(int *a, int n)
{
    int i, j;
    for (i = 1; i < n; i++)
        for (j = i; j > 0 && a[j - 1] > a[j]; j--) {
            int x = a[j];
            a[j] = a[j - 1];
            a[j - 1] = x;
        }
}
static int cl7(int n) { return n < 0 ? 0 : n > 127 ? 127 : n; }
static int accvel(int acc, float amt) { float v = acc ? 90.0f + amt * 37.0f : 90.0f - amt * 20.0f; return clamp((int)(v + 0.5f), 1, 127); }

static void acid_gen(acid_t *s, uint32_t i, uint32_t seed, int algo, float density, float t, float gate, float accent,
                     float jazz, int base, const key_t_ *k, int lock, const uint8_t *held, int nheld)
{
    static const uint8_t PROG[8][4] = {{0, 5, 3, 4}, {0, 4, 5, 3}, {1, 4, 0, 0}, {5, 3, 0, 4},
                                       {0, 3, 4, 3}, {0, 2, 5, 3}, {3, 4, 2, 5}, {0, 5, 1, 4}};
    int j, semis;
    s->active = s->accent = s->slide = s->nch = s->bass_on = 0;
    s->note = base;
    s->bass = 0;
    s->gate = 0.5f;
    if (algo == 4) {                                                     /* dedicated bass */
        s->active = prio(G_BASS, seed, i, t * 0.5f, 0.15f, sa_rhythmJitter, sa_rhythm) < density;
        semis = pickw(W_BASS, unitf(seed, i, sa_pitchPick));
        if (unitf(seed, i, sa_pitchChaos) < t * 0.6f)
            semis = pickw(W_WILD, unitf(seed, i, sa_pitchChaosRange));
        s->note = k_quant(k, base + semis);
        s->accent = unitf(seed, i, sa_accent) < (i % 4u == 0u ? 0.5f : 0.1f) + 0.2f * t;
        s->slide = unitf(seed, i, sa_slide) < 0.05f + 0.1f * t;
        s->gate = clf(gate, 0.05f, 2.0f);
    } else if (algo == 3) {                                              /* arpeggiator over the held notes */
        s->active = nheld > 0 && prio(G_ACID, seed, i, t, 0.35f, sa_rhythmJitter, sa_rhythm) < density;
        if (nheld > 0) {
            int x = (int)(i % (uint32_t)nheld);
            if (t > 0.33f && (i / (uint32_t)nheld) % 2u == 1u)
                x = nheld - 1 - x;
            if (unitf(seed, i, sa_arpChaos) < t)
                x = (int)uni(seed, i, sa_arpPick, (uint32_t)nheld);
            s->note = held[x];
        }
        s->accent = unitf(seed, i, sa_accent) < 0.22f + 0.2f * t;
        s->slide = unitf(seed, i, sa_slide) < 0.12f + 0.15f * t;
        s->gate = clf(gate * (1.0f + (unitf(seed, i, sa_gateVar) - 0.5f) * t), 0.05f, 2.0f);
    } else if (algo == 2) {                                              /* counterpoint: chords and a bass line */
        uint32_t bar = i / 16u, half = i / 8u;
        int fast = unitf(seed, half, sa_harmonyChaos) < t * 0.5f, bass;
        int deg = pickw(W_PROG, unitf(seed, fast ? half + (1u << 16) : bar, sa_harmony));
        int root = k_step(k, base + 12, deg);
        s->note = root;
        s->ch[0] = k_step(k, root, 2);
        s->ch[1] = k_step(k, root, 4);
        s->nch = 2;
        if (unitf(seed, bar, sa_chordExtra) < 0.15f + 0.5f * t) {
            s->ch[2] = k_step(k, root, 6);
            s->nch = 3;
        }
        s->active = prio(G_CHORD, seed, i, t, 0.3f, sa_chordRhythm, sa_rhythm) < density;
        s->bass_on = prio(G_CPB, seed, i, t, 0.3f, sa_bassRhythm, sa_rhythm + 77) < density
                     && (!s->active || unitf(seed, i, sa_bassPick + 5) < 0.25f + t * 0.5f);
        bass = k_step(k, base, deg);
        if (bass > base + 7)
            bass -= 12;
        if (unitf(seed, i, sa_bassPick) < 0.12f + 0.3f * t)
            bass = k_step(k, bass, 4);
        s->bass = bass;
        s->accent = unitf(seed, i, sa_accent) < 0.15f + 0.2f * t;
        s->gate = clf(gate * 1.5f, 0.05f, 2.0f);
    } else if (algo == 5) {                                              /* chord progressions */
        uint32_t clen = t < 0.34f ? 16u : t < 0.67f ? 8u : 4u, ci = i / clen, in = i % clen;
        int deg = PROG[uni(seed, 0, sa_harmony, 8)][ci % 4u], first = in == 0u, root, center = base + 19;
        int dg[7], nd = 0, nt[7], nn = 0, up[7], nu = 0, rootless, bass, m;
        float left = (float)(clen - in);
#define CR(q) unitf(seed, ci * 31u + (q), sa_chordExtra)
        if (unitf(seed, ci, sa_harmonyChaos) < t * 0.35f)
            deg = pickw(W_PROG, unitf(seed, ci, sa_harmony + 3));
        if (jazz > 0.5f && ci % 4u == 3u && unitf(seed, ci, sa_harmony + 9) < jazz - 0.3f)
            deg = 4;
        s->active = first ? density > 0.05f
                          : prio(G_CHORD, seed, i, t, 0.3f, sa_chordRhythm, sa_rhythm) < (density - 0.35f) * 1.5f;
        s->gate = clf(gate * 2.0f * left * clf(1.0f - density, 0.15f, 1.0f), 0.25f, left);
        root = k_step(k, base + 12, deg);
        dg[nd++] = 0;
        dg[nd++] = 2;
        dg[nd++] = 4;
        if (CR(1) < jazz * 1.5f)
            dg[nd++] = 6;
        if (jazz > 0.3f && CR(2) < jazz * 1.1f)
            dg[nd++] = 8;
        if (jazz > 0.55f && CR(3) < jazz)
            dg[nd++] = CR(4) < 0.6f ? 12 : 10;
        if (CR(5) < jazz * 0.35f)
            dg[1] = CR(6) < 0.5f ? 3 : 1;
        for (j = 0; j < nd; j++)
            nt[nn++] = k_step(k, root, dg[j]);
        if (jazz > 0.82f && nn > 3 && CR(7) < (jazz - 0.8f) * 3.0f)
            nt[nn - 1] += CR(8) < 0.5f ? -1 : 1;
        rootless = jazz > 0.45f && nn >= 4 && CR(9) < jazz;
        for (j = rootless ? 1 : 0; j < nn; j++) {
            int x = nt[j];
            while (x < center - 5)
                x += 12;
            while (x >= center + 9)
                x -= 12;
            up[nu++] = x;
        }
        sort_i(up, nu);
        for (j = m = 0; j < nu; j++)
            if (!m || up[m - 1] != up[j])
                up[m++] = up[j];
        nu = m;
        if (jazz > 0.35f && nu >= 4 && CR(10) < jazz) {
            up[nu - 2] -= 12;
            sort_i(up, nu);
        }
#undef CR
        bass = root;
        while (bass > base + 7)
            bass -= 12;
        m = rootless || jazz > 0.2f;
        s->note = m ? bass : up[0];
        for (j = m ? 0 : 1; j < nu && s->nch < 6; j++)
            s->ch[s->nch++] = up[j];
        s->accent = first && unitf(seed, i, sa_accent) < 0.3f;
    } else {                                                             /* core acid, V1 and V2 */
        int v2 = algo == 1;
        s->active = prio(G_ACID, seed, i, t, 0.35f, sa_rhythmJitter, sa_rhythm) < density;
        semis = pickw(v2 ? W_V2 : W_V1, unitf(seed, i, sa_pitchPick));
        semis = k_quant(k, base + semis) - base;
        if (unitf(seed, i, sa_pitchChaos) < t)
            semis = v2 ? -5 + (int)uni(seed, i, sa_pitchChaosRange, 18) : -12 + (int)uni(seed, i, sa_pitchChaosRange, 37);
        if (!v2 && unitf(seed, i, sa_chromatic) < t * 0.5f) {
            int am = 1 + (int)uni(seed, i, sa_chromaticAmount, 6);
            semis += uni(seed, i, sa_chromaticAmount + 99, 2) == 0u ? am : -am;
        }
        if (unitf(seed, i, sa_octaveUp) < (v2 ? 0.06f : 0.12f + 0.2f * t))
            semis += 12;
        if (!v2 && unitf(seed, i, sa_octaveDown) < 0.05f + 0.1f * t)
            semis -= 12;
        s->note = base + semis;
        s->accent = unitf(seed, i, sa_accent) < 0.22f + 0.2f * t;
        s->slide = unitf(seed, i, sa_slide) < (v2 ? 0.12f : 0.18f) + 0.15f * t;
        s->gate = clf(gate * (1.0f + (unitf(seed, i, sa_gateVar) - 0.5f) * t), 0.05f, 2.0f);
    }
    if (lock && algo != 3) {
        s->note = k_quant(k, s->note);
        s->bass = k_quant(k, s->bass);
    }
    s->note = cl7(s->note);
    s->bass = cl7(s->bass);
    for (j = 0; j < s->nch; j++)
        s->ch[j] = cl7(s->ch[j]);
    s->vel = accvel(s->accent, accent);
}

/* BASH!'s Groove: one rhythm role a cell, up to four hits a step -> the cells that hit, as bits */
static const uint8_t ROLE[8][16] = {     /* hundredths */
    {0, 95, 70, 90, 35, 95, 75, 85, 10, 95, 60, 90, 40, 95, 65, 80}, {95, 98, 95, 90, 5, 95, 90, 75, 95, 98, 92, 90, 5, 90, 85, 70},
    {10, 55, 15, 60, 12, 55, 15, 60, 10, 55, 15, 60, 12, 55, 15, 65}, {95, 95, 25, 95, 95, 95, 30, 95, 95, 95, 25, 95, 95, 95, 30, 95},
    {90, 80, 85, 45, 90, 70, 85, 60, 90, 75, 50, 85, 90, 65, 85, 55}, {85, 90, 60, 90, 80, 90, 85, 50, 85, 90, 70, 90, 80, 90, 85, 60},
    {95, 85, 90, 80, 95, 85, 90, 70, 95, 85, 90, 80, 95, 85, 90, 60}, {90, 95, 85, 95, 90, 95, 85, 95, 90, 95, 85, 95, 90, 95, 75, 95}};
static uint32_t groove(uint32_t seed, uint32_t i, int cells, float density, float t)
{
    uint32_t m = 0;
    int r, n = 0;
    for (r = 0; r < cells && n < 4; r++) {
        float a = clf((float)ROLE[r][i % 16u] * 0.01f + (unitf(seed, i * 8u + (uint32_t)r, sa_grooveJitter) - 0.5f) * 0.2f, 0.0f, 0.999f);
        if (a * (1.0f - t) + unitf(seed, i * 8u + (uint32_t)r, sa_grooveChaos) * t < density) {
            m |= 1u << r;
            n++;
        }
    }
    return m;
}

/* -------------------------------------------------------------- shared helpers --- */
static int euc(int i, int n, int k, int rot)     /* k hits spread over n steps: is step i one? */
{
    if (k <= 0 || n <= 0)
        return 0;
    if (k >= n)
        return 1;
    return pmod(i - rot, n) * k % n < k;
}
static uint32_t euc_count(uint32_t s, int n, int k, int rot)     /* the hits in steps 0 .. s - 1 */
{
    uint32_t c = 0, i, r = s % (uint32_t)n;
    if (k > n)
        k = n;
    for (i = 0; i < r; i++)
        c += (uint32_t)euc((int)i, n, k, rot);
    return s / (uint32_t)n * (uint32_t)(k > 0 ? k : 0) + c;
}
static uint32_t dir_step(uint32_t m, uint32_t len, int dir, uint32_t seed)
{
    uint32_t r;
    if (len < 2u)
        return 0;
    switch (dir) {
    case 1: return len - 1u - m % len;
    case 2:
        r = m % (2u * len - 2u);
        return r < len ? r : 2u * len - 2u - r;
    case 3: {                                    /* (64-bit hash % len, as BASH! has it) */
        uint32_t h = hash3h(seed, m, sa_direction), l = hash3l(seed, m, sa_direction), w = 65536u % len;
        w = w * w % len;                         /* 2^32 mod len */
        return (h % len * w + l % len) % len;
    }
    default: return m % len;
    }
}
static int cond_ok(int c, uint32_t seed, uint32_t n, uint32_t cyc)
{
    static const uint8_t PC_[8] = {100, 10, 25, 33, 50, 66, 75, 90};
    static const uint8_t AB[10][2] = {{0, 2}, {1, 2}, {0, 3}, {1, 3}, {2, 3}, {0, 4}, {1, 4}, {2, 4}, {3, 4}, {0, 8}};
    if (c < 8)
        return chance(seed, n, sa_prob, PC_[c]);
    if (c < 18)
        return cyc % AB[c - 8][1] == AB[c - 8][0];
    return c == 18 ? cyc == 0u : cyc != 0u;
}
/* a chord on scale degree d: HARMONY's shape, then VOICING lifts the lowest notes by octaves, one at a time */
static int chord(const key_t_ *k, int base, int d, int harm, int voice, int *out)
{
    static const int8_t H[7][5] = {{0, -1}, {0, 4, -1}, {0, 7, -1}, {0, 2, 4, -1}, {0, 3, 4, -1}, {0, 2, 4, 6, -1}, {0, 2, 4, 6, 8}};
    static const int8_t HC[7][5] = {{0, -1}, {0, 7, -1}, {0, 12, -1}, {0, 3, 7, -1}, {0, 5, 7, -1}, {0, 3, 7, 10, -1}, {0, 3, 7, 10, 14}};
    int n = 0, i;
    for (i = 0; i < 5 && (k->n == 12 ? HC : H)[harm][i] >= 0; i++) {
        int o = (k->n == 12 ? HC : H)[harm][i];
        out[n++] = base + (harm == 2 && i ? k_deg(k, d) + 12 : k_deg(k, d + o));
    }
    for (i = 0; i < voice; i++)
        out[i % n] += 12;
    return n;
}
/* PHRASE: a melody of 16 pulses, -8 .. 8, scaled by RANGE */
static int phrase(int shape, uint32_t k, uint32_t seed)
{
    static const int8_t T[8][16] = {{0}, {0, 1, 2, 3, 4, 5, 6, 7, 8, 1, 2, 3, 4, 5, 6, 7},
        {8, 7, 6, 5, 4, 3, 2, 1, 0, 7, 6, 5, 4, 3, 2, 1}, {0, 2, 4, 6, 8, 6, 4, 2, 0, -2, -4, -6, -8, -6, -4, -2},
        {0, 5, 2, 7, 3, 8, 4, 6, 0, 5, 1, 6, 3, 7, 2, 4}, {0, 8, 0, 4, 0, 8, 2, 6, 0, 8, 0, 4, -4, 8, 2, 6},
        {0, 3, 5, 7, 8, 7, 5, 3, 0, -3, -5, -7, -8, -7, -5, -3}, {0}};
    return shape == 7 ? (int)uni(seed, k % 16u, sa_rnd, 17) - 8 : T[shape][k % 16u];
}

static void push(int ti, uint32_t at, uint32_t len, int note, int vel, int slide)
{
    ev_t *e;
    int x = trk[ti].c[C_HUMAN];
    if (note < 0 || note > 127 || rt[ti].nq >= NQ)
        return;
    vel = vel * trk[ti].c[C_VEL] / 100;
    if (x)
        vel += ((int)uni(trk[ti].seed, at + (uint32_t)note, sa_hvel, 41) - 20) * x / 100;
    e = &rt[ti].q[rt[ti].nq++];
    e->at = at;
    e->len = len < 2u ? 2u : len;
    e->note = (uint8_t)note;
    e->vel = (uint8_t)clamp(vel, 1, 127);
    e->slide = (uint8_t)slide;
}
static uint32_t gl(const track_t *t, uint32_t L, int pct)    /* a gate of pct % of a step, scaled by GATE X */
{
    return L * (uint32_t)pct / 100u * (uint32_t)t->c[C_GATEX] / 100u;
}

/* ------------------------------------------------------------------ the modes --- */
static void acid_at(const track_t *t, int ti, uint32_t i, acid_t *a)     /* pattern step i, the hand's locks applied */
{
    const int8_t *p = t->p[M_ACID];
    acid_gen(a, i, t->seed, p[AC_ALGO], (float)p[AC_DENS] * 0.01f, (float)p[AC_TYPE] * 0.01f, (float)p[AC_GATE] * 0.05f,
             (float)p[AC_ACC] * 0.01f, (float)p[AC_JAZZ] * 0.01f, t_base(t), &KEY, t->c[C_LOCK], rt[ti].pool, rt[ti].np);
    if (i < 64u && t->lockm[i >> 5] >> (i & 31u) & 1u)
        a->active = t->lockv[i >> 5] >> (i & 31u) & 1u;
}
static int step_plays(const track_t *t, uint32_t n)          /* STEP: does track step n sound? (chance and conditions too) */
{
    const int8_t *p = t->p[M_STEP];
    uint32_t len = (uint32_t)p[ST_LEN], i = (dir_step(n, len, p[ST_DIR], t->seed) + (uint32_t)p[ST_ROT]) % len;
    const step_t *s = &t->st[i];
    return (s->a & S_ON) && chance(t->seed, n, sa_prob + 7, p[ST_PROB]) && cond_ok(s->b >> 2 & 31, t->seed, n, n / len);
}
static void metro_at(const track_t *t, uint32_t n, int *stage, int *pulse)     /* METRO: which stage, which pulse of it */
{
    const int8_t *p = t->p[M_METRO];
    uint32_t ns = (uint32_t)p[ME_STAGES], per = p[ME_DIR] == 2 && ns > 1u ? 2u * ns - 2u : ns, tot = 0, i, r, cyc;
    for (i = 0; i < per; i++)
        tot += t->sg[dir_step(i, ns, p[ME_DIR] == 3 ? 0 : p[ME_DIR], 0)].pulses;
    if (!tot)
        tot = 1;
    r = n % tot;
    cyc = n / tot;
    for (i = 0; i < per; i++) {
        uint32_t s = dir_step(i, ns, p[ME_DIR] == 3 ? 0 : p[ME_DIR], 0);
        if (r < t->sg[s].pulses) {               /* RAND: the stages' lengths in order, their pitches shuffled */
            *stage = p[ME_DIR] == 3 ? (int)uni(t->seed, cyc * 8u + s, sa_direction, ns) : (int)s;
            *pulse = (int)r;
            return;
        }
        r -= t->sg[s].pulses;
    }
    *stage = *pulse = 0;
}
static int cart_cell(const track_t *t, uint32_t pos, uint32_t n)
{
    static const uint8_t SPIRAL[16] = {0, 1, 2, 3, 7, 11, 15, 14, 13, 12, 8, 4, 5, 6, 10, 9};
    static const uint8_t DIAG[16] = {0, 1, 4, 8, 5, 2, 3, 6, 9, 12, 13, 10, 7, 11, 14, 15};
    const int8_t *p = t->p[M_CARTES];
    uint32_t x = pos / RATE_ST[p[CA_XR]], y = pos / RATE_ST[p[CA_YR]];
    switch (p[CA_PATH]) {
    case 1: return (int)(x / 4u % 4u * 4u + (x / 4u & 1u ? 3u - x % 4u : x % 4u));
    case 2: return SPIRAL[x % 16u];
    case 3: return DIAG[x % 16u];
    case 4: return (int)uni(t->seed, n, sa_rnd, 16);
    default: return (int)(y % 4u * 4u + x % 4u);
    }
}
/* SERIA: the row's running sum after k + 1 intervals (in scale steps, or semitones in 12-TONE), wrapped into RANGE */
static int row_iv(const track_t *t, int len, int form, int i)
{
    int v = t->row[form & 1 ? len - 1 - i : i];
    return form & 2 ? -v : v;
}
static int seria_deg(const track_t *t, uint32_t k, int span)
{
    const int8_t *p = t->p[M_SERIA];
    int len = p[SE_LEN], i, sum = 0, tot = 0, form = p[SE_FORM];
    uint32_t cyc = k / (uint32_t)len, in = k % (uint32_t)len;
    for (i = 0; i < len; i++)
        tot += t->row[i];
    if (form == 4) {                             /* CYCLE: prime, retro, inversion, both: the four sum to nothing */
        form = (int)(cyc % 4u);
        sum = form == 1 || form == 3 ? tot : form == 2 ? 2 * tot : 0;
    } else {
        sum = pmod((form & 2 ? -tot : tot), span) * (int)(cyc % (uint32_t)span);
    }
    for (i = 0; i <= (int)in; i++)
        sum += row_iv(t, len, form, i);
    return pmod(sum, span);
}
static uint32_t turing_reg(int ti, uint32_t n)               /* TURING: the register at step n */
{
    const track_t *t = &trk[ti];
    const int8_t *p = t->p[M_TURING];
    uint32_t len = (uint32_t)p[TU_LEN], m = (1u << len) - 1u, r;
    if (rt[ti].reg_n == n)
        return rt[ti].reg & m;
    if (rt[ti].reg_n + 1u != n || !n) {
        rt[ti].reg = hash3h(t->seed, 0, sa_rnd);             /* a jump, or the top: back to the seed's own loop */
        r = rt[ti].reg & m;
        rt[ti].reg = n % len ? (r << (n % len) | r >> (len - n % len)) & m : r;
    } else {
        r = rt[ti].reg & m;
        r = (r << 1 | r >> (len - 1u)) & m;
        if (chance(t->seed, n, sa_flip, p[TU_CHG]) && p[TU_CHG])
            r ^= 1u;
        rt[ti].reg = r;
    }
    rt[ti].reg_n = n;
    return rt[ti].reg & m;
}

/* track ti's step n begins at subtick `pos` (at: with swing and feel): its notes into the queue */
static void gen(int ti, uint32_t n, uint32_t pos, uint32_t at, uint32_t L)
{
    const track_t *t = &trk[ti];
    const int8_t *p = t->p[t->mode];
    const key_t_ *k = t_key(t);
    int base = t_base(t), i, j, c[8], nc;
    uint32_t seed = t->seed;
    switch (t->mode) {
    case M_STEP: {
        uint32_t len = (uint32_t)p[ST_LEN], x = (dir_step(n, len, p[ST_DIR], seed) + (uint32_t)p[ST_ROT]) % len, r, d, l;
        const step_t *s = &t->st[x];
        int nt, sl;
        rt[ti].last_step = (int32_t)x;
        if (!step_plays(t, n))
            return;
        nt = s->note + 12 * t->c[C_OCT];
        if (t->c[C_LOCK])
            nt = k_quant(&KEY, nt);
        sl = (s->a & S_SLD) && step_plays(t, n + 1u);
        r = (s->b & 3u) + 1u;
        d = L / r;
        for (i = 0; i < (int)r; i++) {
            l = gl(t, d, ((s->a & 15) + 1) * 100 / 16);
            if (sl && i == (int)r - 1)
                l = d + 2u;
            push(ti, at + (uint32_t)i * d, l, nt, (s->a & S_ACC) ? clamp(s->vel + 27, 1, 127) : s->vel, sl);
        }
        return;
    }
    case M_ACID: {
        uint32_t x = dir_step(n, (uint32_t)p[AC_LEN], p[AC_DIR], seed), l;
        acid_t a, b;
        rt[ti].last_step = (int32_t)x;
        acid_at(t, ti, x, &a);
        l = (uint32_t)(a.gate * (float)L) * (uint32_t)t->c[C_GATEX] / 100u;
        if (a.active) {
            if (a.slide) {
                acid_at(t, ti, dir_step(n + 1u, (uint32_t)p[AC_LEN], p[AC_DIR], seed), &b);
                a.slide = b.active;
            }
            push(ti, at, a.slide ? L + 2u : l, a.note, a.vel, a.slide);
            for (i = 0; i < a.nch; i++)
                push(ti, at, l, a.ch[i], a.vel, 0);
        }
        if (a.bass_on)
            push(ti, at, l, a.bass, a.vel, 0);
        return;
    }
    case M_ORBIT: {
        static const uint8_t RD[6] = {2, 3, 4, 6, 8, 1};
        int st = p[OR_STEPS], s = (int)(n % (uint32_t)st), deg, acc, reps = p[OR_REP];
        uint32_t o = euc_count(n, st, p[OR_PULSES], p[OR_ROT]), when = 0, gap = L / RD[p[OR_TIME]], len;
        rt[ti].last_step = s;
        if (!euc(s, st, p[OR_PULSES], p[OR_ROT]) || !chance(seed, n, sa_prob, p[OR_PROB]))
            return;
        deg = p[OR_PITCH] + phrase(p[OR_PHRASE], o, seed) * p[OR_RANGE] / 8;
        if (p[OR_RAND] && chance(seed, n, sa_rnd + 40, p[OR_RAND]))
            deg += (int)uni(seed, n, sa_rnd + 41, 9) - 4;
        nc = chord(k, base + 12, deg, p[OR_HARM], p[OR_VOICE], c);
        acc = 90 - p[OR_ACC] * 20 / 100;
        if (euc(s, st, (p[OR_PULSES] + 2) / 3, p[OR_ROT]))   /* accents: every third pulse or so, evenly spread */
            acc = 90 + p[OR_ACC] * 37 / 100;
        len = gl(t, reps ? gap : L, p[OR_SUS]);
        for (j = 0; j <= reps; j++) {
            int v = clamp(acc + acc * p[OR_RAMP] * j / 40, 1, 127);
            for (i = 0; i < nc; i++)
                push(ti, at + when, len, c[i], v, 0);
            when += gap;
            gap = gap * (uint32_t)(20 - p[OR_PACE]) / 20u;     /* PACE: the repeats speed up (+) or slow down (-) */
            if (gap < 3u)
                gap = 3u;
        }
        return;
    }
    case M_SERIA: {
        static const uint8_t RB[5] = {0, 1, 2, 4, 8};
        int st = p[SE_STEPS], s, deg;
        uint32_t m = n, o;
        const key_t_ *kk = p[SE_TONES] ? &CHROMA : k;
        if (p[SE_RESET]) {
            uint32_t per = RB[p[SE_RESET]] * 768u / L;
            if (per)
                m = n % per;
        }
        s = (int)(m % (uint32_t)st);
        o = euc_count(m, st, p[SE_PULSES], p[SE_ROT]);
        if (!euc(s, st, p[SE_PULSES], p[SE_ROT]))
            return;
        rt[ti].last_step = (int32_t)(o % (uint32_t)p[SE_LEN]);
        if (!chance(seed, n, sa_prob, p[SE_PROB]))
            return;
        deg = seria_deg(t, o, kk->n * p[SE_RANGE]);
        nc = chord(kk, base + 12, deg, p[SE_CHORD], 0, c);
        for (i = 0; i < nc; i++)
            push(ti, at, gl(t, L, p[SE_GATE]), c[i], chance(seed, o, sa_accent, p[SE_ACC]) && p[SE_ACC] ? 120 : 88, 0);
        return;
    }
    case M_EUCLID:
        rt[ti].last_step = (int32_t)(n % t->ln[p[EU_LANE] - 1].len);
        for (i = 0; i < 8; i++) {
            const lane_t *l = &t->ln[i];
            uint32_t h = n * 8u + (uint32_t)i;
            if ((t->lmute >> i & 1) || !euc((int)(n % l->len), l->len, l->hits, l->rot) || !chance(seed, h, sa_prob, p[EU_PROB]))
                continue;
            push(ti, at, gl(t, L, p[EU_GATE]), l->note, p[EU_ACC] && chance(seed, h, sa_accent, p[EU_ACC]) ? 122 : 88, 0);
        }
        return;
    case M_DRUMS: {
        uint32_t x = n % (uint32_t)p[DR_LEN], m = groove(seed, x, p[DR_KIT], (float)p[DR_DENS] * 0.01f, (float)p[DR_CHAOS] * 0.01f);
        rt[ti].last_step = (int32_t)x;
        for (i = 0; i < 8; i++)
            if ((m >> i & 1u) && !(t->lmute >> i & 1))
                push(ti, at, gl(t, L, p[DR_GATE]), p[DR_BASE] + i,
                     p[DR_ACC] && chance(seed, x * 8u + (uint32_t)i, sa_accent, p[DR_ACC]) ? 122 : 88, 0);
        return;
    }
    case M_METRO: {
        int s, u, nt, s2, u2, hit;
        const stage_t *g;
        uint32_t r, d, l;
        metro_at(t, n, &s, &u);
        rt[ti].last_step = s;
        g = &t->sg[s];
        hit = g->gate == 2 || (g->gate != 0 && u == 0);
        if (!hit)
            return;
        nt = base + 12 + k_deg(k, g->pitch);
        metro_at(t, n + 1u, &s2, &u2);
        r = g->gate == 3 ? 1u : (uint32_t)(g->flags >> 1 & 3) + 1u;
        d = L / r;
        for (i = 0; i < (int)r; i++) {
            l = gl(t, d, 50);
            if (g->gate == 3)
                l = gl(t, L * g->pulses, 95);
            if ((g->flags & 1) && i == (int)r - 1)                       /* SLIDE: tied into what follows */
                l = (g->gate == 1 ? d + L * (uint32_t)(g->pulses - 1) : g->gate == 3 ? L * g->pulses : d) + 2u;
            push(ti, at + (uint32_t)i * d, l, nt, u == 0 && i == 0 ? 105 : 85, g->flags & 1);
        }
        return;
    }
    case M_CARTES: {
        int x = cart_cell(t, pos, n);
        rt[ti].last_step = x;
        if (!(t->cellon >> x & 1) || !chance(seed, n, sa_prob, p[CA_PROB]))
            return;
        push(ti, at, gl(t, L, p[CA_GATE]), base + 12 + k_deg(k, t->cell[x]), (x & 3) == 0 ? 105 : 88, 0);
        return;
    }
    case M_TURING: {
        uint32_t r = turing_reg(ti, n), len = (uint32_t)p[TU_LEN], v, g;
        rt[ti].last_step = (int32_t)(n % len);
        v = (r * 0x9E3779B1u) >> 24;                                     /* the pattern of bits -> a pitch, and a gate */
        g = (r * 0x85EBCA77u) >> 24;
        if ((int)(g * 100u >> 8) >= p[TU_DENS])
            return;
        push(ti, at, gl(t, L, p[TU_GATE]), base + 12 + k_deg(k, (int)(v * (uint32_t)p[TU_RANGE] >> 8)),
             (int)((r * 0xC2B2AE3Du >> 24) * 100u >> 8) < p[TU_ACC] ? 120 : 88, 0);
        return;
    }
    case M_ARP: {
        int st = p[AR_STEPS], s = (int)(n % (uint32_t)st), np = rt[ti].np, tot = np * p[AR_OCT], x, v;
        uint32_t o = euc_count(n, st, p[AR_PULSES], p[AR_ROT]), l = gl(t, L, p[AR_GATE]);
        rt[ti].last_step = s;
        if (!np || !euc(s, st, p[AR_PULSES], p[AR_ROT]))
            return;
        v = p[AR_ACC] && chance(seed, n, sa_accent, p[AR_ACC]) ? 120 : 88;
#define ARPN(q) (rt[ti].pool[(q) % np] + 12 * ((q) / np + t->c[C_OCT]))
        if (p[AR_ORDER] == 5) {
            for (i = 0; i < np; i++)
                push(ti, at, l, ARPN(i) + 12 * (int)(o % (uint32_t)p[AR_OCT]), v, 0);
            return;
        }
        x = (int)(o % (uint32_t)tot);
        if (p[AR_ORDER] == 1)
            x = tot - 1 - x;
        else if (p[AR_ORDER] == 2)
            x = (int)dir_step(o, (uint32_t)tot, 2, 0);
        else if (p[AR_ORDER] == 3)
            x = x & 1 ? tot - 1 - x / 2 : x / 2;
        else if (p[AR_ORDER] == 4)
            x = (int)uni(seed, o, sa_arpPick, (uint32_t)tot);
        push(ti, at, l, ARPN(x), v, 0);
#undef ARPN
        return;
    }
    }
}

/* ---------------------------------------------------------------- notes out --- */
static void mout(uint32_t st, uint32_t d1, uint32_t d2) { plat_midi_send(st >> 4 | st << 8 | d1 << 16 | d2 << 24, TO_USB); }
static int t_ch(int ti) { return trk[ti].c[C_CH] - 1; }
static uint32_t out_room(void) { return set.alone ? 64u : plat_midi_out_room(TO_USB); }      /* (no cable needed) */
static void nout(int ti, int ch, int note, int vel, int slide)   /* a note on, or off (vel 0): to Live, or to our own sounds */
{
    const track_t *t = &trk[ti];
    int s = t->c[C_SOUND];
    if (!set.alone) {
        mout((vel ? 0x90u : 0x80u) | (uint32_t)ch, (uint32_t)note, (uint32_t)vel);
        return;
    }
    if (!s)                                      /* AUTO: drums for the drum sequencers, the saw for the acid ones */
        s = t->mode == M_EUCLID || t->mode == M_DRUMS ? 3 : t->mode == M_ACID || t->mode == M_STEP ? 1 : 2;
    syn_note(ti, note, vel, s - 1, slide, t->c[C_CUT], t->c[C_DEC], t->c[C_LEVEL]);
}

static void note_off_at(int ti, int i)           /* held note i of the track goes off, now */
{
    nout(ti, rt[ti].h[i].ch, rt[ti].h[i].note, 0, 0);
    rt[ti].h[i] = rt[ti].h[--rt[ti].nh];
}
static void track_off(int ti)                    /* silence: what the USB queue has no room for now, app_tick sends next */
{
    rt[ti].nq = 0;
    while (rt[ti].nh && out_room())
        note_off_at(ti, 0);
    rt[ti].flush = rt[ti].nh != 0;
}
static void all_off(void) { int i; for (i = 0; i < NT; i++) track_off(i); }

static void note_on_ev(int ti, const ev_t *e)
{
    int i, ch = t_ch(ti);
    if (S.off || trk[ti].mute)
        return;
    for (i = 0; i < rt[ti].nh; i++)
        if (rt[ti].h[i].note == e->note) {
            if (rt[ti].h[i].off > e->at && rt[ti].h[i].ch == ch && rt[ti].h[i].off - e->at <= 2u) {
                rt[ti].h[i].off = e->at + e->len;        /* a slide into the same note is a tie */
                return;
            }
            note_off_at(ti, i);
            break;
        }
    if (rt[ti].nh >= NH)
        note_off_at(ti, 0);
    if (out_room() < 8u)         /* never at the cost of a note off */
        return;
    nout(ti, ch, e->note, e->vel, e->slide);
    i = rt[ti].nh++;
    rt[ti].h[i].note = e->note;
    rt[ti].h[i].ch = (uint8_t)ch;
    rt[ti].h[i].off = e->at + e->len;
    rt[ti].lit++;
}

static void lfo(int ti, uint32_t pos)
{
    const int8_t *c = trk[ti].c;
    uint32_t len = LRATE_ST[c[C_LRATE]], ph, v;
    if (!c[C_CC] || S.off || trk[ti].mute) {
        syn_mod[ti] = 0;
        return;
    }
    if (pos % 4u)
        return;
    ph = pos % len * 256u / len;
    switch (c[C_SHAPE]) {
    case 0: {                                    /* a sine out of two parabolas */
        int x = (int)(ph & 127u) - 64;
        int y = 127 - x * x * 127 / 4096;
        v = (uint32_t)(ph < 128u ? 127 + y : 127 - y) >> 1;
        break;
    }
    case 1: v = ph < 128u ? ph : 255u - ph; break;
    case 2: v = ph >> 1; break;
    case 3: v = 127u - (ph >> 1); break;
    case 4: v = ph < 128u ? 127u : 0u; break;
    default: v = hash3h(trk[ti].seed, pos / len, sa_rnd + 9) >> 25; break;
    }
    v = (uint32_t)clamp(64 + ((int)v - 64) * c[C_DEPTH] / 127, 0, 127);
    if (set.alone) {                             /* STANDALONE: whatever the controller, it moves the filter */
        syn_mod[ti] = (int8_t)((int)v - 64);
        return;
    }
    if (v != rt[ti].cc_sent && plat_midi_out_room(TO_USB) > 24u) {
        mout(0xB0u | (uint32_t)t_ch(ti), (uint32_t)c[C_CC], v);
        rt[ti].cc_sent = (uint8_t)v;
    }
}

static void subtick(uint32_t pos)
{
    int ti, i;
    for (ti = 0; ti < NT; ti++) {
        const track_t *t = &trk[ti];
        uint32_t L = t->mode == M_CARTES ? RATE_ST[t->p[M_CARTES][CA_XR]] : RATE_ST[t->c[C_RATE]];
        for (i = 0; i < rt[ti].nh;)
            if ((int32_t)(pos - rt[ti].h[i].off) >= 0 && out_room())
                note_off_at(ti, i);
            else
                i++;
        if (pos % L == 0u) {
            uint32_t n = pos / L, d = 0;
            if (n & 1u)
                d = L * (uint32_t)t->c[C_SWING] / 200u;
            if (t->c[C_HUMAN])
                d += L * uni(t->seed, n, sa_jitter, 100) / 100u * (uint32_t)t->c[C_HUMAN] / 500u;
            gen(ti, n, pos, pos + d, L);
        }
        for (i = 0; i < rt[ti].nq;)
            if ((int32_t)(pos - rt[ti].q[i].at) >= 0) {
                ev_t e = rt[ti].q[i];
                int j;
                for (j = i; j < rt[ti].nq - 1; j++)
                    rt[ti].q[j] = rt[ti].q[j + 1];
                rt[ti].nq--;
                note_on_ev(ti, &e);
            } else {
                i++;
            }
        lfo(ti, pos);
    }
}
static void run_to(uint32_t target)              /* every subtick up to target, that one too */
{
    int guard = 64;
    while ((int32_t)(target - S.next) >= 0 && guard--)
        subtick(S.next++);
}

/* ------------------------------------------------------------------ transport --- */
static void locate(uint32_t clk)
{
    int i;
    all_off();
    S.clk = clk;
    S.next = clk * SPC;
    S.wait = 1;
    for (i = 0; i < NT; i++)
        rt[i].reg_n = 0xFFFFFFF0u;
}
static void stop(void)
{
    int i;
    S.run = 0;
    all_off();
    for (i = 0; i < NT; i++)
        rt[i].last_step = -1;
}
#define PER_MIN 100000u                          /* 24 clocks a beat: 600 bpm .. */
#define PER_MAX 3000000u                         /* .. 20 bpm, in 1/24 us */
static void clock_in(uint32_t t)
{
    uint32_t d = t - S.t_last;
    if (S.have && S.alive < 125u) {
        if (d >= PER_MIN && d <= PER_MAX) {
            int32_t e = (int32_t)d - (int32_t)S.period;
            if (!S.period || e > (int32_t)(S.period >> 3) || -e > (int32_t)(S.period >> 3))
                S.period = d;                    /* the first, or the tempo jumped */
            else
                S.period = (uint32_t)((int32_t)S.period + e / 16);
        }
    }
    S.t_last = t;
    S.have = 1;
    S.alive = 0;
    if (!S.run)
        return;
    if (S.wait)
        S.wait = 0;                              /* this clock is the position itself */
    else
        S.clk++;
    run_to(S.clk * SPC);
}
static uint32_t live_bpm10(void)                 /* Live's tempo as its clock has it, x 10; 0 not known */
{
    return S.period && S.alive < 255u ? (600000000u + S.period / 2u) / S.period : 0u;
}

static void pool_add(int ti, int n)
{
    int i, j;
    if (rt[ti].np >= 16 || rt[ti].nd >= 16)
        return;
    if (!rt[ti].nd && trk[ti].p[M_ARP][AR_HOLD])
        rt[ti].np = 0;                           /* HOLD: a new chord takes the old one's place */
    rt[ti].down[rt[ti].nd++] = (uint8_t)n;
    for (i = 0; i < rt[ti].np && rt[ti].pool[i] < n; i++)
        ;
    if (i < rt[ti].np && rt[ti].pool[i] == n)
        return;
    for (j = rt[ti].np++; j > i; j--)
        rt[ti].pool[j] = rt[ti].pool[j - 1];
    rt[ti].pool[i] = (uint8_t)n;
}
static void pool_keep_down(int ti)
{
    int i, j, k = 0;
    for (i = 0; i < rt[ti].np; i++)
        for (j = 0; j < rt[ti].nd; j++)
            if (rt[ti].down[j] == rt[ti].pool[i]) {
                rt[ti].pool[k++] = rt[ti].pool[i];
                break;
            }
    rt[ti].np = (uint8_t)k;
}
static void pool_del(int ti, int n)
{
    int i;
    for (i = 0; i < rt[ti].nd; i++)
        if (rt[ti].down[i] == n) {
            rt[ti].down[i] = rt[ti].down[--rt[ti].nd];
            break;
        }
    if (!trk[ti].p[M_ARP][AR_HOLD])
        pool_keep_down(ti);
}

static void midi_in(uint32_t pkt, uint32_t t24)
{
    uint32_t st = pkt >> 8 & 0xFFu, d1 = pkt >> 16 & 0x7Fu, d2 = pkt >> 24 & 0x7Fu;
    int i;
    if (st == 0xF8u && !set.alone) {
        clock_in(t24);
    } else if (st == 0xFAu && !set.alone) {
        locate(0);
        S.run = 1;
        S.alive = 0;
    } else if (st == 0xFBu && !set.alone) {
        if (!S.run) {
            uint32_t c = S.clk;
            if (!S.wait)
                c++;                             /* paused, not moved: go on with the clock after the last */
            locate(c);
        }
        S.run = 1;
        S.alive = 0;
    } else if (st == 0xFCu && !set.alone) {
        stop();
    } else if (st == 0xF2u && !set.alone) {
        locate((d1 | d2 << 7) * 6u);
    } else if ((st & 0xF0u) == 0xB0u && d1 >= 102u && d1 <= 105u) {      /* the key, from the Max for Live device */
        if (d1 < 105u)
            S.cc[d1 - 102u] = (uint8_t)d2;
        else if (d2 == ((S.cc[0] ^ S.cc[1] ^ S.cc[2] ^ 0x55u) & 0x7Fu) && S.cc[0] < 12u && (S.cc[1] & 1u)) {
            uint32_t m = S.cc[1] | (uint32_t)S.cc[2] << 7;
            S.live_ms = plat_ms() | 1u;
            if (!set.alone && (KEY.root != S.cc[0] || KEY.mask != m))
                key_set(S.cc[0], m);
        }
    } else if ((st & 0xF0u) == 0x90u || (st & 0xF0u) == 0x80u) {         /* notes: the chord of an ARP on that channel */
        for (i = 0; i < NT; i++)
            if (t_ch(i) == (int)(st & 15u) && (trk[i].mode == M_ARP || (trk[i].mode == M_ACID && trk[i].p[M_ACID][AC_ALGO] == 3))) {
                pool_del(i, (int)d1);
                if ((st & 0xF0u) == 0x90u && d2)
                    pool_add(i, (int)d1);
            }
    }
}

static void mode_change(void)                    /* app_tick: stop, every note off where it was played, then the other mode */
{
    int i, left = 0;
    if (S.run)
        stop();
    for (i = 0; i < NT; i++) {
        track_off(i);
        left += rt[i].nh;
        syn_mod[i] = 0;
    }
    if (left && ++S.want_ms < 50u)               /* (50 ms: no computer is taking them) */
        return;
    for (i = 0; i < NT; i++)
        rt[i].nh = rt[i].flush = rt[i].np = rt[i].nd = 0;
    S.want_ms = 0;
    if (S.want) {                                /* on alone, in Live's tempo and key if there were any */
        uint32_t b = (live_bpm10() + 5u) / 10u;
        if (b >= 40u && b <= 250u)
            set.bpm = (uint16_t)b;
        if (S.live_ms) {
            set.root = KEY.root;
            for (i = 0; i < NSCALES; i++)
                if (SCALE[i].mask == KEY.mask)
                    set.scale = (uint8_t)i;
        }
    }
    set.alone = S.want;
    S.off = 0;
    S.wait = 1;
    S.clk = S.next = 0;
    S.live_ms = 0;                               /* ABLETON: the key waits for Live's next word (every 2 seconds) */
    if (set.alone)
        key_set(set.root, SCALE[set.scale].mask);
}

void app_tick(void)
{
    uint32_t pkt, f;
    int port, i;
    for (i = 0; i < NT; i++)
        if (rt[i].flush)
            track_off(i);
    if (S.want != set.alone)
        mode_change();
    while (plat_midi_in(&pkt, &port))
        midi_in(pkt, plat_midi_in_t24());
    if (++S.t_ms % 4u == 0u && S.alive < 255u)
        S.alive++;
    if (set.alone) {
        if (!S.run)
            return;
        S.phase += (uint32_t)set.bpm * PPQ;
        while (S.phase >= 60000u) {
            S.phase -= 60000u;
            run_to(S.next);
            S.clk = (S.next - 1u) / SPC;
        }
        return;
    }
    if (!S.run)
        return;
    if (S.alive > 200u) {                        /* 0.8 s without a clock: the cable, or Live, is gone */
        stop();
        return;
    }
    if (S.wait || !S.period)
        return;
    f = (plat_ticks24() - S.t_last) / (S.period / SPC + 1u);             /* between two clocks: by their spacing */
    run_to(S.clk * SPC + (f > SPC - 1u ? SPC - 1u : f));
}

/* ------------------------------------------------------------------ main loop --- */
static void eng_play(void)                       /* PLAY. With Live in charge it silences the FM-1, no more */
{
    uint32_t f = plat_lock();
    if (set.alone) {
        if (S.run) {
            stop();
        } else {
            locate(0);
            S.wait = 0;
            S.phase = 60000u;
            S.off = 0;
            S.run = 1;
        }
    } else {
        S.off = !S.off;
        if (S.off)
            all_off();
    }
    plat_unlock(f);
}
static void eng_mute(int ti)
{
    uint32_t f = plat_lock();
    trk[ti].mute ^= 1u;
    if (trk[ti].mute)
        track_off(ti);
    plat_unlock(f);
}
static void eng_mode(int ti, int m)
{
    uint32_t f = plat_lock();
    track_off(ti);
    trk[ti].mode = (uint8_t)m;
    rt[ti].last_step = -1;
    rt[ti].reg_n = 0xFFFFFFF0u;
    plat_unlock(f);
}

/* EUCLID's lanes and METRO's and CARTES's chosen stage or cell sit behind ordinary knobs */
static int p_get(const track_t *t, int i)
{
    const int8_t *p = t->p[t->mode];
    if (t->mode == M_EUCLID && i >= EU_STEPS && i <= EU_NOTE) {
        const lane_t *l = &t->ln[p[EU_LANE] - 1];
        return i == EU_STEPS ? l->len : i == EU_PULSES ? l->hits : i == EU_ROT ? l->rot : l->note;
    }
    if (t->mode == M_METRO) {
        const stage_t *g = &t->sg[p[ME_STAGE] - 1];
        switch (i) {
        case ME_PITCH: return g->pitch;
        case ME_PULSES: return g->pulses;
        case ME_GATE: return g->gate;
        case ME_SLIDE: return g->flags & 1;
        case ME_RATCH: return (g->flags >> 1 & 3) + 1;
        }
    }
    if (t->mode == M_CARTES && i == CA_NOTE)
        return t->cell[p[CA_CELL] - 1];
    if (t->mode == M_CARTES && i == CA_ON)
        return t->cellon >> (p[CA_CELL] - 1) & 1;
    return p[i];
}
static void p_put(track_t *t, int i, int v)
{
    int8_t *p = t->p[t->mode];
    const param_t *d = &PM[t->mode][i];
    uint32_t f;
    v = clamp(v, d->lo, d->hi);
    f = plat_lock();
    if (t->mode == M_EUCLID && i >= EU_STEPS && i <= EU_NOTE) {
        lane_t *l = &t->ln[p[EU_LANE] - 1];
        *(i == EU_STEPS ? &l->len : i == EU_PULSES ? &l->hits : i == EU_ROT ? &l->rot : &l->note) = (uint8_t)v;
    } else if (t->mode == M_METRO && (i == ME_PITCH || i == ME_PULSES || i == ME_GATE || i == ME_SLIDE || i == ME_RATCH)) {
        stage_t *g = &t->sg[p[ME_STAGE] - 1];
        if (i == ME_PITCH)
            g->pitch = (int8_t)v;
        else if (i == ME_PULSES)
            g->pulses = (uint8_t)v;
        else if (i == ME_GATE)
            g->gate = (uint8_t)v;
        else if (i == ME_SLIDE)
            g->flags = (uint8_t)((g->flags & ~1) | v);
        else
            g->flags = (uint8_t)((g->flags & 1) | (v - 1) << 1);
    } else if (t->mode == M_CARTES && i == CA_NOTE) {
        t->cell[p[CA_CELL] - 1] = (int8_t)v;
    } else if (t->mode == M_CARTES && i == CA_ON) {
        t->cellon = (uint16_t)((t->cellon & ~(1u << (p[CA_CELL] - 1))) | (uint32_t)v << (p[CA_CELL] - 1));
    } else {
        p[i] = (int8_t)v;
        if (t->mode == M_ARP && i == AR_HOLD && !v)
            pool_keep_down((int)(t - trk));
    }
    plat_unlock(f);
}

/* a new pattern for the track's mode, from a new seed: FX (all: the shape knobs too, the dice) */
static void eng_dice(int ti, int all)
{
    track_t *t = &trk[ti];
    uint32_t f = plat_lock(), s, i;
    track_off(ti);
    s = t->seed = hash3l(t->seed, plat_ticks24(), sa_reseed);
#define RN(k, n) ((int)uni(s, (uint32_t)(k), sa_dice, (uint32_t)(n)))
    t->lockm[0] = t->lockm[1] = 0;
    switch (t->mode) {
    case M_STEP:
        for (i = 0; i < NS; i++) {
            acid_t a;
            acid_gen(&a, i % 16u, s, 0, 0.62f, all ? 0.35f : 0.0f, 0.5f, 0.6f, 0.0f, 36 + (KEY.root > 6 ? KEY.root - 12 : KEY.root), &KEY, 1, 0, 0);
            t->st[i].note = (uint8_t)a.note;
            t->st[i].vel = 95;
            t->st[i].a = (uint8_t)((a.active ? S_ON : 0u) | (a.accent ? S_ACC : 0u) | (a.slide ? S_SLD : 0u) | 7u);
            t->st[i].b = (uint8_t)(all && RN(i + 100u, 12) == 0 ? 1 + RN(i + 200u, 3) : 0);
        }
        break;
    case M_SERIA:
        if (t->p[M_SERIA][SE_TONES]) {           /* a true twelve-tone row: each note once, as intervals round the row */
            uint8_t r[12];
            for (i = 0; i < 12; i++)
                r[i] = (uint8_t)i;
            for (i = 11; i > 0; i--) {
                uint32_t j = (uint32_t)RN(i, i + 1u);
                uint8_t x = r[i];
                r[i] = r[j];
                r[j] = x;
            }
            for (i = 0; i < 12; i++)
                t->row[i] = (int8_t)(r[i] - r[(i + 11) % 12]);
            t->p[M_SERIA][SE_LEN] = 12;
        } else {
            for (i = 0; i < 12; i++)
                t->row[i] = (int8_t)(RN(i, 9) - 4);
        }
        break;
    case M_EUCLID:
        for (i = 0; i < 8; i++) {
            t->ln[i].len = (uint8_t)(all ? 5 + RN(i + 20u, 12) : 16);
            t->ln[i].hits = (uint8_t)(i == 0 ? 3 + RN(1, 3) : 1 + RN(i, i == 2 ? 11 : 6));
            t->ln[i].rot = (uint8_t)(i == 0 ? 0 : RN(i + 40u, 16));
        }
        t->ln[1].len = 16;                       /* the snare keeps the backbeat */
        t->ln[1].hits = 2;
        t->ln[1].rot = 4;
        break;
    case M_METRO:
        for (i = 0; i < 8; i++) {
            t->sg[i].pitch = (int8_t)(RN(i, 3) ? RN(i + 8u, 8) : 0);
            t->sg[i].pulses = (uint8_t)(1 + RN(i + 16u, 4));
            t->sg[i].gate = (uint8_t)(RN(i + 24u, 6) == 0 ? 0 : 1 + RN(i + 32u, 3));
            t->sg[i].flags = (uint8_t)((RN(i + 40u, 5) == 0) | (all && RN(i + 48u, 5) == 0 ? 1 + RN(i + 56u, 3) : 0) << 1);
        }
        break;
    case M_CARTES:
        for (i = 0; i < 16; i++)
            t->cell[i] = (int8_t)(RN(i, 15) - 3);
        t->cellon = (uint16_t)(hash3h(s, 1, sa_dice) | hash3h(s, 2, sa_dice) | 1u);
        break;
    default:
        break;
    }
    if (all) {                                   /* the shape knobs: anything but lengths, notes, and what would silence it */
        int8_t *p = t->p[t->mode];
        for (i = 0; i < 16; i++) {
            const param_t *d = &PM[t->mode][i];
            int v;
            if (!d->name)
                continue;
            v = d->lo + RN(i + 300u, d->hi - d->lo + 1);
            switch (t->mode) {
            case M_ACID:
                if (i == AC_ALGO)
                    v = v == 3 ? 0 : v;
                else if (i == AC_DENS)
                    v = 35 + RN(i, 50);
                else if (i == AC_TYPE)
                    v = RN(i, 60);
                else if (i == AC_LEN)
                    v = 8 << RN(i, 3);
                else if (i == AC_GATE)
                    v = 5 + RN(i, 14);
                break;
            case M_ORBIT:
                if (i == OR_STEPS)
                    v = RN(i, 2) ? 16 : 7 + RN(i, 9);
                else if (i == OR_PULSES)
                    v = 3 + RN(i, 8);
                else if (i == OR_PROB)
                    v = 70 + RN(i, 31);
                else if (i == OR_PITCH)
                    v = RN(i, 8) - 3;
                else if (i == OR_REP)
                    v = RN(i, 2) ? 0 : 1 + RN(i, 4);
                else if (i == OR_RAND)
                    v = RN(i, 40);
                break;
            case M_SERIA:
                if (i == SE_LEN || i == SE_TONES)
                    continue;
                if (i == SE_STEPS)
                    v = 8 + RN(i, 9);
                else if (i == SE_PULSES)
                    v = 4 + RN(i, 7);
                else if (i == SE_PROB)
                    v = 80 + RN(i, 21);
                break;
            case M_DRUMS:
                if (i == DR_DENS)
                    v = 25 + RN(i, 45);
                else if (i == DR_CHAOS)
                    v = RN(i, 45);
                else if (i != DR_ACC)
                    continue;
                break;
            case M_CARTES:
                if (i == CA_XR)
                    v = 5 + RN(i, 6);
                else if (i == CA_YR)
                    v = 2 + RN(i, 6);
                else if (i == CA_PATH)
                    ;
                else
                    continue;
                break;
            case M_TURING:
                if (i == TU_CHG)
                    v = RN(i, 50);
                else if (i == TU_DENS)
                    v = 45 + RN(i, 50);
                break;
            case M_ARP:
                if (i == AR_HOLD || i == AR_STEPS)
                    continue;
                if (i == AR_PULSES)
                    v = 5 + RN(i, 12);
                break;
            default:
                continue;                        /* STEP, EUCLID, METRO: done above */
            }
            p[i] = (int8_t)clamp(v, d->lo, d->hi);
        }
    }
#undef RN
    rt[ti].reg_n = 0xFFFFFFF0u;
    plat_unlock(f);
}

/* ------------------------------------------------------------------- projects --- */
static void track_defaults(int ti, int mode)
{
    static const uint8_t DN[8] = {36, 38, 42, 46, 39, 41, 45, 49};
    static const uint8_t DL[8][3] = {{16, 4, 0}, {16, 2, 4}, {16, 8, 0}, {16, 4, 2}, {16, 3, 5}, {12, 5, 0}, {16, 0, 0}, {16, 0, 0}};
    static const int8_t RW[12] = {0, 2, 2, -1, 3, -2, -2, -2, 4, 1, -3, -2};
    static const int8_t SGP[8] = {0, 0, 4, 2, 0, 7, 4, 1};
    static const uint8_t SGN[8] = {3, 1, 2, 2, 2, 1, 3, 2}, SGG[8] = {1, 1, 2, 1, 0, 1, 3, 2};
    track_t *t = &trk[ti];
    int i, j;
    memset(t, 0, sizeof *t);
    t->mode = (uint8_t)mode;
    t->seed = hash3l(0xBA5Du, (uint32_t)ti, sa_reseed);
    for (i = 0; i < NC; i++)
        t->c[i] = PC[i].def;
    t->c[C_CH] = (int8_t)(ti + 1);
    for (j = 0; j < NM; j++)
        for (i = 0; i < 16; i++)
            t->p[j][i] = PM[j][i].def;
    for (i = 0; i < NS; i++) {
        acid_t a;
        acid_gen(&a, (uint32_t)i % 16u, t->seed, 1, 0.6f, 0.0f, 0.5f, 0.6f, 0.0f, 36, &KEY, 1, 0, 0);
        t->st[i].note = (uint8_t)a.note;
        t->st[i].vel = 95;
        t->st[i].a = (uint8_t)((a.active ? S_ON : 0u) | (a.accent ? S_ACC : 0u) | (a.slide ? S_SLD : 0u) | 7u);
    }
    for (i = 0; i < 8; i++) {
        t->ln[i].len = DL[i][0];
        t->ln[i].hits = DL[i][1];
        t->ln[i].rot = DL[i][2];
        t->ln[i].note = DN[i];
        t->sg[i].pitch = SGP[i];
        t->sg[i].pulses = SGN[i];
        t->sg[i].gate = SGG[i];
    }
    for (i = 0; i < 16; i++)
        t->cell[i] = (int8_t)((i * 5) % 11);
    t->cellon = 0xDFB7;
    for (i = 0; i < 12; i++)
        t->row[i] = RW[i];
}
static void rt_reset(void)
{
    int i;
    memset(rt, 0, sizeof rt);
    for (i = 0; i < NT; i++) {
        rt[i].reg_n = 0xFFFFFFF0u;
        rt[i].last_step = -1;
        rt[i].cc_sent = 0xFF;
    }
}
static void project_new(void)                    /* eight tracks, one of each of the first sequencers, all but two muted */
{
    static const uint8_t M0[NT] = {M_ACID, M_DRUMS, M_ORBIT, M_SERIA, M_STEP, M_METRO, M_CARTES, M_TURING};
    int i;
    for (i = 0; i < NT; i++) {
        track_defaults(i, M0[i]);
        trk[i].mute = i > 1;
    }
}
typedef struct { uint32_t magic; track_t t[NT / 2]; } half_t;
_Static_assert(sizeof(half_t) <= PLAT_STORE_MAX, "half a project fits one stored object");
static half_t io;
static int track_ok(const track_t *t)            /* every value within its range: a table is never read outside */
{
    int i, j;
    if (t->mode >= NM)
        return 0;
    for (i = 0; i < NC; i++)
        if (t->c[i] < PC[i].lo || t->c[i] > PC[i].hi)
            return 0;
    for (j = 0; j < NM; j++)
        for (i = 0; i < 16; i++)
            if (PM[j][i].name && (t->p[j][i] < PM[j][i].lo || t->p[j][i] > PM[j][i].hi))
                return 0;
    for (i = 0; i < 8; i++)
        if (t->ln[i].len < 1 || t->ln[i].len > 32 || t->ln[i].note > 127 || t->sg[i].pulses < 1 || t->sg[i].pulses > 8 || t->sg[i].gate > 3)
            return 0;
    for (i = 0; i < NS; i++)
        if (t->st[i].note > 127 || (t->st[i].b >> 2 & 31) >= NCOND)
            return 0;
    return 1;
}
static int project_load(int slot)                /* 0 loaded; -1 none there (nothing changed) */
{
    int h, i, pass;
    for (pass = 0; pass < 2; pass++)             /* first look, then take: never half a project */
        for (h = 0; h < 2; h++) {
            uint32_t f;
            if (plat_store_load((uint32_t)(OBJ_P0A + slot * 2 + h), &io, sizeof io) != (int)sizeof io || io.magic != PRJ_MAGIC)
                return -1;
            for (i = 0; i < NT / 2; i++)
                if (!track_ok(&io.t[i]))
                    return -1;
            if (!pass)
                continue;
            f = plat_lock();
            for (i = 0; i < NT / 2; i++) {
                track_off(h * (NT / 2) + i);
                trk[h * (NT / 2) + i] = io.t[i];
            }
            plat_unlock(f);
        }
    return 0;
}
static int settings_save(void) { return plat_store_save(OBJ_SET, &set, sizeof set); }
static int project_save(int slot)
{
    int h, i, rc = 0;
    for (h = 0; h < 2; h++) {
        io.magic = PRJ_MAGIC;
        for (i = 0; i < NT / 2; i++)
            io.t[i] = trk[h * (NT / 2) + i];
        rc |= plat_store_save((uint32_t)(OBJ_P0A + slot * 2 + h), &io, sizeof io);
    }
    set.slot = (uint8_t)slot;
    return rc | settings_save();
}

void app_init(void)
{
    memset(&S, 0, sizeof S);
    S.alive = 255;
    rt_reset();
    if (plat_store_load(OBJ_SET, &set, sizeof set) != (int)sizeof set || set.magic != SET_MAGIC || set.slot > 3u
        || set.root > 11u || set.scale >= NSCALES || set.bpm < 40u || set.bpm > 250u || set.alone > 1u) {
        memset(&set, 0, sizeof set);
        set.magic = SET_MAGIC;
        set.bpm = 130;
    }
    S.want = set.alone;
    syn_init();
    key_manual();
    project_new();
    project_load(set.slot);
}
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12) { syn_render(lr, n, master_q12); }     /* (silent in ABLETON) */
void app_panic(void)
{
    uint32_t f = plat_lock();
    S.run = 0;
    all_off();
    syn_kill = 1;
    plat_unlock(f);
}
