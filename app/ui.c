/* SPDX-License-Identifier: MPL-2.0 */
/* BASH SEQ screen and panel.
 *   HOME all tracks; held: ABLETON mode or STANDALONE   EDIT the sequencer   ENV the track   LFO its controller LFO   GLO mode, tempo, key
 *   SEL tapped: the next track; held: white keys 1-8 choose a track, 9-16 mute one
 *   SEQ the keys are steps / notes   REC notes go into the pattern   ARP hold the chord
 *   FX a new pattern; held: the dice (every knob too)   SAVE save; held: white 1-4 save to, 9-12 load from a slot
 *   SELECT the page   ALGORITHM the sequencer   PRESETS the seed (STEP: the page of steps)   KNOB 1-4 the values shown */
#include "font.h"

#define U_BG RGB(20, 20, 22)
#define U_PAN RGB(36, 36, 40)
#define U_LINE RGB(62, 62, 68)
#define U_DIM RGB(118, 116, 112)
#define U_INK RGB(233, 230, 223)
#define U_AMB RGB(255, 184, 0)
#define U_AMBD RGB(120, 84, 8)
#define U_LIVE RGB(70, 214, 160)
#define U_RED RGB(240, 84, 60)

enum { V_HOME, V_EDIT, V_TRACK, V_MOD, V_GLO };
static const uint8_t WHITE[16] = PLAT_WHITE_KEYS;
static const uint8_t BLACK[11] = PLAT_BLACK_KEYS;
static struct {
    uint8_t view, page, tr, steps, rec, spage;   /* steps: the keys are steps; spage: which 16 of the 64 */
    uint32_t keys, btn, t_btn;
    uint8_t used;                        /* the button held was a shift: its tap does nothing */
    uint32_t shk;                        /* keys pressed with a shift: their release means nothing */
    uint8_t kedit;                       /* a held step was turned: letting go doesn't switch it */
    int8_t oct;
    uint8_t kn[NKEYS], kc[NKEYS];        /* the note and channel each key plays; 0xFF none */
    uint8_t cur;                         /* step entry's place */
    int8_t mis;                          /* SERIA by hand: the scale step last played */
    uint8_t recn;
    int8_t save;                         /* a slot to save once Live stops, -1 none */
    char m1[20], m2[20];
    uint32_t msg_t;
    uint8_t dirty, keep;                 /* keep: the settings changed, save them once stopped */
    uint32_t t_draw;
} ui;

