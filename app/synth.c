/* SPDX-License-Identifier: MPL-2.0 */
/* BASH SEQ's own sounds, for STANDALONE: a saw or triangle through a resonant lowpass that closes after each note, and
 * a drum kit laid out as General MIDI has it. The engine hands over notes with their times (syn_note, from the 1 kHz
 * tick or under plat_lock); the audio interrupt plays them exactly one block later, each on its own sample. */
#define NV 14
enum { SY_SAW, SY_TRI, SY_DRUM };
typedef struct { uint32_t t; uint8_t tr, note, vel, type, slide; int8_t cut; uint8_t dec, lev; } sev_t;
#define SQ 128u
static sev_t sq[SQ];
static volatile uint32_t sq_w, sq_r;
static volatile uint8_t syn_kill;
static volatile int8_t syn_mod[8];               /* each track's LFO on its filter, -64 .. 63 */
typedef struct {
    uint8_t on, tr, note, type, gate, slide, kind;       /* kind: a drum's, 0 tone, 1 snare, 2 hat */
    uint32_t age;
    float ph, inc, inc_to, amp, env, dec, s1, s2, g, a1, a2, k, oct, oct_d, base;
} voice_t;
static voice_t vo[NV];
static float n_inc[128], syn_gain;
static uint32_t syn_t, syn_age, syn_rnd = 0x1234567u;

static float ex2(float x)                        /* 2^x, -20 .. 20, to about 0.01 % */
{
    union { float f; int32_t i; } u;
    int32_t n = (int32_t)(x + 64.0f) - 64;
    float f = x - (float)n;
    u.i = (n + 127) << 23;
    return u.f * (1.0f + f * (0.6951786f + f * (0.2276091f + f * 0.0772123f)));
}
static void v_cut(voice_t *v, float hz)          /* the filter's coefficients at hz */
{
    float x = 3.1415927f * hz / 44100.0f, x2;
    if (x > 0.9f)
        x = 0.9f;
    x2 = x * x;
    v->g = x * (1.0f + x2 * (0.3333333f + x2 * 0.1333333f));
    v->a1 = 1.0f / (1.0f + v->g * (v->g + v->k));
    v->a2 = v->g * v->a1;
}
static void syn_init(void)
{
    int i;
    float f = 8.1757989f / 44100.0f;
    for (i = 0; i < 128; i++, f *= 1.0594631f)
        n_inc[i] = f;
    for (i = 0; i < NV; i++)
        vo[i].on = 0;
    sq_r = sq_w;
    syn_t = plat_ticks24();
}
static void syn_note(int tr, int note, int vel, int type, int slide, int cut, int dec, int lev)     /* vel 0: off */
{
    sev_t *e = &sq[sq_w % SQ];
    if (sq_w - sq_r >= SQ)
        return;
    e->t = plat_ticks24();
    e->tr = (uint8_t)tr;
    e->note = (uint8_t)note;
    e->vel = (uint8_t)vel;
    e->type = (uint8_t)type;
    e->slide = (uint8_t)slide;
    e->cut = (int8_t)cut;
    e->dec = (uint8_t)dec;
    e->lev = (uint8_t)lev;
    __asm__ volatile("" ::: "memory");
    sq_w++;
}

