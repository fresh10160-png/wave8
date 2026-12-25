/* SPDX-License-Identifier: MPL-2.0 */
/* The voice follows the original's machinery, as far as it is documented (docs/ACCURACY.md):
 *   - two phase accumulators of 20 bits, stepped 183 824 times a second (25 MHz / 8 / 17), their top 7 bits the address
 *     in a wave of 128 bytes: nothing smooths the steps. Pitch comes in units of 0.175 Hz.
 *   - the two oscillators are never added: they take turns at one 8-bit converter, 8 parts of 17 the first, 9 the second.
 *   - envelopes are straight lines computed by software a tick at a time. The line moves the wave as it is; the filter
 *     (volts an octave) and the amplifier (decibels) bend it into curves.
 *   - an SSM 2044 type ladder: four poles, each saturating, and a passband that sinks as the emphasis rises. */
#include "engine.h"
#include "fastmath.h"
#include "tables.h"
#include "plat.h"

#define FS 44100.0f
#define FS2 88200.0f                        /* filter and amplifier run at twice the rate */
#define FDAC 183823.53f                     /* an oscillator's clock */
#define TICK ((float)CB / FS)

volatile int8_t eng_p[NPARAM];
#define P(x) ((int32_t)eng_p[P_##x])
#define PF(x) ((float)eng_p[P_##x] * (1.0f / 63.0f))

typedef struct {
    int8_t wa[128], wb[128];                /* the waves being played */
    int32_t built_a, built_b;               /* which: table << 16 | slot16 | step << 12 */
    uint32_t pa, pb, ia, ib;                /* 20-bit accumulators in the top of 32 */
    int32_t dac;                            /* what the converter holds */
    float e1, e2, e3, lfo_in;               /* envelopes 0..1 */
    float s1, s2, s3, s4;                   /* the filter's four capacitors */
    float g, d, k, gl, gr;                  /* the control voltages where they are (sample and hold, a little slow) */
    float tg, tk, tl, tr;                   /* and where the last tick put them */
    float pitch, target;                    /* semitones (glide) */
    float vel, prs, prs_to, det;
    uint32_t age;
    int16_t note;
    uint8_t st1, st2, st3, gate, on, wait;  /* wait: blocks to the next tick */
    int32_t slot;
} voice_t;
enum { ST_OFF, ST_A, ST_D, ST_R };

static voice_t vo[NVOICE];
static struct {
    float bend, wheel, tune, bpm, lfo, lfo_v;
    float a1, d1, r1, a2, d2, r2, a3, d3, cl, cg;       /* a tick's step of each line */
    float tol, basis;
    int32_t lock_w, lock_c;
    uint32_t age, rr, tick;                 /* tick: blocks between two software ticks */
    int16_t held[16];                       /* keys down, oldest first (mono: the last one speaks) */
    uint8_t held_v[16], nheld;
    uint8_t newest, quant;
} g;

/* ---------------------------------------------------------------- waves --- */
/* the ring: slots 0..63 are the program's table (60..63 the classic four), 64..127 the upper table */
static inline void wave_keys(uint32_t table, int32_t slot16, const int8_t **a, const int8_t **b, int32_t *f)
{
    int32_t s = (slot16 >> 4) & 127, fr = slot16 & 15;
    if (s >= 64) {
        table = TB_UPPER;
        s -= 64;
    }
    if (s >= 60) {
        *a = *b = TB_STD[s - 60];
        *f = 0;
    } else {
        uint32_t sh = TB_SH[table];
        *a = TB[TB_AT[table] + (s >> sh)];
        *b = *a + 64;
        *f = (((s & ((1 << sh) - 1)) * 16 + fr) << 4) >> sh;     /* 256ths of the way to the next key */
    }
}

void eng_wave(uint32_t table, int32_t slot16, int8_t out[64])
{
    const int8_t *a, *b;
    int32_t f;
    uint32_t i;
    wave_keys(table, slot16, &a, &b, &f);
    for (i = 0; i < 64u; i++)
        out[i] = (int8_t)(a[i] + (((b[i] - a[i]) * f) >> 8));
}

static void osc_build(int8_t *w, int32_t *built, uint32_t table, int32_t slot16)
{
    int32_t id = (int32_t)(table << 16) | slot16, i;
    if (id == *built)
        return;
    *built = id;
    eng_wave(table, slot16, w);
    for (i = 0; i < 64; i++)                 /* the second half is the first upside down and backwards */
        w[127 - i] = (int8_t)-w[i];
}

