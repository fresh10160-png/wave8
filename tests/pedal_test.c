/* SPDX-License-Identifier: MPL-2.0 */
/* The sustain pedal (CC 64) through seq.c and the engine, on a PC.
 * cc -O2 -DPLAT_HOST -Ibase/include -Iapp/dsp tests/pedal_test.c app/dsp/seq.c app/dsp/engine.c -lm */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "engine.h"
#include "seq.h"
static int fails;
#define CHECK(c, ...) do { int ok_ = (c); printf("%s  ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); fails += !ok_; } while (0)
#define X(id, name, lo, hi, def, step, fmt) def,
static const int8_t DEF[] = {PARAM_LIST(X)};
#undef X
static float l[1 << 17], r[CB];
static int run(double s) { int i, n = (int)(s * 44100); for (i = 0; i + (int)CB <= n; i += CB) { seq_run(); eng_render(l + i, r); } return i; }
static void midi(uint32_t st, uint32_t a, uint32_t b) { seq_midi(st << 8 | a << 16 | b << 24); }
static void on(int n) { midi(0x90, (uint32_t)n, 100); }
static void off(int n) { midi(0x80, (uint32_t)n, 0); }
static void ped(int v) { midi(0xB0, 64, (uint32_t)v); }
static void fresh(void)      /* a sound that ends at once when its key goes */
{
    seq_send(SQ_PANIC, 0, 0); run(.02); memcpy((void *)eng_p, DEF, NPARAM);
    eng_p[P_ARPMODE] = 0; eng_p[P_ARPLATCH] = 0; eng_p[P_KEYB] = 0; eng_p[P_A2] = 0; eng_p[P_S2] = 63; eng_p[P_R2] = 0; eng_p[P_R1] = 0; eng_p[P_GLIDE] = 0; run(.02);
}
static int voices(void) { run(.15); return (int)eng_voices(); }
static double hz(void)       /* the loudest pitch between C2 and C6, to a semitone */
{
    int n = run(.4), k, best = 0; double top = 0;
    for (k = 36; k <= 84; k++) { double f = 440 * pow(2, (k - 69) / 12.), a = 0, b = 0; int i; for (i = 4096; i < n; i++) { double p = 2 * M_PI * f * i / 44100; a += l[i] * cos(p); b += l[i] * sin(p); } a = a * a + b * b; if (a > top) top = a, best = k; }
    return best;
}
int main(void)
{
    int i;
    eng_init(); for (i = 0; i < (int)NPAT; i++) { seq_clear(&pat[i]); pat[i].bpm = 120; }
    fresh(); on(60); off(60); CHECK(voices() == 0, "without the pedal a key stops when let go");
    fresh(); ped(127); on(60); on(64); on(67); off(60); off(64); off(67); CHECK(voices() == 3, "pedal down: a chord let go sounds on"); ped(0); CHECK(voices() == 0, "pedal up: it stops");
    fresh(); on(60); ped(127); off(60); CHECK(voices() == 1, "the pedal after the key, before it is let go"); ped(0); CHECK(voices() == 0, "and up");
    fresh(); ped(127); on(60); on(64); off(60); ped(0); CHECK(voices() == 1, "pedal up: a key still down stays"); off(64); CHECK(voices() == 0, "until it is let go");
    fresh(); ped(127); for (i = 0; i < 6; i++) { on(60); run(.01); off(60); run(.01); } CHECK(voices() == 1, "one key struck six times under the pedal: %d voice", (int)eng_voices()); ped(0); CHECK(voices() == 0, "and none after it");
    fresh(); ped(127); on(60); off(60); on(60); ped(0); CHECK(voices() == 1, "struck again and held: pedal up leaves it"); off(60); CHECK(voices() == 0, "until it is let go");
    fresh(); ped(64); on(60); off(60); CHECK(voices() == 1, "64 is down"); ped(63); CHECK(voices() == 0, "63 is up");
    fresh(); ped(127); for (i = 0; i < 24; i++) { on(40 + i); off(40 + i); run(.005); } CHECK(voices() == 8, "24 notes under the pedal: %d voices", (int)eng_voices()); ped(0); CHECK(voices() == 0, "none stays behind");
    fresh(); ped(127); on(60); off(60); midi(0xB0, 123, 0); CHECK(voices() == 0, "CC 123 ends them"); on(62); off(62); CHECK(voices() == 1, "the pedal is still down"); midi(0xB0, 121, 0); CHECK(voices() == 0, "CC 121 lifts it");
    fresh(); ped(127); on(60); off(60); seq_send(SQ_PANIC, 0, 0); CHECK(voices() == 0, "OCT- + OCT+ silences"); on(60); off(60); CHECK(voices() == 0, "and lifts the pedal");
    /* one voice: the last note rings, and it is the last note that ends */
    fresh(); eng_p[P_KEYB] = 3; ped(127); on(60); off(60); on(67); off(67); { double a = hz(); CHECK(a == 67, "mono: the last key sounds (%g)", a); } ped(0); CHECK(voices() == 0, "mono: pedal up, silence");
    fresh(); eng_p[P_KEYB] = 3; eng_p[P_R2] = 44; ped(127); on(60); on(67); off(67); off(60); run(.2); ped(0); { double a = hz(); CHECK(a == 67, "mono: it fades at its own pitch (%g)", a); }
    fresh(); eng_p[P_KEYB] = 3; ped(127); on(60); on(67); off(67); ped(0); { double a = hz(); CHECK(a == 60, "mono: pedal up, back to the key still down (%g)", a); } off(60); CHECK(voices() == 0, "mono: and it ends");
    /* the arpeggio keeps its chord */
    fresh(); eng_p[P_ARPMODE] = 1; eng_p[P_ARPGATE] = 60; ped(127); on(60); off(60); on(67); off(67); { int a = 0, k; for (k = 0; k < 60; k++) { run(.02); a |= eng_voices() > 0; } CHECK(a, "arpeggio: runs on under the pedal"); }
    { int lo = 0, hi = 0, k; for (k = 0; k < 30; k++) { run(.02); { double e = 0, f = 0, a = 0, b = 0; int i2; for (i2 = 0; i2 < 882; i2++) { double p = 2 * M_PI * 261.63 * i2 / 44100, s = 2 * M_PI * 392. * i2 / 44100; e += l[i2] * cos(p); f += l[i2] * sin(p); a += l[i2] * cos(s); b += l[i2] * sin(s); } e = e * e + f * f; a = a * a + b * b; if (e + a > 1) { if (e > a) lo++; else hi++; } } } CHECK(lo > 2 && hi > 2, "arpeggio: both keys are in it (%d, %d)", lo, hi); }
    ped(0); run(.4); CHECK(voices() == 0, "arpeggio: pedal up, it stops");
    fresh(); eng_p[P_ARPMODE] = 1; on(60); ped(127); off(60); ped(0); run(.4); CHECK(voices() == 0, "arpeggio: the key gone, then the pedal");
    printf(fails ? "\n%d FAILED\n" : "\nall ok\n", fails); return fails != 0;
}