static void v_start(const sev_t *e)
{
    voice_t *v = 0;
    int i;
    float a = (float)e->vel / 127.0f;
    if (e->type != SY_DRUM)
        for (i = 0; i < NV; i++)                 /* the note before slides into this one: its pitch glides, no new attack */
            if (vo[i].on && vo[i].gate && vo[i].slide && vo[i].tr == e->tr) {
                vo[i].note = e->note;
                vo[i].slide = e->slide;
                vo[i].inc_to = n_inc[e->note];
                return;
            }
    for (i = 0; i < NV; i++) {                   /* a hat closes the open one; else a free voice, or the oldest */
        if (e->type == SY_DRUM && vo[i].on && vo[i].type == SY_DRUM && vo[i].tr == e->tr && vo[i].kind == 2 && e->note >= 42 && e->note <= 46)
            vo[i].dec = 0.99f;
        if (!vo[i].on)
            v = &vo[i];
    }
    if (!v)
        for (v = vo, i = 1; i < NV; i++)
            if (syn_age - vo[i].age > syn_age - v->age)
                v = &vo[i];
    v->on = 1;
    v->tr = e->tr;
    v->note = e->note;
    v->type = e->type;
    v->slide = e->slide;
    v->gate = 1;
    v->age = ++syn_age;
    v->s1 = v->s2 = v->ph = 0.0f;
    v->env = 0.0f;
    v->base = (float)e->cut * 0.0625f;
    a *= a * (float)e->lev * 0.0125f;            /* level 80 = 1 */
    if (e->type == SY_DRUM) {
        int n = e->note, sn = n == 38 || n == 39;
        v->kind = (uint8_t)(sn ? 1 : n >= 42 && n != 45 ? 2 : 0);
        v->k = v->kind == 1 ? 1.0f : 0.7f;
        v->env = a * (v->kind ? 0.5f : 1.0f);
        if (v->kind == 0) {                      /* a sine that drops: the kick, or a tom */
            v->oct_d = n <= 36 ? 1.737f : 1.241f;
            v->inc_to = (n <= 36 ? 45.0f : 110.0f * (n >= 40 ? ex2((float)(n - 41) / 12.0f) : 1.0f)) / 44100.0f;
            v->oct = v->oct_d;
        }
        /* to a thousandth: kick 250 ms, snare 180, hat 60, the open one 280; DECAY 33 as is, shorter or longer round it */
        a = v->kind == 0 ? 0.25f : n == 38 ? 0.18f : n == 39 ? 0.14f : n == 46 || n == 49 ? 0.28f : 0.06f;
        a *= 0.25f + (float)e->dec * 0.0227f;
        v->dec = 1.0f - 6.9f / (a * 44100.0f);
        v_cut(v, (v->kind == 1 ? 1800.0f : 8000.0f) * ex2(v->base));
    } else {
        v->amp = a * 0.32f;
        v->inc = v->inc_to = n_inc[e->note];
        v->k = e->type == SY_SAW ? 0.25f : 0.8f;
        v->oct = e->vel > 110 ? 3.62f : 2.709f;
        v->oct_d = v->oct / ((0.02f + (float)(e->dec * e->dec) * 0.0002f) * 44100.0f / 16.0f);
        v_cut(v, 260.0f * ex2(v->oct + v->base));
    }
}
static void syn_ev(const sev_t *e)
{
    int i;
    if (e->vel) {
        v_start(e);
        return;
    }
    for (i = 0; i < NV; i++)
        if (vo[i].on && vo[i].gate && vo[i].type != SY_DRUM && vo[i].tr == e->tr && vo[i].note == e->note) {
            vo[i].gate = 0;
            return;
        }
}
static float blep(float t, float d)
{
    if (t < d) {
        t /= d;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - d) {
        t = (t - 1.0f) / d;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}
static void v_run(voice_t *v, float *o, uint32_t n)      /* n <= 16: the filter and pitch move once a call */
{
    uint32_t i;
    float x, v1, v2, v3;
    if (v->type == SY_DRUM) {
        if (v->kind == 0) {
            float inc = v->inc_to * ex2(v->oct + v->base * 0.5f);
            for (i = 0; i < n; i++) {
                float p;
                v->ph += inc;
                if (v->ph >= 1.0f)
                    v->ph -= 1.0f;
                p = v->ph < 0.5f ? v->ph * 4.0f - 1.0f : 3.0f - v->ph * 4.0f;    /* a triangle, bent into a sine */
                o[i] += p * (1.5f - 0.5f * p * p) * v->env;
                v->env *= v->dec;
            }
            v->oct -= v->oct_d * (float)n / 3528.0f;     /* down in 80 ms */
            if (v->oct < 0.0f)
                v->oct = 0.0f;
        } else {
            for (i = 0; i < n; i++) {
                syn_rnd ^= syn_rnd << 13;
                syn_rnd ^= syn_rnd >> 17;
                syn_rnd ^= syn_rnd << 5;
                x = (float)(int32_t)syn_rnd * (1.0f / 2147483648.0f);
                v3 = x - v->s2;
                v1 = v->a1 * v->s1 + v->a2 * v3;
                v2 = v->s2 + v->g * v1;
                v->s1 = 2.0f * v1 - v->s1;
                v->s2 = 2.0f * v2 - v->s2;
                o[i] += (v->kind == 1 ? v1 * v->k : x - v->k * v1 - v2) * v->env;
                v->env *= v->dec;
            }
        }
        if (v->env < 0.0001f)
            v->on = 0;
        return;
    }
    v->inc += (v->inc_to - v->inc) * 0.02f;              /* a slide: about 60 ms */
    v->oct = v->oct > v->oct_d ? v->oct - v->oct_d : 0.0f;
    v_cut(v, 260.0f * ex2(v->oct + v->base + (float)syn_mod[v->tr] * 0.047f));
    for (i = 0; i < n; i++) {
        v->ph += v->inc;
        if (v->ph >= 1.0f)
            v->ph -= 1.0f;
        if (v->type == SY_SAW)
            x = v->ph * 2.0f - 1.0f - blep(v->ph, v->inc);
        else
            x = v->ph < 0.5f ? v->ph * 4.0f - 1.0f : 3.0f - v->ph * 4.0f;
        if (v->gate)
            v->env += (v->amp - v->env) * 0.011f;        /* up in ~4 ms, away in ~20 */
        else
            v->env -= v->env * 0.00113f;
        v3 = x - v->s2;
        v1 = v->a1 * v->s1 + v->a2 * v3;
        v2 = v->s2 + v->g * v1;
        v->s1 = 2.0f * v1 - v->s1;
        v->s2 = 2.0f * v2 - v->s2;
        o[i] += v2 * v->env;
    }
    if (!v->gate && v->env < 0.0001f)
        v->on = 0;
}
static void syn_render(int32_t *lr, uint32_t n, uint32_t gain_q12)
{
    float o[16], tgt = (float)gain_q12 * (8300000.0f / 4096.0f);
    uint32_t now = plat_ticks24(), span = now - syn_t, i, j, m;
    if (span == 0u || span > 24000u * 40u)               /* the first block, or time lost */
        span = 24000u * 6u;
    if (syn_kill) {
        syn_kill = 0;
        sq_r = sq_w;
        for (i = 0; i < NV; i++)
            vo[i].on = 0;
    }
    for (i = 0; i < n; i += m) {
        m = n - i < 16u ? n - i : 16u;
        while (sq_r != sq_w) {                           /* the notes of the block before this, where they fell in it */
            const sev_t *e = &sq[sq_r % SQ];
            uint32_t d = now - e->t;                     /* how long ago */
            if ((int32_t)d < 0)
                break;                                   /* it came while this renders: the next block's */
            if (d < span && (span - d) / (span / n + 1u) >= i + m)
                break;
            syn_ev(e);
            sq_r++;
        }
        for (j = 0; j < m; j++)
            o[j] = 0.0f;
        for (j = 0; j < NV; j++)
            if (vo[j].on)
                v_run(&vo[j], o, m);
        for (j = 0; j < m; j++) {
            float x = o[j] * 0.9f, q;
            x = x > 3.0f ? 3.0f : x < -3.0f ? -3.0f : x;
            q = x * x;
            x = x * (27.0f + q) / (27.0f + 9.0f * q);    /* soft into the ceiling, never past it */
            syn_gain += (tgt - syn_gain) * 0.004f;
            lr[2u * (i + j)] = lr[2u * (i + j) + 1u] = (int32_t)(x * syn_gain);
        }
    }
    syn_t = now;
}