/* ---------------------------------------------------------------- notes --- */
static const uint8_t STACK[4] = {1, 2, 4, 8};    /* KEYBOARD: voices a note */
static const float DET[8] = {-0.62f, 0.55f, -0.21f, 0.94f, -1.0f, 0.27f, 0.78f, -0.4f};
/* one voice card is not the next: cutoff (octaves), feedback, gain at the full tolerance */
static const float TOL_F[8] = {0.11f, -0.07f, 0.03f, -0.13f, 0.08f, -0.02f, 0.14f, -0.10f};
static const float TOL_Q[8] = {-0.03f, 0.04f, 0.01f, -0.05f, 0.05f, -0.01f, 0.02f, -0.04f};
static const float TOL_G[8] = {0.04f, -0.05f, -0.02f, 0.06f, -0.06f, 0.05f, 0.0f, -0.03f};

static void voice_start(uint32_t i, int32_t note, float vel, int retrig)
{
    voice_t *v = &vo[i];
    v->target = (float)note;
    if (P(GLIDE) == 0 || !g.age)
        v->pitch = v->target;
    v->note = (int16_t)note;
    v->vel = vel;
    v->gate = 1;
    v->age = g.age;
    v->prs_to = 0.0f;
    v->wait = 0;                             /* the software sees to a new key at once */
    if (retrig || !v->on) {
        if (!v->on) {                       /* from silence: a clean filter (the oscillators ran on) */
            v->s1 = v->s2 = v->s3 = v->s4 = 0.0f;
            v->e1 = v->e2 = 0.0f;
            v->gl = v->gr = 0.0f;
            v->g = 0.0f;
        }
        v->st1 = v->st2 = v->st3 = ST_A;
        v->e3 = 0.0f;
        v->lfo_in = 0.0f;
    }
    v->on = 1;
}

static void note_start(int32_t note, uint32_t vel, int retrig)
{
    uint32_t n = STACK[P(KEYB) & 3], groups = NVOICE / n, i, best = 0, bs = 0;
    float glide_from = vo[g.newest].pitch;
    g.age++;
    if (groups > 1u) {                      /* a silent group in turn, else the longest let go, else the oldest */
        for (i = 0; i < groups; i++) {
            uint32_t q = (g.rr + 1u + i) % groups, s;
            const voice_t *v = &vo[q * n];
            s = !v->on ? 0xF0000000u - i : (v->gate ? 0u : 0x70000000u) + ((g.age - v->age) & 0x0FFFFFFFu);
            if (s > bs) {
                bs = s;
                best = q;
            }
        }
        g.rr = best;
    }
    for (i = 0; i < n; i++) {
        voice_t *v = &vo[best * n + i];
        if (P(GLIDE) && groups > 1u)
            v->pitch = glide_from;          /* poly glide: from the last note played */
        voice_start(best * n + i, note, (float)vel * (1.0f / 127.0f), retrig);
        v->det = n == 1u ? DET[best & 7u] : DET[i] + 0.12f * DET[best & 7u];
    }
    g.newest = (uint8_t)(best * n);
}

void eng_note_on(int32_t note, uint32_t vel)
{
    uint32_t i, k;
    if (note < 0 || note > 127)
        return;
    for (i = k = 0; i < g.nheld; i++)        /* the same key again: once in the list */
        if (g.held[i] != note) {
            g.held[k] = g.held[i];
            g.held_v[k++] = g.held_v[i];
        }
    g.nheld = (uint8_t)k;
    if (g.nheld == 16u) {
        for (i = 1; i < 16u; i++) {
            g.held[i - 1u] = g.held[i];
            g.held_v[i - 1u] = g.held_v[i];
        }
        g.nheld--;
    }
    g.held[g.nheld] = (int16_t)note;
    g.held_v[g.nheld++] = (uint8_t)vel;
    note_start(note, vel, 1);
}

void eng_notes_off(const uint32_t set[4])    /* one bit a note, all at once: a pedal lets go of several */
{
#define IN_SET(n) (set[(uint32_t)(n) >> 5 & 3u] >> ((uint32_t)(n) & 31u) & 1u)
    uint32_t i, k;
    for (i = k = 0; i < g.nheld; i++)
        if (!IN_SET(g.held[i])) {
            g.held[k] = g.held[i];
            g.held_v[k++] = g.held_v[i];
        }
    g.nheld = (uint8_t)k;
    if ((P(KEYB) & 3) == 3 && k && vo[0].gate && IN_SET(vo[0].note)) {   /* mono: back to the key still down */
        note_start(g.held[k - 1u], g.held_v[k - 1u], 0);
        return;
    }
    for (i = 0; i < NVOICE; i++)
        if (vo[i].gate && IN_SET(vo[i].note)) {
            vo[i].gate = 0;
            vo[i].wait = 0;
        }
#undef IN_SET
}

void eng_note_off(int32_t note)
{
    uint32_t set[4] = {0, 0, 0, 0};
    if (note < 0 || note > 127)
        return;
    set[note >> 5] = 1u << (note & 31);
    eng_notes_off(set);
}