/* ----------------------------------------------------------------------- text --- */
static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static int txw(const char *s, int z) { return slen(s) * 6 * z - z; }
static void txt(int x, int y, int z, const char *s, uint16_t c)
{
    for (; *s; s++, x += 6 * z) {
        int g = *s >= 'a' && *s <= 'z' ? *s - 32 : *s, i, j;
        g = g == '_' ? 59 : g < 32 || g > 'Z' ? '?' - 32 : g - 32;
        for (i = 0; i < 5; i++)
            for (j = 0; j < 7; j++)
                if (F57[g][i] >> j & 1)
                    cv_rect(x + i * z, y + j * z, z, z, c);
    }
}
static void txr(int x, int y, int z, const char *s, uint16_t c) { txt(x - txw(s, z), y, z, s, c); }
static void txc(int x, int y, int z, const char *s, uint16_t c) { txt(x - txw(s, z) / 2, y, z, s, c); }
static void cat(char *d, const char *s) { while (*d) d++; while ((*d++ = *s++)) ; }
static void num(char *d, int v)
{
    char t[12];
    int n = 0;
    unsigned u = (unsigned)(v < 0 ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while (u /= 10u);
    while (*d)
        d++;
    if (v < 0)
        *d++ = '-';
    while (n)
        *d++ = t[--n];
    *d = 0;
}
static const char *const NN[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static void note_txt(char *d, int n) { cat(d, NN[pmod(n, 12)]); num(d, n / 12 - 2); }      /* C3 = 60, as Live has it */
static void val_txt(char *d, const param_t *p, int v)
{
    d[0] = 0;
    switch (p->fmt) {
    case F_SGN: if (v > 0) cat(d, "+"); num(d, v); break;
    case F_PCT: num(d, v); cat(d, "%"); break;
    case F_LIST: cat(d, p->list[v]); break;
    case F_NOTE: note_txt(d, v); break;
    case F_ONOFF: cat(d, v ? "ON" : "OFF"); break;
    case F_CC: if (v) num(d, v); else cat(d, "OFF"); break;
    default: num(d, v);
    }
}
static const char *scale_name(void)
{
    int i;
    for (i = 0; i < NSCALES; i++)
        if (SCALE[i].mask == KEY.mask)
            return SCALE[i].name;
    return "LIVE'S";
}

void app_say(const char *a, const char *b)
{
    ui.m1[0] = ui.m2[0] = 0;
    if (a && slen(a) < 20)
        cat(ui.m1, a);
    if (b && slen(b) < 20)
        cat(ui.m2, b);
    ui.msg_t = plat_ms() + 1200u;
    ui.dirty = 1;
}

/* ------------------------------------------------------------------ the knobs --- */
static int npages(void)
{
    int n = 0;
    if (ui.view == V_EDIT || ui.view == V_HOME) {
        while (n < 4 && PM[trk[ui.tr].mode][n * 4].name)
            n++;
        return n;
    }
    return ui.view == V_TRACK ? 3 : 1;
}
static const char *const PG[4] = {"MODE", "TEMPO", "ROOT", "SCALE"};
/* knob k of the page shown: its name and value; 0 none */
static const char *knob(int k, char *v)
{
    track_t *t = &trk[ui.tr];
    const param_t *p;
    int i = ui.page * 4 + k;
    v[0] = 0;
    if (ui.view == V_GLO) {
        switch (i) {
        case 0: cat(v, S.want ? "ALONE" : "ABLETON"); break;
        case 1:
            if (set.alone) {
                num(v, set.bpm);
            } else if (live_bpm10()) {
                num(v, (int)((live_bpm10() + 5u) / 10u));
            } else {
                cat(v, "--");
            }
            break;
        case 2: cat(v, NN[KEY.root]); break;
        default: cat(v, scale_name()); break;
        }
        return PG[k];
    }
    if (ui.view == V_TRACK || ui.view == V_MOD) {
        i += ui.view == V_MOD ? 8 : i >= 8 ? 4 : 0;
        val_txt(v, &PC[i], t->c[i]);
        return PC[i].name;
    }
    p = &PM[t->mode][i];
    if (!p->name)
        return 0;
    val_txt(v, p, p_get(t, i));
    return p->name;
}
static void keys_free(void);
static void to_mode(int alone)                   /* ABLETON or STANDALONE; kept for the next power-on */
{
    uint32_t f;
    if (S.want == alone)
        return;
    keys_free();
    f = plat_lock();
    S.want = (uint8_t)alone;
    plat_unlock(f);
    ui.keep = 1;
    app_say(alone ? "STANDALONE" : "ABLETON MODE", alone ? "OWN SOUND, TEMPO AND KEY" : "SILENT, FOLLOWS LIVE");
}
static void turn_knob(int k, int e)
{
    track_t *t = &trk[ui.tr];
    const param_t *p;
    int i = ui.page * 4 + k, w;
    ui.dirty = 1;
    if (ui.view == V_GLO) {
        if (i == 0) {
            to_mode(e > 0);
        } else if (i == 1) {
            if (set.alone)
                set.bpm = (uint16_t)clamp(set.bpm + e, 40, 250);
            else
                app_say("LOCKED TO LIVE", "TEMPO IS ABLETON'S");
        } else if (key_live()) {
            app_say("LOCKED TO LIVE", "KEY IS ABLETON'S");
        } else {
            if (i == 2)
                set.root = (uint8_t)pmod(set.root + e, 12);
            else
                set.scale = (uint8_t)clamp(set.scale + e, 0, NSCALES - 1);
            key_manual();
        }
        return;
    }
    if (ui.view == V_TRACK || ui.view == V_MOD) {
        i += ui.view == V_MOD ? 8 : i >= 8 ? 4 : 0;
        p = &PC[i];
        w = clamp(t->c[i] + e, p->lo, p->hi);
        {
            uint32_t f = plat_lock();
            if (i == C_CH && w != t->c[i])
                track_off(ui.tr);
            t->c[i] = (int8_t)w;
            plat_unlock(f);
        }
        return;
    }
    p = &PM[t->mode][i];
    if (!p->name)
        return;
    if (p->fmt == F_PCT)
        e *= 2;                                  /* percentages move twice as fast */
    p_put(t, i, p_get(t, i) + e);
}

/* -------------------------------------------------------------------- drawing --- */
static void frame(int x, int y, int w, int h, uint16_t c)
{
    cv_rect(x, y, w, 1, c);
    cv_rect(x, y + h - 1, w, 1, c);
    cv_rect(x, y, 1, h, c);
    cv_rect(x + w - 1, y, 1, h, c);
}
static void draw_head(void)
{
    char v[24];
    uint32_t b = live_bpm10();
    int live = !set.alone;
    cv_begin(240, 36, U_BG);
    if (plat_ms() < ui.msg_t) {
        cv_rect(0, 0, 240, 36, U_AMB);
        txc(120, ui.m2[0] ? 5 : 11, ui.m2[0] && slen(ui.m1) > 18 ? 1 : 2, ui.m1, C_BLACK);
        if (ui.m2[0])
            txc(120, 24, 1, ui.m2, C_BLACK);
        cv_blit(0, 0);
        return;
    }
    if (ui.view != V_GLO) {
        cv_rect(6, 6, 22, 22, trk[ui.tr].mute ? U_LINE : U_AMB);
        v[0] = 0;
        num(v, ui.tr + 1);
        txc(18, 10, 2, v, C_BLACK);
        txt(35, 6, 2, MODE_NAME[trk[ui.tr].mode], U_INK);
    } else {
        txt(6, 6, 2, "GLOBAL", U_INK);
    }
    v[0] = 0;
    if (ui.rec)
        cat(v, "REC ");
    cat(v, ui.view == V_GLO ? "MODE, TEMPO, KEY" : ui.steps ? "KEYS: STEPS" : "KEYS: NOTES");
    txt(ui.view == V_GLO ? 6 : 35, 24, 1, v, ui.rec ? U_RED : U_DIM);
    /* the two locks: green is Live's, amber the FM-1's own */
    v[0] = 0;
    if (live && !b) {
        cat(v, "NO CLOCK");
    } else {
        if (!live)
            b = (uint32_t)set.bpm * 10u;
        num(v, (int)(b / 10u));
        cat(v, ".");
        num(v, (int)(b % 10u));
    }
    txr(234, 8, 1, v, live ? b ? U_LIVE : U_RED : U_AMB);
    cv_rect(234 - txw(v, 1) - 9, 8, 5, 7, S.run ? live ? U_LIVE : U_AMB : U_LINE);
    v[0] = 0;
    cat(v, NN[KEY.root]);
    cat(v, " ");
    cat(v, scale_name());
    txr(234, 22, 1, v, key_live() ? U_LIVE : U_AMB);
    cv_blit(0, 0);
}

#define VH 118                                   /* the picture: 240 x 118 */
static int ny(int note, int lo, int hi) { return 98 - (clamp(note, lo, hi) - lo) * 88 / (hi > lo ? hi - lo : 1); }
static void bars(int n, int x0, int w, int here, uint16_t c)     /* a playhead behind column `here` of n */
{
    if (here >= 0 && here < n)
        cv_rect(x0 + here * w, 0, w - 1, VH, c);
}
static void roll(const int *note, const uint8_t *fl, int n, int here)    /* fl: 1 on, 2 accent, 4 slide, 8 locked by hand */
{
    int i, lo = 127, hi = 0, w = 232 / (n > 16 ? n > 32 ? 64 : 32 : 16), x0 = 4;
    for (i = 0; i < n; i++)
        if (fl[i] & 1) {
            lo = note[i] < lo ? note[i] : lo;
            hi = note[i] > hi ? note[i] : hi;
        }
    if (hi - lo < 12) {
        lo = (lo + hi) / 2 - 6;
        hi = lo + 12;
    }
    for (i = 0; i < n; i += 4)
        cv_rect(x0 + i * w, 0, 1, VH, U_PAN);
    bars(n, x0, w, here, U_PAN);
    for (i = 0; i < n; i++) {
        int y;
        cv_rect(x0 + i * w, 110, w - 1, 5, fl[i] & 1 ? fl[i] & 2 ? U_INK : U_AMB : U_PAN);
        if (fl[i] & 8)
            cv_rect(x0 + i * w, 116, w - 1, 2, U_LIVE);
        if (!(fl[i] & 1))
            continue;
        y = ny(note[i], lo, hi);
        cv_rect(x0 + i * w, y, fl[i] & 4 ? w + 2 : w - 2, 6, i == here ? C_WHITE : fl[i] & 2 ? U_INK : U_AMB);
    }
}
static void ring(int cx, int cy, int r, int n, int k, int rot, int here)     /* a Euclidean ring */
{
    int i;
    for (i = 0; i < n; i++) {
        float a = 6.2831853f * (float)i / (float)n;
        /* (a sine by hand: ui.c needs no library) */
        float q = a > 3.1415927f ? a - 6.2831853f : a, s = 1.2732395f * q - 0.4052847f * q * (q < 0.0f ? -q : q), c;
        int x, y, on = euc(i, n, k, rot), z = i == here ? 6 : on ? 4 : 2;
        q += 1.5707963f;
        if (q > 3.1415927f)
            q -= 6.2831853f;
        c = 1.2732395f * q - 0.4052847f * q * (q < 0.0f ? -q : q);
        s = 0.225f * (s * (s < 0.0f ? -s : s) - s) + s;
        c = 0.225f * (c * (c < 0.0f ? -c : c) - c) + c;
        x = cx + (int)(s * (float)r);
        y = cy - (int)(c * (float)r);
        cv_rect(x - z, y - z, 2 * z, 2 * z, i == here ? C_WHITE : on ? U_AMB : U_LINE);
    }
}
static void draw_mode(void)
{
    const track_t *t = &trk[ui.tr];
    const int8_t *p = t->p[t->mode];
    int i, here = S.run ? rt[ui.tr].last_step : -1, note[NS];
    uint8_t fl[NS];
    char v[16];
    switch (t->mode) {
    case M_STEP:
        for (i = 0; i < p[ST_LEN]; i++) {
            const step_t *s = &t->st[i];
            note[i] = t->c[C_LOCK] ? k_quant(&KEY, s->note) : s->note;
            fl[i] = (uint8_t)((s->a & S_ON ? 1 : 0) | (s->a & S_ACC ? 2 : 0) | (s->a & S_SLD ? 4 : 0) | (s->b & ~3u ? 8 : 0));
        }
        if (!S.run && ui.rec)
            here = ui.cur;
        roll(note, fl, p[ST_LEN], here);
        if (ui.steps && p[ST_LEN] > 16)
            frame(3 + ui.spage * 16 * (232 / (p[ST_LEN] > 32 ? 64 : 32)), 107, 16 * (232 / (p[ST_LEN] > 32 ? 64 : 32)) + 1, 11, U_INK);
        break;
    case M_ACID:
        for (i = 0; i < p[AC_LEN]; i++) {
            acid_t a;
            acid_at(t, ui.tr, (uint32_t)i, &a);
            note[i] = a.note;
            fl[i] = (uint8_t)(a.active | a.accent << 1 | a.slide << 2 | (t->lockm[i >> 5] >> (i & 31) & 1u) << 3);
            if (!a.active && a.bass_on) {
                note[i] = a.bass;
                fl[i] |= 1;
            }
        }
        roll(note, fl, p[AC_LEN], here);
        break;
    case M_ORBIT: {
        ring(60, 58, 46, p[OR_STEPS], p[OR_PULSES], p[OR_ROT], here);
        v[0] = 0;
        num(v, p[OR_PULSES]);
        cat(v, "/");
        num(v, p[OR_STEPS]);
        txc(60, 51, 2, v, U_INK);
        cv_rect(126, 58, 108, 1, U_LINE);
        for (i = 0; i < 16; i++) {               /* the phrase, scaled */
            int h = phrase(p[OR_PHRASE], (uint32_t)i, t->seed) * p[OR_RANGE] * 40 / 112;
            cv_rect(127 + i * 7, h > 0 ? 58 - h : 58, 5, h > 0 ? h + 2 : 2 - h, U_AMB);
        }
        for (i = 0; i <= p[OR_REP]; i++)
            cv_rect(127 + i * 13, 108 - 2, 10, 5, i ? U_AMBD : U_AMB);
        break;
    }
    case M_SERIA: {
        int n = p[SE_LEN], span = (p[SE_TONES] ? 12 : t_key(t)->n) * p[SE_RANGE], w = 228 / n, py = 0;
        for (i = 0; i < n; i++) {
            int d = seria_deg(t, (uint32_t)i, span), y = 88 - d * 76 / (span > 1 ? span - 1 : 1), x = 6 + i * w;
            if (i)
                cv_line(x - w + w / 2, py + 3, x + w / 2, y + 3, U_LINE);
            py = y;
        }
        for (i = 0; i < n; i++) {
            int d = seria_deg(t, (uint32_t)i, span), y = 88 - d * 76 / (span > 1 ? span - 1 : 1), x = 6 + i * w;
            cv_rect(x + w / 2 - 4, y, 9, 7, i == here ? C_WHITE : U_AMB);
            v[0] = 0;
            if (t->row[i] > 0)
                cat(v, "+");
            num(v, t->row[i]);
            txc(x + w / 2, 106, 1, v, i == here ? C_WHITE : U_DIM);
        }
        break;
    }
    case M_EUCLID:
    case M_DRUMS:
        for (i = 0; i < 8; i++) {
            int e = t->mode == M_EUCLID, n = e ? t->ln[i].len : p[DR_LEN] < 32 ? p[DR_LEN] : 32, j, w = 204 / (n > 16 ? 32 : 16);
            int y = 2 + i * 14, mu = t->lmute >> i & 1, sel = e && p[EU_LANE] == i + 1;
            if (!e && i >= p[DR_KIT])
                break;
            v[0] = 0;
            note_txt(v, e ? t->ln[i].note : p[DR_BASE] + i);
            txt(4, y + 2, 1, v, mu ? U_LINE : sel ? U_INK : U_DIM);
            for (j = 0; j < n; j++) {
                uint32_t on = e ? (uint32_t)euc(j, n, t->ln[i].hits, t->ln[i].rot)
                           : groove(t->seed, (uint32_t)j, p[DR_KIT], (float)p[DR_DENS] * 0.01f, (float)p[DR_CHAOS] * 0.01f) >> i & 1u;
                int h = S.run && (e ? (int)((S.next ? S.next - 1u : 0u) / RATE_ST[t->c[C_RATE]] % (uint32_t)n) == j : here == j);
                cv_rect(32 + j * w, y, w - 1, 11, on ? mu ? U_LINE : h ? C_WHITE : sel ? U_INK : U_AMB : h ? U_LINE : U_PAN);
            }
        }
        break;
    case M_METRO:
        for (i = 0; i < 8; i++) {
            const stage_t *g = &t->sg[i];
            int x = 5 + i * 29, on = i < p[ME_STAGES], j, y = 76 - (g->pitch + 14) * 60 / 35;
            uint16_t c = !on || !g->gate ? U_LINE : i == here ? C_WHITE : U_AMB;
            if (p[ME_STAGE] == i + 1)
                frame(x - 2, 0, 29, VH, U_DIM);
            cv_rect(x + 11, 16, 2, 66, U_PAN);
            cv_rect(x + 2, y, 20, 7, c);
            v[0] = 0;
            note_txt(v, t_base(t) + 12 + k_deg(t_key(t), g->pitch));
            txc(x + 13, 4, 1, v, on ? U_INK : U_LINE);
            for (j = 0; j < g->pulses; j++)
                cv_rect(x + 2 + j % 4 * 6, 88 + j / 4 * 6, 4, 4, on && (g->gate == 2 || g->gate == 3 || (g->gate && !j)) ? c : U_LINE);
            txc(x + 13, 104, 1, g->gate == 0 ? "-" : g->gate == 1 ? "1" : g->gate == 2 ? "R" : "H", U_DIM);
            if (g->flags & 1)
                cv_rect(x + 16, y + 3, 14, 2, c);
        }
        break;
    case M_CARTES:
        for (i = 0; i < 16; i++) {
            int x = 34 + i % 4 * 44, y = 1 + i / 4 * 29, on = t->cellon >> i & 1;
            cv_rect(x, y, 41, 26, i == here ? U_AMB : on ? U_PAN : U_BG);
            if (p[CA_CELL] == i + 1)
                frame(x, y, 41, 26, U_INK);
            else if (!on)
                frame(x, y, 41, 26, U_PAN);
            v[0] = 0;
            note_txt(v, t_base(t) + 12 + k_deg(t_key(t), t->cell[i]));
            txc(x + 21, y + 10, 1, v, i == here ? C_BLACK : on ? U_INK : U_LINE);
        }
        break;
    case M_TURING: {
        uint32_t r = rt[ui.tr].reg_n < 0xFFFFFF00u ? rt[ui.tr].reg : hash3h(t->seed, 0, sa_rnd);
        int n = p[TU_LEN], w = 228 / n;
        for (i = 0; i < n; i++) {
            int on = r >> (n - 1 - i) & 1u;
            cv_rect(6 + i * w, 14, w - 3, 44, on ? U_AMB : U_PAN);
        }
        txt(6, 74, 1, p[TU_CHG] == 0 ? "LOCKED LOOP" : p[TU_CHG] > 60 ? "ALWAYS NEW" : "SLOWLY CHANGING", U_INK);
        cv_rect(6, 90, 228, 4, U_PAN);
        cv_rect(6, 90, 228 * p[TU_CHG] / 100, 4, U_AMB);
        break;
    }
    case M_ARP: {
        int np = rt[ui.tr].np;
        if (!np) {
            txc(120, 42, 2, "HOLD A CHORD", U_DIM);
            txc(120, 66, 1, "ON THE KEYS, OR FROM A LIVE CLIP", U_DIM);
        }
        for (i = 0; i < np && i < 8; i++) {
            v[0] = 0;
            note_txt(v, rt[ui.tr].pool[i]);
            cv_rect(8 + i % 4 * 57, 16 + i / 4 * 36, 53, 30, U_PAN);
            txc(35 + i % 4 * 57, 24 + i / 4 * 36, 2, v, U_AMB);
        }
        for (i = 0; i < p[AR_STEPS]; i++)
            cv_rect(6 + i * 14, 104, 12, 8, i == here ? C_WHITE : euc(i, p[AR_STEPS], p[AR_PULSES], p[AR_ROT]) ? U_AMB : U_PAN);
        break;
    }
    }
}
static void draw_view(void)
{
    char v[24];
    int i;
    cv_begin(240, VH, U_BG);
    if (ui.view == V_HOME) {
        for (i = 0; i < NT; i++) {
            const track_t *t = &trk[i];
            int y = i * 15, sel = i == ui.tr;
            uint16_t c = t->mute ? U_LINE : sel ? U_AMB : U_INK;
            if (sel)
                cv_rect(0, y, 240, 14, U_PAN);
            v[0] = 0;
            num(v, i + 1);
            txt(6, y + 4, 1, v, c);
            txt(20, y + 4, 1, MODE_NAME[t->mode], c);
            txt(66, y + 4, 1, L_RATE[t->c[C_RATE]], t->mute ? U_LINE : U_DIM);
            v[0] = 0;
            cat(v, "CH");
            num(v, t->c[C_CH]);
            txt(104, y + 4, 1, v, t->mute ? U_LINE : U_DIM);
            if (t->mute)
                txt(140, y + 4, 1, "MUTED", U_LINE);
            else if (rt[i].last_step >= 0 && S.run)
                cv_rect(140 + (int)(rt[i].last_step % 16) * 6, y + 4, 5, 7, rt[i].nh ? U_AMB : U_LINE);
        }
    } else if (ui.view == V_EDIT) {
        draw_mode();
    } else if (ui.view == V_GLO) {
        uint32_t b = live_bpm10();
        txt(8, 8, 1, "TEMPO", U_DIM);
        v[0] = 0;
        if (set.alone) {
            num(v, set.bpm);
        } else if (b) {
            num(v, (int)(b / 10u));
            cat(v, ".");
            num(v, (int)(b % 10u));
        } else {
            cat(v, "WAITING");
        }
        txt(8, 20, 3, v, set.alone ? U_AMB : b ? U_LIVE : U_LINE);
        txt(8, 46, 1, set.alone ? "THE FM-1'S OWN CLOCK" : b ? "LOCKED TO ABLETON" : "TURN ON SYNC FOR THIS PORT IN LIVE", U_DIM);
        txt(8, 66, 1, "KEY", U_DIM);
        v[0] = 0;
        cat(v, NN[KEY.root]);
        cat(v, " ");
        cat(v, scale_name());
        txt(8, 78, 2, v, key_live() ? U_LIVE : U_AMB);
        txt(8, 100, 1, key_live() ? "LOCKED TO ABLETON" : set.alone ? "THE FM-1'S OWN KEY" : "WAITING FOR THE KEY LINK DEVICE", U_DIM);
        v[0] = 0;
        cat(v, "PROJECT ");
        num(v, set.slot + 1);
        txr(232, 8, 1, v, U_DIM);
        txr(232, 66, 1, set.alone ? "STANDALONE" : "ABLETON", U_INK);
        txr(232, 78, 1, "HOLD HOME", U_DIM);
        txr(232, 88, 1, "TO SWITCH", U_DIM);
    } else if (ui.view == V_TRACK && ui.page == 2) {
        const track_t *t = &trk[ui.tr];
        int x, lev = t->c[C_LEVEL] * 80 / 100, len = 20 + t->c[C_DEC] * 2;       /* the note: loudness, how fast it closes */
        for (x = 0; x < 224; x += 4) {
            int d = x < len ? lev - lev * x / len : 0;
            cv_rect(8 + x, 98 - d, 3, d + 1, set.alone ? U_AMB : U_LINE);
        }
        txt(8, 4, 1, set.alone ? "THE FM-1'S OWN SOUND" : "SOUNDS PLAY IN STANDALONE", U_DIM);
    } else if (ui.view == V_TRACK) {
        const track_t *t = &trk[ui.tr];
        for (i = 0; i < 16; i++) {               /* a bar of sixteenths with this swing */
            int sw = i & 1 ? 14 * t->c[C_SWING] / 200 : 0;
            cv_rect(8 + i * 14 + sw, 46, 10 * t->c[C_GATEX] / 100 + 1, 26, i % 4 ? U_AMBD : U_AMB);
        }
        txt(8, 16, 1, set.alone ? "MIDI CHANNEL (ABLETON)" : "PLAYS LIVE'S MIDI CHANNEL", U_DIM);
        v[0] = 0;
        num(v, t->c[C_CH]);
        txt(166, 12, 2, v, U_INK);
        txt(8, 92, 1, t->c[C_LOCK] ? "NOTES STAY IN KEY" : "ALL TWELVE NOTES", U_DIM);
    } else {
        const track_t *t = &trk[ui.tr];
        int x, py = 0;
        cv_rect(8, 58, 224, 1, U_LINE);
        for (x = 0; x < 224; x++) {
            int ph = x * 2 % 224 * 256 / 224, y, q, d = t->c[C_DEPTH];
            switch (t->c[C_SHAPE]) {
            case 0: q = (ph & 127) - 64; q = 64 - q * q / 64; y = ph < 128 ? q : -q; break;
            case 1: y = (ph < 128 ? ph : 255 - ph) - 64; break;
            case 2: y = ph / 2 - 64; break;
            case 3: y = 64 - ph / 2; break;
            case 4: y = ph < 128 ? 63 : -64; break;
            default: y = (int)(hash3h(7, (uint32_t)(x / 28), 1) >> 25) - 64;
            }
            y = 58 - y * d / 127 * 50 / 64;
            if (x)
                cv_line(7 + x, py, 8 + x, y, t->c[C_CC] ? U_AMB : U_LINE);
            py = y;
        }
        if (!t->c[C_CC])
            txt(8, 4, 1, set.alone ? "KNOB 1 ON: SWEEPS THE FILTER" : "KNOB 1 PICKS A CONTROLLER", U_DIM);
    }
    cv_blit(0, 36);
}
static void draw_knobs(void)
{
    int k, n = npages();
    cv_begin(240, 58, U_BG);
    cv_rect(0, 0, 240, 1, U_LINE);
    for (k = 0; k < 4; k++) {
        char v[16];
        const char *s = knob(k, v);
        int x = 30 + k * 60;
        if (k)
            cv_rect(k * 60, 8, 1, 40, U_PAN);
        if (!s) {
            txc(x, 22, 1, "-", U_LINE);
            continue;
        }
        txc(x, 10, 1, s, U_DIM);
        txc(x, slen(v) <= 4 ? 25 : 29, slen(v) <= 4 ? 2 : 1, v, U_AMB);
    }
    for (k = 0; k < n; k++)
        cv_rect(120 - n * 6 + k * 12, 51, 9, 3, k == ui.page ? U_INK : U_LINE);
    cv_blit(0, 154);
}
static void draw_foot(void)
{
    int i;
    cv_begin(240, 28, U_BG);
    for (i = 0; i < NT; i++) {
        char v[4] = {(char)('1' + i), 0, 0, 0};
        int x = 4 + i * 29, on = rt[i].nh != 0;
        if (trk[i].mute)
            frame(x, 4, 27, 18, U_LINE);
        else
            cv_rect(x, 4, 27, 18, on ? U_AMB : U_PAN);
        txc(x + 14, 10, 1, v, trk[i].mute ? U_LINE : on ? C_BLACK : U_INK);
        if (i == ui.tr)
            cv_rect(x, 24, 27, 2, U_INK);
    }
    if (S.off) {
        cv_rect(0, 0, 240, 28, U_RED);
        txc(120, 7, 2, "OUTPUT OFF: PLAY", C_BLACK);
    }
    cv_blit(0, 212);
}

/* --------------------------------------------------------------- keys as notes --- */
static void key_note(int k, int on)
{
    int ti = ui.tr, n, i;
    track_t *t = &trk[ti];
    uint32_t f;
    if (!on) {
        if (ui.kn[k] == 0xFF)
            return;
        f = plat_lock();
        if (ui.kc[k] & 0x80u)
            pool_del(ui.kc[k] & 7, ui.kn[k]);
        else
            nout(ti, ui.kc[k], ui.kn[k], 0, 0);
        plat_unlock(f);
        ui.kn[k] = 0xFF;
        return;
    }
    n = 53 + k + 12 * ui.oct;
    if (t->mode == M_SERIA) {                    /* the Misha way: each white key is an interval from the last note */
        const key_t_ *kk = t->p[M_SERIA][SE_TONES] ? &CHROMA : t_key(t);
        int iv = 0;
        for (i = 0; i < 16; i++)
            if (WHITE[i] == k)
                iv = i - 7;
        for (i = 0; i < 11; i++)
            if (BLACK[i] == k) {                 /* the black ones: home, then a third, fourth, fifth, octave down and up */
                static const int8_t B[11] = {99, -7, -4, -3, -2, 99, 2, 3, 4, 7, 99};
                iv = B[i] == 99 ? -ui.mis : B[i];
            }
        ui.mis = (int8_t)clamp(ui.mis + iv, -21, 28);
        n = t_base(t) + 12 + k_deg(kk, ui.mis);
        if (ui.rec) {                            /* REC: the intervals played become the row */
            f = plat_lock();
            t->row[ui.recn % 12] = (int8_t)iv;
            ui.recn = (uint8_t)(ui.recn % 12 + 1);
            t->p[M_SERIA][SE_LEN] = (int8_t)ui.recn;
            plat_unlock(f);
            ui.dirty = 1;
        }
    } else if (t->c[C_LOCK]) {
        n = k_quant(&KEY, n);
    }
    if (n < 0 || n > 127)
        return;
    f = plat_lock();
    if (t->mode == M_ARP || (t->mode == M_ACID && t->p[M_ACID][AC_ALGO] == 3)) {
        ui.kc[k] = (uint8_t)(0x80 | ti);
        pool_add(ti, n);
    } else {
        ui.kc[k] = (uint8_t)t_ch(ti);
        if (out_room())
            nout(ti, ui.kc[k], n, t->c[C_VEL], 0);
        if (t->mode == M_STEP && ui.rec) {
            int len = t->p[M_STEP][ST_LEN], x = ui.cur % len;
            if (S.run) {                         /* in time: the step nearest */
                uint32_t L = RATE_ST[t->c[C_RATE]];
                x = (int)((dir_step((S.next + L / 2u) / L, (uint32_t)len, t->p[M_STEP][ST_DIR], t->seed) + (uint32_t)t->p[M_STEP][ST_ROT]) % (uint32_t)len);
            } else {
                ui.cur = (uint8_t)((x + 1) % len);
            }
            t->st[x].note = (uint8_t)clamp(n - 12 * t->c[C_OCT], 0, 127);
            t->st[x].vel = 95;
            t->st[x].a = S_ON | 7u;
            t->st[x].b = 0;
        }
    }
    plat_unlock(f);
    ui.kn[k] = (uint8_t)n;
    ui.dirty = 1;
}

/* --------------------------------------------------------------- keys as steps --- */
static int has_steps(void)
{
    int m = trk[ui.tr].mode;
    return m != M_ORBIT && m != M_TURING && m != M_ARP;
}
static void white_down(int w)
{
    track_t *t = &trk[ui.tr];
    int m = t->mode;
    if (m == M_EUCLID && w < 8)
        t->p[m][EU_LANE] = (int8_t)(w + 1);
    else if ((m == M_EUCLID || m == M_DRUMS) && w >= 8)
        t->lmute ^= (uint8_t)(1u << (w - 8));
    else if (m == M_METRO && w < 8)
        t->p[m][ME_STAGE] = (int8_t)(w + 1);
    else if (m == M_METRO)
        t->sg[w - 8].gate = (uint8_t)((t->sg[w - 8].gate + 1) % 4);
    else if (m == M_CARTES)
        t->p[m][CA_CELL] = (int8_t)(w + 1);
    ui.dirty = 1;
}
static void white_up(int w)                      /* let go without a knob turned: the step switches */
{
    track_t *t = &trk[ui.tr];
    int i = ui.spage * 16 + w;
    uint32_t f = plat_lock();
    if (t->mode == M_STEP) {
        t->st[i].a ^= S_ON;
    } else if (t->mode == M_ACID && i < t->p[M_ACID][AC_LEN]) {      /* held the other way by hand; again: the seed's */
        uint32_t b = 1u << (i & 31);
        if (t->lockm[i >> 5] & b) {
            t->lockm[i >> 5] &= ~b;
        } else {
            acid_t a;
            acid_at(t, ui.tr, (uint32_t)i, &a);
            t->lockv[i >> 5] = a.active ? t->lockv[i >> 5] & ~b : t->lockv[i >> 5] | b;
            t->lockm[i >> 5] |= b;
        }
    }
    plat_unlock(f);
    ui.dirty = 1;
}
/* a knob turned while steps are held: those steps' own values */
static int step_turn(int en, int e)
{
    track_t *t = &trk[ui.tr];
    int w, any = 0;
    char a[20], v[20];
    if (!ui.steps || (t->mode != M_STEP && t->mode != M_SERIA))
        return 0;
    a[0] = v[0] = 0;
    for (w = 0; w < 16; w++) {
        step_t *s = &t->st[ui.spage * 16 + w];
        int x;
        if (!((ui.keys & ~ui.shk) >> WHITE[w] & 1u))
            continue;
        if (t->mode == M_SERIA) {
            if (w >= 12 || en != EN_K1)
                continue;
            t->row[w] = (int8_t)clamp(t->row[w] + e, -12, 12);
            any = 1;
            a[0] = v[0] = 0;
            cat(a, "INTERVAL ");
            num(a, w + 1);
            num(v, t->row[w]);
            continue;
        }
        a[0] = v[0] = 0;
        cat(a, "STEP ");
        num(a, ui.spage * 16 + w + 1);
        any = 1;
        s->a |= S_ON;
        switch (en) {
        case EN_K1:                              /* in key, a click is a scale step */
            s->note = (uint8_t)cl7(t->c[C_LOCK] ? k_step(&KEY, s->note, e) : s->note + e);
            note_txt(v, s->note);
            break;
        case EN_K2:
            s->vel = (uint8_t)clamp(s->vel + e * 3, 1, 127);
            cat(v, "VELOCITY ");
            num(v, s->vel);
            break;
        case EN_K3:
            x = clamp((s->a & 15) + e, 0, 15);
            s->a = (uint8_t)((s->a & 0xF0) | x);
            cat(v, "GATE ");
            num(v, (x + 1) * 100 / 16);
            cat(v, "%");
            break;
        case EN_K4:
            x = clamp((s->b >> 2) + e, 0, NCOND - 1);
            s->b = (uint8_t)((s->b & 3) | x << 2);
            cat(v, "WHEN ");
            cat(v, L_COND[x]);
            break;
        case EN_ALGO:
            x = clamp((s->b & 3) + e, 0, 3);
            s->b = (uint8_t)((s->b & ~3) | x);
            cat(v, "RATCHET ");
            num(v, x + 1);
            break;
        case EN_PRESET: {
            static const char *const N[4] = {"PLAIN", "SLIDE", "ACCENT", "ACCENT+SLIDE"};
            x = clamp((s->a >> 5 & 3) + e, 0, 3);
            s->a = (uint8_t)((s->a & ~0x60) | x << 5);
            cat(v, N[x]);
            break;
        }
        default: return 0;
        }
    }
    if (any) {
        ui.kedit = 1;
        app_say(a, v);
    }
    return any;
}

/* ---------------------------------------------------------------------- input --- */
static void view(int v) { ui.page = ui.view == v ? (uint8_t)((ui.page + 1) % npages()) : 0; ui.view = (uint8_t)v; ui.dirty = 1; }
static void keys_free(void) { int k; for (k = 0; k < NKEYS; k++) key_note(k, 0); }
static void pick(int t)
{
    keys_free();
    ui.tr = (uint8_t)t;
    ui.page = ui.spage = ui.cur = ui.recn = 0;
    ui.mis = 0;
    if (!has_steps())
        ui.steps = 0;
    ui.dirty = 1;
}
static void do_save(int slot)
{
    char v[16] = "PROJECT ";
    num(v, slot + 1);
    if (S.run) {                                 /* writing the flash would hold up the clock */
        ui.save = (int8_t)slot;
        app_say("SAVE ON STOP", v);
        return;
    }
    ui.save = -1;
    app_say(project_save(slot) ? "SAVE FAILED" : "SAVED", v);
}
static void tap(int b)                           /* a button let go, never used as a shift */
{
    char v[16] = "";
    switch (b) {
    case B_HOME: view(V_HOME); break;
    case B_EDIT: view(V_EDIT); break;
    case B_ENV: view(V_TRACK); break;
    case B_LFO: view(V_MOD); break;
    case B_GLO: view(V_GLO); break;
    case B_SEL: pick((ui.tr + 1) % NT); break;
    case B_SAVE: do_save(set.slot); break;
    case B_SEQ:
        if (!has_steps()) {
            app_say(MODE_NAME[trk[ui.tr].mode], "HAS NO STEPS TO EDIT");
            break;
        }
        keys_free();
        ui.steps ^= 1u;
        app_say("KEYS", ui.steps ? "STEPS" : "NOTES");
        break;
    case B_REC:
        ui.rec ^= 1u;
        ui.cur = ui.recn = 0;
        if (ui.rec && ui.steps) {
            ui.steps = 0;
        }
        app_say("RECORD", ui.rec ? "ON" : "OFF");
        break;
    case B_ARP: {
        track_t *t = &trk[ui.tr];
        uint32_t f = plat_lock();
        t->p[M_ARP][AR_HOLD] ^= 1;
        if (!t->p[M_ARP][AR_HOLD])
            pool_keep_down(ui.tr);
        plat_unlock(f);
        app_say("CHORD HOLD", t->p[M_ARP][AR_HOLD] ? "ON" : "OFF");
        break;
    }
    case B_FX:
        eng_dice(ui.tr, 0);
        app_say("NEW PATTERN", MODE_NAME[trk[ui.tr].mode]);
        break;
    case B_OCTDN:
    case B_OCTUP:
        if (ui.steps) {
            ui.spage = (uint8_t)clamp(ui.spage + (b == B_OCTUP ? 1 : -1), 0, 3);
            num(v, ui.spage * 16 + 1);
            cat(v, "-");
            num(v, ui.spage * 16 + 16);
            app_say("STEPS", v);
        } else {
            keys_free();
            ui.oct = (int8_t)clamp(ui.oct + (b == B_OCTUP ? 1 : -1), -3, 3);
            num(v, ui.oct);
            app_say("KEYS OCTAVE", v);
        }
        break;
    }
}
static void shifted(int w)                       /* a white key with SEL or SAVE held */
{
    char v[16] = "PROJECT ";
    if (ui.btn >> B_SEL & 1u) {
        ui.used = 1;
        if (w < 8)
            pick(w);
        else
            eng_mute(w - 8);
    } else if (w < 4) {
        ui.used = 1;
        do_save(w);
    } else if (w >= 8 && w < 12) {
        ui.used = 1;
        num(v, w - 7);
        keys_free();
        if (project_load(w - 8)) {
            app_say("EMPTY", v);
        } else {
            set.slot = (uint8_t)(w - 8);
            pick(ui.tr);
            app_say("LOADED", v);
        }
    }
    ui.dirty = 1;
}

static void input(void)
{
    uint32_t keys = plat_keys(), btn = plat_buttons(), now = plat_ms(), lb, lk = 0, dk = 0;
    int i, e, k, sh;
    track_t *t;
    for (i = 0; i < NB; i++) {
        uint32_t b = 1u << i;
        if ((btn & b) && !(ui.btn & b)) {
            ui.used = 0;
            ui.t_btn = now;
            ui.btn |= b;
            if (i == B_PLAY) {                   /* on the press: it is played in time */
                eng_play();
                if (!set.alone)
                    app_say(S.off ? "OUTPUT OFF" : "OUTPUT ON", S.run ? "LIVE IS PLAYING" : "PRESS PLAY IN LIVE");
                ui.used = 1;
            }
        } else if (!(btn & b) && (ui.btn & b)) {
            ui.btn &= ~b;
            if (!ui.used)
                tap(i);
        }
    }
    if ((btn >> B_FX & 1u) && !ui.used && now - ui.t_btn > 600u) {       /* FX held: roll the dice */
        ui.used = 1;
        eng_dice(ui.tr, 1);
        app_say("ROLL THE DICE", MODE_NAME[trk[ui.tr].mode]);
    }
    if ((btn >> B_HOME & 1u) && !ui.used && now - ui.t_btn > 700u) {     /* HOME held: the other mode */
        ui.used = 1;
        to_mode(!S.want);
    }
    sh = (btn >> B_SEL | btn >> B_SAVE) & 1u;
    for (k = 0; k < NKEYS; k++) {
        uint32_t b = 1u << k;
        int w = -1;
        if (!((keys ^ ui.keys) & b))
            continue;
        for (i = 0; i < 16; i++)
            if (WHITE[i] == k)
                w = i;
        if (keys & b) {
            ui.keys |= b;
            ui.shk &= ~b;
            if (sh) {
                ui.shk |= b;
                if (w >= 0)
                    shifted(w);
            } else if (ui.steps) {
                ui.kedit = 0;
                if (w >= 0)
                    white_down(w);
            } else {
                key_note(k, 1);
            }
        } else {
            ui.keys &= ~b;
            if (ui.kn[k] != 0xFF)
                key_note(k, 0);
            else if (ui.steps && w >= 0 && !ui.kedit && !(ui.shk & b))
                white_up(w);
        }
    }
    for (i = 0; i < NE; i++) {
        if (!(e = plat_enc(i)))
            continue;
        t = &trk[ui.tr];
        ui.dirty = 1;
        if (i != EN_SELECT && step_turn(i, e))
            continue;
        if (i >= EN_K1) {
            turn_knob(i - EN_K1, e);
        } else if (i == EN_SELECT) {
            ui.page = (uint8_t)clamp(ui.page + e, 0, npages() - 1);
        } else if (i == EN_ALGO) {
            keys_free();
            eng_mode(ui.tr, clamp(t->mode + (e > 0 ? 1 : -1), 0, NM - 1));
            ui.page = 0;
            if (ui.view != V_HOME)
                ui.view = V_EDIT;
            if (!has_steps())
                ui.steps = 0;
        } else if (t->mode == M_STEP) {
            ui.spage = (uint8_t)clamp(ui.spage + (e > 0 ? 1 : -1), 0, 3);
        } else {                                 /* PRESETS: seed after seed, and back again */
            uint32_t f = plat_lock();
            char v[16] = "";
            t->seed += (uint32_t)e;
            rt[ui.tr].reg_n = 0xFFFFFFF0u;
            plat_unlock(f);
            num(v, (int)(t->seed & 0xFFFFu));
            app_say("SEED", v);
        }
    }
    /* the lights */
    t = &trk[ui.tr];
    lb = ui.btn | 1u << (ui.view == V_HOME ? B_HOME : ui.view == V_EDIT ? B_EDIT : ui.view == V_TRACK ? B_ENV : ui.view == V_MOD ? B_LFO : B_GLO);
    if (ui.steps)
        lb |= 1u << B_SEQ;
    if (ui.rec)
        lb |= 1u << B_REC;
    if (ui.save >= 0)
        lb |= 1u << B_SAVE;
    if (t->p[M_ARP][AR_HOLD])
        lb |= 1u << B_ARP;
    if (S.run && !S.off)
        lb |= S.clk % 24u < 8u ? 1u << B_PLAY : LED_PLAY_GREEN;
    if (btn >> B_SEL & 1u) {
        for (i = 0; i < NT; i++) {
            if (i == ui.tr)
                lk |= 1u << WHITE[i];
            dk |= 1u << WHITE[i];
            if (!trk[i].mute)
                lk |= 1u << WHITE[i + 8];
        }
    } else if (btn >> B_SAVE & 1u) {
        lk = 1u << WHITE[set.slot];
        for (i = 0; i < 4; i++)
            dk |= 1u << WHITE[i] | 1u << WHITE[i + 8];
    } else if (ui.steps) {
        int here = S.run ? rt[ui.tr].last_step : -1;
        for (i = 0; i < 16; i++) {
            int x = ui.spage * 16 + i, on = 0;
            acid_t a;
            switch (t->mode) {
            case M_STEP: on = t->st[x].a >> 7; break;
            case M_ACID:
                if (x < t->p[M_ACID][AC_LEN]) {
                    static uint16_t memo;        /* the pattern, one step worked out a pass */
                    static uint8_t at;
                    if (i == at) {
                        acid_at(t, ui.tr, (uint32_t)x, &a);
                        memo = (uint16_t)((memo & ~(1u << i)) | (uint32_t)a.active << i);
                    }
                    if (i == 15)
                        at = (uint8_t)((at + 1) % 16);
                    on = memo >> i & 1;
                }
                break;
            case M_EUCLID: on = i < 8 ? t->p[M_EUCLID][EU_LANE] == i + 1 : !(t->lmute >> (i - 8) & 1); break;
            case M_DRUMS: on = i >= 8 && !(t->lmute >> (i - 8) & 1); break;
            case M_METRO: on = i < 8 ? t->p[M_METRO][ME_STAGE] == i + 1 : t->sg[i - 8].gate != 0; break;
            case M_CARTES: on = t->cellon >> i & 1; break;
            case M_SERIA: on = i < t->p[M_SERIA][SE_LEN]; break;
            }
            if (t->mode == M_STEP || t->mode == M_ACID) {
                if (x == here)
                    on = !on;
            } else if (i == here && t->mode != M_EUCLID && t->mode != M_DRUMS) {
                on = !on;
            }
            lk |= (uint32_t)on << WHITE[i];
        }
        dk = 0;
    } else {
        lk = ui.keys;
        for (k = 0; k < NKEYS; k++)              /* the keys that are in Live's key glow */
            if (t->c[C_LOCK] && k_has(&KEY, 53 + k + 12 * ui.oct))
                dk |= 1u << k;
        for (i = 0; i < rt[ui.tr].nh && i < NH; i++) {
            k = rt[ui.tr].h[i].note - 53;
            while (k < 0)
                k += 12;
            while (k >= NKEYS)
                k -= 12;
            lk |= 1u << k;
        }
    }
    plat_lights(lb, lk, (1u << NB) - 1u, dk, 1);
}

void app_input_only(void) { input(); }
void app_ui_init(void)
{
    memset(ui.kn, 0xFF, sizeof ui.kn);
    ui.save = -1;
    ui.view = V_EDIT;
    lcd_fill(0, 0, 240, 240, U_BG);
    ui.dirty = 1;
}
void app_frame(void)
{
    static uint32_t last_msg, last_key;
    uint32_t now = plat_ms();
    input();
    if (ui.save >= 0 && !S.run)
        do_save(ui.save);
    if (ui.keep && !S.run && S.want == set.alone) {
        ui.keep = 0;
        settings_save();
    }
    if (key_live() && now - S.live_ms > 8000u)   /* the device is gone: keep its key, but say so (amber) and allow a hand */ {
        S.live_ms = 0;
        set.root = KEY.root;
    }
    if ((ui.msg_t > now) != last_msg || (key_live() != 0) != last_key || S.key_new) {
        last_msg = ui.msg_t > now;
        last_key = key_live() != 0;
        S.key_new = 0;
        ui.dirty = 1;
    }
    if (!ui.dirty && now - ui.t_draw < (S.run ? 60u : 250u))
        return;
    if (now - ui.t_draw < 30u)
        return;
    ui.t_draw = now;
    draw_head();
    draw_view();
    draw_foot();
    if (ui.dirty)
        draw_knobs();
    ui.dirty = 0;
}