void eng_all_off(void)
{
    uint32_t i;
    g.nheld = 0;
    for (i = 0; i < NVOICE; i++) {
        vo[i].gate = 0;
        vo[i].wait = 0;
    }
}

void eng_pressure(int32_t note, uint32_t v)
{
    uint32_t i;
    for (i = 0; i < NVOICE; i++)
        if (note < 0 || (vo[i].gate && vo[i].note == note))
            vo[i].prs_to = (float)v * (1.0f / 127.0f);
}
void eng_bend(float x) { g.bend = x; }
void eng_wheel(uint32_t v) { g.wheel = (float)v * (1.0f / 127.0f); }
void eng_lock(int32_t wave, int32_t cut) { g.lock_w = wave; g.lock_c = cut; }
void eng_tempo(float bpm) { g.bpm = bpm; }
void eng_tune(float cents) { g.tune = cents * 0.01f; }
void eng_hardware(uint32_t steps, uint32_t tolerance, uint32_t basis)
{
    static const uint8_t BLOCKS[3] = {1, 13, 55};        /* 0.73, 9.4 and 39.9 ms */
    g.tick = BLOCKS[steps > 2u ? 2u : steps];
    g.quant = steps != 0u;
    g.tol = (float)tolerance * (1.0f / 63.0f);
    g.basis = (float)basis * (1.0f / 63.0f);
}

/* -------------------------------------------------------------- control --- */
/* the times: attack 1 ms .. 14 s, decay and release 4 ms .. 30 s, all of the way at an even speed */
float eng_attack_s(int32_t v) { return 0.001f * fm_exp2f((float)v * (13.773f / 60.0f)); }
float eng_decay_s(int32_t v) { return 0.004f * fm_exp2f((float)v * (12.873f / 62.0f)); }
float eng_lfo_hz(int32_t v) { return 0.05f * fm_exp2f((float)v * (8.65f / 62.0f)); }
float eng_cut_hz(int32_t v) { return 20.0f * fm_exp2f((float)v * (10.0f / 63.0f)); }

#define DRIVE 0.50f                         /* both oscillators full, in units of the ladder's 2 Vt (52 mV) */
#define FEEDBACK 4.35f                      /* at the emphasis knob's end: it sings from 4 up */

static struct { uint16_t rem, part; uint32_t full; } dac[2u * CB];      /* how the converter's clock falls on ours */

static void control(void)                    /* once a control block: what every voice shares */
{
    float ph, dt = TICK * (float)g.tick;
    static uint8_t turn;
    static uint32_t part;                    /* 1024ths of the converter's step used up already */
    uint32_t i;
    switch (turn++ & 3u) {                   /* the slow ones in turn: a knob is heard within 3 ms */
    case 0: g.a1 = dt / eng_attack_s(P(A1)); g.d1 = dt / eng_decay_s(P(D1)); g.r1 = dt / eng_decay_s(P(R1)); break;
    case 1: g.a2 = dt / eng_attack_s(P(A2)); g.d2 = dt / eng_decay_s(P(D2)); g.r2 = dt / eng_decay_s(P(R2)); break;
    case 2: g.a3 = dt / eng_attack_s(P(A3)); g.d3 = dt / eng_decay_s(P(D3)); break;
    default:
        g.cl = P(LDELAY) ? dt / (0.05f * fm_exp2f((float)P(LDELAY) * (6.5f / 60.0f))) : 1.0f;
        g.cg = P(GLIDE) ? 1.0f - fm_expf(-dt / (0.004f * fm_exp2f(PF(GLIDE) * 8.0f))) : 1.0f;
        break;
    }
    ph = g.lfo + TICK * eng_lfo_hz(P(LRATE));
    if (ph >= 1.0f)
        ph -= 1.0f;
    g.lfo = ph;
    switch (P(LSHAPE)) {
    case 0: g.lfo_v = ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph; break;
    case 1: g.lfo_v = 1.0f - 2.0f * ph; break;
    case 2: g.lfo_v = 2.0f * ph - 1.0f; break;
    default: g.lfo_v = ph < 0.5f ? 1.0f : -1.0f; break;
    }
    for (i = 0; i < 2u * CB; i++) {          /* 183 824 / 88 200 = 2.08417 steps a sample: 2134.19 of 1024 */
        static uint32_t err;
        uint32_t len = 2134u, rem = 1024u - part;
        err += 194u;
        if (err >= 1000u) {
            err -= 1000u;
            len++;
        }
        len -= rem;
        dac[i].rem = (uint16_t)rem;
        dac[i].full = len >> 10;
        dac[i].part = (uint16_t)(len & 1023u);
        part = len & 1023u;
    }
}

/* one tick of a straight envelope */
static inline float line(float e, uint8_t *st, uint32_t gate, float a, float d, float s, float r, int swell)
{
    if (!gate && *st != ST_R && !(swell && *st == ST_A))
        *st = ST_R;                          /* let go in the attack: straight to the release */
    if (*st == ST_A) {
        e += a;
        if (e >= 1.0f) {
            e = 1.0f;
            *st = ST_D;
        }
    } else if (*st == ST_D) {
        e -= d;
        if (e < s)
            e = s;
    } else {
        e -= r;
        if (e < 0.0f)
            e = 0.0f;
    }
    return e;
}

/* where a movement leads from a knob's place, in 16ths of a wave. UW 0, the original's way: on round the ring, past 63 into
 * the upper waves and below 0 too. UW 2: it stops at the table's ends (59, before the classic four, if it starts there) */
static inline int32_t place(int32_t from, float by)
{
    int32_t s = (int32_t)(((float)from + by + 1024.0f) * 16.0f) - 1024 * 16, end = from < 60 ? 59 * 16 : 63 * 16;
    if (P(UPPER) != 2 || from > 63)
        return s;
    return s < 0 ? 0 : s > end ? end : s;
}

/* what the software does for a voice, a tick at a time: envelopes, pitch, wave, and the voltages for filter and VCA */
static void voice_tick(voice_t *v, uint32_t n)
{
    static const float KW[8] = {0, 0.25f, 0.5f, 0.75f, 1.0f, 1.33333f, 1.66667f, 2.0f};     /* waves a key: 4 spreads the table over the keyboard */
    static const float KF[8] = {0, 0.33333f, 0.66667f, 1.0f, 1.25f, 1.5f, 1.75f, 2.0f};     /* octaves an octave: 3 is even */
    static const float DT[8] = {0, 0.035f, 0.07f, 0.125f, 0.18f, 7.0f, 12.0f, 24.0f};      /* semitones the sub is above: 0.07 and 0.125 measured */
    static const float BI[4] = {2.0f, 4.0f, 7.0f, 12.0f};
    static const uint8_t BD[8] = {0, 1, 2, 4, 8, 3, 5, 6};                                   /* pitch 1, filter 2, waves 4, sub 8 */
    float lfo, mod, pitch, bp, e3p, w, c, k, cv, key, f, bas;
    int32_t sa, sb, x, bd = BD[P(BENDTO) & 7];
    v->e1 = line(v->e1, &v->st1, v->gate, g.a1, g.d1, (float)P(S1) * (1.0f / 62.0f), g.r1, 0);
    v->e2 = line(v->e2, &v->st2, v->gate, g.a2, g.d2, PF(S2), g.r2, P(A2) > 52);   /* above 52 the swell goes on by itself */
    if (v->st3 == ST_A) {                    /* envelope 3: up and down, whatever the key does */
        v->e3 += g.a3;
        if (v->e3 >= 1.0f) {
            v->e3 = 1.0f;
            v->st3 = ST_D;
        }
    } else
        v->e3 = v->e3 > g.d3 ? v->e3 - g.d3 : 0.0f;
    v->lfo_in = v->lfo_in + g.cl < 1.0f ? v->lfo_in + g.cl : 1.0f;
    v->pitch += (v->target - v->pitch) * g.cg;
    v->prs += (v->prs_to - v->prs) * (g.tick == 1u ? 0.06f : 0.55f);
    lfo = g.lfo_v * v->lfo_in;
    mod = PF(MOD) + g.wheel + (P(TOUCHM) ? v->prs * 0.6f : 0.0f);
    if (mod > 1.0f)
        mod = 1.0f;

    /* pitch, in the accumulator's own units */
    pitch = v->pitch + g.tune + (float)eng_p[P_SEMI1 + n] + v->det * PF(VDETUNE) * 0.4f;
    bp = g.bend * BI[P(BENDINT) & 3];
    f = (float)(P(E3AMT) - 32) * (1.0f / 31.0f);
    e3p = f * fm_fabsf(f) * 36.0f * v->e3;
    w = lfo * mod * mod * 4.0f;
    f = pitch + (bd & 1 ? bp : 0.0f) + (P(MODOSC) ? w : 0.0f) + (P(E3OSC) ? e3p : 0.0f);
    f = 440.0f * (1048576.0f / FDAC) * fm_exp2f((f - 69.0f) * (1.0f / 12.0f));
    v->ia = (uint32_t)(fm_clampf(f, 1.0f, 130000.0f) + 0.5f) << 12;
    f = pitch + (bd & 9 ? bp : 0.0f) + (P(MODSUB) ? w : 0.0f) + (P(E3SUB) ? e3p : 0.0f) + DT[P(DETU) & 7];
    f = 440.0f * (1048576.0f / FDAC) * fm_exp2f((f - 69.0f) * (1.0f / 12.0f));
    v->ib = (uint32_t)(fm_clampf(f, 1.0f, 130000.0f) + 0.5f) << 12;

    /* where in the ring of waves */
    key = v->pitch + (float)eng_p[P_SEMI1 + n] - 36.0f;
    x = g.lock_w >= 0 ? g.lock_w : P(WAVE);
    w = (float)P(E1WAVE) * (63.0f / 62.0f) * v->e1 + key * KW[P(KEYWAVE) & 7]
        + (P(MODWAVE) ? lfo * mod * 32.0f : 0.0f) + (P(TOUCHW) ? v->prs * 32.0f : 0.0f) + (bd & 4 ? g.bend * 32.0f : 0.0f);
    f = P(SUBMODE) == 1 ? 0.0f : P(SUBMODE) == 2 ? (float)P(E3AMT) * v->e3 : w;
    sa = place(x, w);
    sb = place(P(SUBWAVE) + (P(SUBMODE) == 0 ? x : 0), f);
    if (P(UPPER) == 1) {
        sa += 64 * 16;
        sb += 64 * 16;
    }
    x = P(SCAN) ? 2047 : 2047 & ~15;         /* one whole wave at a time, or (not the original's way) in between */
    sa &= x;
    sb &= x;
    v->slot = sa >> 4;
    osc_build(v->wa, &v->built_a, (uint32_t)P(TABLE), sa);
    if (P(SUBMODE) != 3)
        osc_build(v->wb, &v->built_b, (uint32_t)P(TABLE), sb);

    /* the filter's voltage: ten octaves from 20 Hz, 8 bits of them */
    c = (float)(g.lock_c >= 0 ? g.lock_c : P(CUT)) * (10.0f / 63.0f) + (float)P(E1CUT) * (10.0f / 62.0f) * v->e1
        + (key - 24.0f) * (1.0f / 12.0f) * KF[P(KEYCUT) & 7] + (P(VELCUT) ? (v->vel - 0.75f) * 4.0f : 0.0f)
        + (P(MODCUT) ? lfo * mod * 4.0f : 0.0f) + (P(TOUCHF) ? v->prs * 4.0f : 0.0f) + (bd & 2 ? g.bend * 4.0f : 0.0f);
    c = fm_clampf(c, 0.0f, 10.0f);
    if (g.quant)
        c = (float)(int32_t)(c * 25.5f) * (1.0f / 25.5f);
    c = fm_clampf(c + TOL_F[n] * g.tol, 0.0f, 9.97f);
    f = 20.0f * fm_exp2f(c) * (3.14159265f / FS2);
    f = f * (1.0f + f * f * (0.33333333f + f * f * (0.13333333f + f * f * 0.05396825f)));    /* tan */
    v->tg = f / (1.0f + f);
    k = FEEDBACK * (float)P(RES) * (1.0f / 60.0f) * (1.0f + TOL_Q[n] * g.tol);
    v->tk = k;

    /* the amplifier's: 60 dB in a straight line, 8 bits of them */
    cv = v->e2 * PF(E2LOUD) + (P(TOUCHL) ? (v->prs - 0.4f) * 0.25f : 0.0f) - (P(VELAMP) ? (1.0f - v->vel) * 0.4f : 0.0f)
         - (P(MODLOUD) ? mod * 0.25f * (1.0f - lfo) : 0.0f);
    f = fm_clampf(key * (1.0f / 60.0f), 0.0f, 1.0f);
    x = P(KEYLOUD);
    cv -= x < 4 ? (float)(4 - x) * 0.14f * (1.0f - f) : (float)(x - 4) * 0.18f * f;
    cv = fm_clampf(cv, 0.0f, 1.0f);
    if (g.quant)
        cv = (float)(int32_t)(cv * 255.0f) * (1.0f / 255.0f);
    f = cv <= 0.0f || v->e2 <= 0.0f ? 0.0f : fm_exp2f((cv - 1.0f) * 9.96578f) * (cv < 0.0625f ? cv * 16.0f : 1.0f);
    f *= 1.0f + TOL_G[n] * g.tol;
    bas = 1.0f - g.basis;                    /* voices 1 3 5 7 left, 2 4 6 8 right, as far as BASIS lets them */
    v->tl = n & 1u ? f * bas : f;
    v->tr = n & 1u ? f : f * bas;
}

/* one pole of the ladder: the pair's current is tanh(in) - tanh(out), here by its first terms */
#define POLE(s) \
    h = u + s; \
    h = 1.0f - 0.33333333f * (h * h - u * s); \
    if (h < 0.25f) \
        h = 0.25f; \
    h *= (u - s) * vg; \
    u = h + s; \
    s = u + h

/* one voice, one control block, added into the 88.2 kHz bus */
static void voice_run(voice_t *v, uint32_t n, float *bus)
{
    const float inv = 1.0f / (2.0f * (float)CB);
    const float scale = DRIVE / (17.0f * 127.0f * 2134.19f);
    const int8_t *wa = v->wa, *wb = v->wb;
    float dg, dk, dl, dr, s1, s2, s3, s4, vg, vk, vl, vr, vd, dd, G, K, D, L, R;
    uint32_t i, pa, pb, ia, ib;
    int32_t hold, lb = P(SUBMODE) == 3 ? 0 : 9;
    if (v->wait == 0u || v->wait > g.tick) {
        voice_tick(v, n);
        v->wait = (uint8_t)g.tick;
    }
    v->wait--;
    if (v->g == 0.0f) {                      /* from silence: the filter is where it should be when the VCA opens */
        v->g = v->tg;
        v->k = v->tk;
        v->d = 1.0f / (1.0f + v->k * (v->g * v->g) * (v->g * v->g));
    }
    G = v->g + (v->tg - v->g) * 0.5f;        /* a held voltage arrives through its capacitor: about 1 ms */
    K = v->k + (v->tk - v->k) * 0.5f;
    L = v->gl + (v->tl - v->gl) * 0.5f;
    R = v->gr + (v->tr - v->gr) * 0.5f;
    D = 1.0f / (1.0f + K * (G * G) * (G * G));
    dg = (G - v->g) * inv;
    dk = (K - v->k) * inv;
    dd = (D - v->d) * inv;
    dl = (L - v->gl) * inv;
    dr = (R - v->gr) * inv;
    vg = v->g; vk = v->k; vd = v->d; vl = v->gl; vr = v->gr;
    pa = v->pa; pb = v->pb; ia = v->ia; ib = v->ib;
    hold = v->dac;
    s1 = v->s1; s2 = v->s2; s3 = v->s3; s4 = v->s4;
    for (i = 0; i < 2u * CB; i++) {
        float u, h, fb, t;
        /* the converter: what it held, its whole steps, and the start of the next, each for as long as it lasts */
        int32_t acc = hold * (int32_t)dac[i].rem;
        pa += ia;
        pb += ib;
        hold = wa[pa >> 25] * 8 + wb[pb >> 25] * lb;
        if (dac[i].full) {
            acc += hold << 10;
            pa += ia;
            pb += ib;
            hold = wa[pa >> 25] * 8 + wb[pb >> 25] * lb;
            if (dac[i].full > 1u) {
                acc += hold << 10;
                pa += ia;
                pb += ib;
                hold = wa[pa >> 25] * 8 + wb[pb >> 25] * lb;
            }
        }
        acc += hold * (int32_t)dac[i].part;
        u = (float)acc * scale;
        vg += dg; vk += dk; vd += dd; vl += dl; vr += dr;
        t = vg * vg;
        fb = (1.0f - vg) * (s4 + vg * (s3 + vg * (s2 + vg * s1)));
        u -= vk * ((t * t * u + fb) * vd);   /* the feedback, solved without a delay in the loop */
        POLE(s1);
        POLE(s2);
        POLE(s3);
        POLE(s4);
        bus[2u * i] += u * vl;
        bus[2u * i + 1u] += u * vr;
    }
    v->pa = pa; v->pb = pb;
    v->dac = hold;
    v->s1 = s1; v->s2 = s2; v->s3 = s3; v->s4 = s4;
    v->g = G; v->k = K; v->d = D; v->gl = L; v->gr = R;
    if (v->st2 == ST_R && v->e2 <= 0.0f && L < 0.0001f && R < 0.0001f) {
        v->on = 0;
        v->e2 = v->e1 = 0.0f;
        v->gl = v->gr = 0.0f;
    }
}

/* -------------------------------------------------------------- effects --- */
static const float HB[11] = {0.31610564f, -0.09968328f, 0.05346028f, -0.03215931f, 0.01975663f, -0.01188912f, 0.00681404f, -0.00361858f, 0.00171578f, -0.00067957f, 0.00018886f};
#define HB_C 0.49997729f
#define OUT (1.6f / DRIVE)
#define HB_N 11
#define HB_H (2u * HB_N - 1u)
static float hb_o[2][HB_H + CB], hb_e[2][HB_N - 1u + CB];    /* the odd samples and the even ones, each after its history */

#define CH_N 2048u
#define DL_N 32768u                          /* 0.74 s */
static float ch_buf[CH_N] PLAT_POOL;
static int16_t dl_l[DL_N] PLAT_POOL, dl_r[DL_N] PLAT_POOL;
static const uint16_t RV_LEN[8] = {1123, 1327, 1559, 1801, 2027, 2309, 2557, 2843};
static const uint16_t RV_AT[8] = {0, 1123, 2450, 4009, 5810, 7837, 10146, 12703};
#define RV_TOTAL 15546u
static float rv_buf[RV_TOTAL] PLAT_POOL;
static struct {
    uint32_t cw, dw, rp[8];
    float ch_ph, ch_mix, d_time, d_mix, lp_l, lp_r, r_mix, rlp[8];
} fx;

static const float DIV_BEATS[8] = {0.125f, 0.25f, 1.0f / 3.0f, 0.375f, 0.5f, 0.75f, 1.0f, 1.5f};
float eng_div_beats(uint32_t i) { return DIV_BEATS[i & 7u]; }

static inline float ch_tap(float d)
{
    int32_t i = (int32_t)d;
    float f = d - (float)i, a = ch_buf[(fx.cw - (uint32_t)i) & (CH_N - 1u)], b = ch_buf[(fx.cw - (uint32_t)i - 1u) & (CH_N - 1u)];
    return a + (b - a) * f;
}

static void effects(float *l, float *r)
{
    uint32_t i, k;
    float cm = PF(CHORUS), dm = PF(DMIX), rm = PF(RMIX), fbk = PF(DFB) * 0.92f, dark = 0.75f - 0.6f * PF(RDARK), dt, a, b, m1, m2, m3, m4;
    float decay = 0.62f + 0.355f * PF(RSIZE), dstep, cstep, rstep, tstep;
    dt = fm_clampf(60.0f / g.bpm * DIV_BEATS[P(DTIME) & 7] * FS, 64.0f, (float)DL_N - 200.0f);
    if (fx.d_time == 0.0f)
        fx.d_time = dt;
    tstep = (dt - fx.d_time) * 0.02f / (float)CB;       /* a new time glides, as tape would */
    dstep = (dm * dm - fx.d_mix) * (0.1f / (float)CB);
    cstep = (cm - fx.ch_mix) * (0.1f / (float)CB);
    rstep = (rm * rm * 0.9f - fx.r_mix) * (0.1f / (float)CB);
    fx.ch_ph += TICK * 0.43f;
    if (fx.ch_ph >= 1.0f)
        fx.ch_ph -= 1.0f;
    a = fm_sinf(fx.ch_ph * 6.2831853f);
    b = fm_sinf(fx.ch_ph * 6.2831853f + 1.5707963f);
    m1 = 480.0f + 170.0f * a;
    m2 = 620.0f + 170.0f * b;
    m3 = TICK * 0.43f * 6.2831853f * 170.0f * b / (float)CB;       /* the taps' slopes over the block */
    m4 = -TICK * 0.43f * 6.2831853f * 170.0f * a / (float)CB;
    for (i = 0; i < CB; i++) {
        float x, y, in, dl, dr, s, o[8], sum;
        int32_t di;
        /* ensemble: two moving copies, one a side */
        fx.ch_mix += cstep;
        ch_buf[fx.cw & (CH_N - 1u)] = 0.5f * (l[i] + r[i]);
        x = ch_tap(m1);
        y = ch_tap(m2);
        m1 += m3;
        m2 += m4;
        fx.cw++;
        l[i] = l[i] * (1.0f - 0.35f * fx.ch_mix) + 0.75f * fx.ch_mix * x;
        r[i] = r[i] * (1.0f - 0.35f * fx.ch_mix) + 0.75f * fx.ch_mix * y;
        /* delay: side to side, darker each time round */
        fx.d_time += tstep;
        fx.d_mix += dstep;
        di = (int32_t)fx.d_time;
        s = fx.d_time - (float)di;
        k = fx.dw - (uint32_t)di;
        dl = (float)dl_l[k & (DL_N - 1u)] + s * (float)(dl_l[(k - 1u) & (DL_N - 1u)] - dl_l[k & (DL_N - 1u)]);
        dr = (float)dl_r[k & (DL_N - 1u)] + s * (float)(dl_r[(k - 1u) & (DL_N - 1u)] - dl_r[k & (DL_N - 1u)]);
        dl *= 1.0f / 16384.0f;
        dr *= 1.0f / 16384.0f;
        fx.lp_l += (dl - fx.lp_l) * 0.38f;
        fx.lp_r += (dr - fx.lp_r) * 0.38f;
        in = 0.5f * (l[i] + r[i]);
        dl_l[fx.dw & (DL_N - 1u)] = (int16_t)fm_clampf((in + fbk * fx.lp_r) * 16384.0f, -32767.0f, 32767.0f);
        dl_r[fx.dw & (DL_N - 1u)] = (int16_t)fm_clampf(fbk * fx.lp_l * 16384.0f, -32767.0f, 32767.0f);
        fx.dw++;
        l[i] += fx.d_mix * fx.lp_l;
        r[i] += fx.d_mix * fx.lp_r;
        /* space: eight lines into each other (Householder) */
        fx.r_mix += rstep;
        in = 0.35f * (l[i] + r[i]);
        for (k = 0, sum = 0.0f; k < 8u; k++) {
            fx.rlp[k] += (rv_buf[RV_AT[k] + fx.rp[k]] - fx.rlp[k]) * dark;
            o[k] = fx.rlp[k];
            sum += o[k];
        }
        sum *= 0.25f;
        for (k = 0; k < 8u; k++) {
            rv_buf[RV_AT[k] + fx.rp[k]] = (k & 1u ? -in : in) + (o[k] - sum) * decay;
            if (++fx.rp[k] >= RV_LEN[k])
                fx.rp[k] = 0;
        }
        l[i] += fx.r_mix * (o[0] - o[2] + o[4] - o[6]);
        r[i] += fx.r_mix * (o[1] - o[3] + o[5] - o[7]);
    }
}

/* clean to -3 dB, then bends, and never passes full scale */
static inline float bend(float x)
{
    float a = fm_fabsf(x);
    if (a <= 0.7f)
        return x;
    a = 0.7f + 0.3f * fm_tanhf((a - 0.7f) * (1.0f / 0.3f));
    return x < 0.0f ? -a : a;
}

static float bus[4u * CB];
static float lowc[2][2];

/* nothing below hearing: 12 dB an octave under 24 Hz (a sub two octaves down eats headroom, and no speaker plays it) */
static void low_cut(float *x, float *z)
{
    const float g = 0.00170970f, k = 1.41421356f, a = 1.0f / (1.0f + g * (g + k));
    float s1 = z[0], s2 = z[1];
    uint32_t i;
    for (i = 0; i < CB; i++) {
        float v1 = a * (s1 + g * (x[i] - s2)), v2 = s2 + g * v1;
        s1 = 2.0f * v1 - s1;
        s2 = 2.0f * v2 - s2;
        x[i] -= k * v1 + v2;
    }
    if (fm_fabsf(s1) + fm_fabsf(s2) < 1e-12f)
        s1 = s2 = 0.0f;                      /* (never a denormal tail) */
    z[0] = s1;
    z[1] = s2;
}

void eng_render(float *l, float *r)
{
    uint32_t i, k;
    control();
    for (i = 0; i < 4u * CB; i++)
        bus[i] = 0.0f;
    for (i = 0; i < NVOICE; i++)
        if (vo[i].on)
            voice_run(&vo[i], i, bus);
    /* 88.2 -> 44.1 kHz: a half-band filter: its taps on the odd samples, the middle one on the even */
    for (k = 0; k < 2u; k++) {
        float *o = hb_o[k], *e = hb_e[k], *out = k ? r : l;
        for (i = 0; i < CB; i++) {
            e[HB_N - 1u + i] = bus[4u * i + k];
            o[HB_H + i] = bus[4u * i + 2u + k];
        }
        for (i = 0; i < CB; i++) {
            const float *q = o + i + HB_N - 1u;                     /* the middle pair: q[0], q[1] */
            float a = HB_C * e[i];
            int32_t j;
            for (j = 0; j < HB_N; j++)
                a += HB[j] * (q[1 + j] + q[-j]);
            out[i] = OUT * a;
        }
        for (i = 0; i < HB_H; i++)
            o[i] = o[i + CB];
        for (i = 0; i < HB_N - 1u; i++)
            e[i] = e[i + CB];
    }
    low_cut(l, lowc[0]);
    low_cut(r, lowc[1]);
    effects(l, r);
    for (i = 0; i < CB; i++) {
        l[i] = bend(l[i]);
        r[i] = bend(r[i]);
    }
}

void eng_panic(void)
{
    uint32_t i;
    eng_all_off();
    for (i = 0; i < NVOICE; i++) {
        vo[i].on = 0;
        vo[i].e1 = vo[i].e2 = vo[i].gl = vo[i].gr = 0.0f;
    }
    for (i = 0; i < DL_N; i++)
        dl_l[i] = dl_r[i] = 0;
    for (i = 0; i < RV_TOTAL; i++)
        rv_buf[i] = 0.0f;
}

void eng_init(void)
{
    uint32_t i;
    g.bpm = 100.0f;
    g.lock_w = g.lock_c = -1;
    eng_hardware(2, 32, 40);
    for (i = 0; i < NVOICE; i++) {
        vo[i].built_a = vo[i].built_b = -1;
        vo[i].pa = i * 1234567891u;          /* sixteen counters that never start together */
        vo[i].pb = i * 2718281829u + 1111111111u;
        vo[i].pitch = 60.0f;
    }
}

int32_t eng_slot(void) { return vo[g.newest].on ? vo[g.newest].slot : (P(UPPER) == 1 ? 64 : 0) + P(WAVE); }
float eng_env(int which) { const voice_t *v = &vo[g.newest]; return !v->on ? 0.0f : which == 1 ? v->e1 : which == 2 ? v->e2 : v->e3; }
uint32_t eng_voices(void)
{
    uint32_t i, n = 0;
    for (i = 0; i < NVOICE; i++)
        n += vo[i].on;
    return n;
}
