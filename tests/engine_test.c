/* SPDX-License-Identifier: MPL-2.0 */
/* The engine alone on a PC, measured against what is known of the original (docs/ACCURACY.md).
 * cc -O2 -DPLAT_HOST -Ibase/include -Iapp/dsp tests/engine_test.c app/dsp/engine.c -lm */
#include <math.h>
#include <complex.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
static int fails;
#define CHECK(c, ...) do { int ok_ = (c); printf("%s  ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); fails += !ok_; } while (0)
#define X(id, name, lo, hi, def, step, fmt) def,
static const int8_t DEF[] = {PARAM_LIST(X)};
#undef X
#define FDAC (25e6 / 8 / 17)
#define N 44096
static float out[1 << 21];
static int run(int n) { int i; for (i = 0; i + (int)CB <= n; i += CB) { float r[CB]; eng_render(out + i, r); } return i; }
static double mag(const float *x, int n, double f) { double a = 0, b = 0; for (int i = 0; i < n; i++) { double w = 0.5 - 0.5 * cos(2 * M_PI * i / n), p = 2 * M_PI * f * i / 44100; a += w * x[i] * cos(p); b += w * x[i] * sin(p); } return 4 * sqrt(a * a + b * b) / n; }
static double db(double x) { return 20 * log10(x + 1e-12); }
static void quiet(void) { eng_all_off(); eng_panic(); run(4096); }
static void plain(void)      /* one steady oscillator, everything else out of the way */
{
    memcpy((void *)eng_p, DEF, NPARAM);
    eng_p[P_SUBMODE] = 3; eng_p[P_CUT] = 63; eng_p[P_RES] = 0; eng_p[P_E1CUT] = 0; eng_p[P_KEYCUT] = 0; eng_p[P_VELAMP] = 0;
    eng_p[P_S1] = 62; eng_p[P_S2] = 63; eng_p[P_E2LOUD] = 63; eng_p[P_KEYLOUD] = 4; eng_p[P_R2] = 0; eng_p[P_MOD] = 0;
    eng_hardware(0, 0, 0);
}
static double peak_near(double f, double span, double *at) { double best = 0; for (double c = -span; c <= span; c += span / 200) { double m = mag(out, N, f + c); if (m > best) best = m, *at = f + c; } return best; }
/* the same oscillator done exactly: a 20-bit counter at 183 824 Hz, every step held, and the spectrum of that */
static double exact(int note, const int8_t half[64], double f)
{
    uint32_t inc = (uint32_t)(440 * pow(2, (note - 69) / 12.) * 1048576 / FDAC + .5), ph = 0;
    int n = (int)(FDAC), i; double complex s = 0; double T = 1 / FDAC, w = 2 * M_PI * f, tot = n * T;
    for (i = 0; i < n; i++) { uint32_t q; double t = i * T, win = 0.5 - 0.5 * cos(2 * M_PI * t / tot); ph = (ph + inc) & 1048575; q = ph >> 13; s += win * (q < 64 ? half[q] : -half[127 - q]) / 127. * (cexp(-I * w * (t + T)) - cexp(-I * w * t)) / (-I * w); }
    return 4 * cabs(s) / tot;
}
int main(void)
{
    double at = 0; int i, n;
    eng_init(); plain();
    /* pitch: the counter's units */
    eng_p[P_WAVE] = 60;
    for (n = 33; n <= 93; n += 20) { double f = 440 * pow(2, (n - 69) / 12.), want = floor(f * 1048576 / FDAC + .5) * FDAC / 1048576; quiet(); eng_note_on(n, 127); run(22050); run(44100); peak_near(want, 0.6, &at); CHECK(fabs(at - want) < 0.05, "note %d: %.3f Hz, the counter's nearest is %.3f (%+.2f cents from equal temperament)", n, at, want, 1200 * log2(want / f)); }
    /* the grit: what is not a harmonic, against the exact counter */
    { int8_t half[64]; eng_p[P_WAVE] = 63; eng_wave(0, 63 * 16, half);
      for (n = 72; n <= 96; n += 12) { double inc = floor(440 * pow(2, (n - 69) / 12.) * 1048576 / FDAC + .5), f = inc * FDAC / 1048576, h, r, sum = 0, worst = 0; int c = 0; quiet(); eng_note_on(n, 127); run(22050); run(44100); h = mag(out, N, f); r = exact(n, half, f);
        for (int k = 1; k < 9000 && c < 12; k += 1) { double q = fabs(k * f - round(k * f / FDAC) * FDAC), d = fabs(q / f - round(q / f)) * f, e, m, att; if (k * f < FDAC / 2 || q > 9000 || q < 100 || d < 6) continue; e = db(exact(n, half, q) / r); if (e < -78) continue; m = db(mag(out, N, q) / h); att = -20 * log10(1 + pow(q / (20 * pow(2, 9.97)), 2)) * 2; m -= att; if (fabs(m - e) > worst) worst = fabs(m - e); sum += m - e; c++; if (c <= 3) printf("        alias of harmonic %d at %.0f Hz: %.1f dB, exact %.1f dB\n", k, q, m, e); }
        CHECK(c == 0 || worst < 3, "saw %.0f Hz: %d alias tones, at most %.1f dB from the exact ones", f, c, worst); } }
    /* two oscillators on one converter: 8 parts and 9 parts of 17 */
    { double a, b; eng_p[P_SUBMODE] = 1; eng_p[P_WAVE] = 60; eng_p[P_SUBWAVE] = 60; eng_p[P_DETU] = 6; quiet(); eng_note_on(57, 127); run(22050); run(44100); a = peak_near(220, 1, &at); b = peak_near(440, 1, &at); CHECK(fabs(b / a - 9 / 8.) < 0.03, "sub to main oscillator %.3f (9 / 8 = 1.125)", b / a); }
    plain();
    /* filter */
    { static const int H[4] = {8, 20, 28, 44}; double m[2][4], f = floor(55 * 1048576 / FDAC + .5) * FDAC / 1048576, worst = 0; eng_p[P_WAVE] = 63; for (int c = 0; c < 2; c++) { eng_p[P_CUT] = c ? 32 : 63; quiet(); eng_note_on(33, 127); run(22050); run(44100); for (i = 0; i < 4; i++) m[c][i] = mag(out, N, f * H[i]); }
      for (i = 0; i < 4; i++) { double r = f * H[i] / eng_cut_hz(32), e = db(m[1][i] / m[0][i]) + 40 * log10(1 + r * r); if (fabs(e) > worst) worst = fabs(e); } CHECK(worst < 4, "four poles at %.0f Hz: within %.1f dB of the straight theory down to -46 dB", eng_cut_hz(32), worst); }
    eng_p[P_WAVE] = 60; eng_p[P_CUT] = 50; { double a, b; quiet(); eng_note_on(33, 60); run(22050); run(44100); a = mag(out, N, 55); eng_p[P_RES] = 52; run(22050); run(44100); b = mag(out, N, 55); CHECK(fabs(db(b / a) + 20 * log10(1 + 4.35 * 52 / 60)) < 1.5, "emphasis 52 takes %.1f dB from the bass (1 + k: %.1f)", db(b / a), -20 * log10(1 + 4.35 * 52 / 60)); }
    eng_p[P_RES] = 60; for (i = 20; i <= 56; i += 18) { double f0 = eng_cut_hz(i), m; eng_p[P_CUT] = (int8_t)i; quiet(); eng_note_on(12, 127); run(88200); run(44100); m = peak_near(f0, f0 * .12, &at); CHECK(fabs(1200 * log2(at / f0)) < 100 && m > 0.02, "full emphasis sings at %.0f Hz: %+.0f cents, %.1f dB", f0, 1200 * log2(at / f0), db(m)); }
    /* envelopes: straight lines, decibels at the amplifier */
    plain(); eng_p[P_WAVE] = 60; eng_p[P_S2] = 0; eng_p[P_D2] = 40; quiet(); eng_note_on(69, 127); { double T = eng_decay_s(40), l[4]; run((int)(44100 * 1.2 * T) + 64); for (i = 0; i < 4; i++) { float pk = 0; int c = (int)(44100 * T * (.2 + .2 * i)); for (int j = c - 200; j < c + 200; j++) pk = fmaxf(pk, fabsf(out[j])); l[i] = db(pk); } CHECK(fabs(l[0] - l[1] - 12) < .7 && fabs(l[1] - l[2] - 12) < .7 && fabs(l[2] - l[3] - 12) < .7, "a decay of %.2f s falls %.1f, %.1f, %.1f dB a fifth of it (12 each)", T, l[0] - l[1], l[1] - l[2], l[2] - l[3]); }
    /* the ends of a table: round the ring (UW 0), or stop (UW 2) */
    { int8_t was[NPARAM]; for (i = 0; i < NPARAM; i++) was[i] = eng_p[i];
      static const int8_t C[7][5] = {{0, 40, 62, 0, 103}, {2, 40, 62, 0, 59}, {2, 0, 62, 0, 59}, {2, 63, 0, 0, 63}, {2, 60, 0, 0, 60}, {1, 10, 20, 0, 94}, {0, 10, 48, 0, 58}};
      for (i = 0; i < 7; i++) { plain(); eng_p[P_UPPER] = C[i][0]; eng_p[P_WAVE] = C[i][1]; eng_p[P_E1WAVE] = C[i][2]; eng_p[P_A1] = 0; eng_p[P_D1] = 62; eng_p[P_S1] = 62; quiet(); eng_note_on(57, 127); run(8820); CHECK(eng_slot() == C[i][4], "UW %d, WAVES %d + ENV1 %d: wave %d of the ring (%d)", C[i][0], C[i][1], C[i][2], (int)eng_slot(), C[i][4]); }
      plain(); eng_p[P_UPPER] = 2; eng_p[P_WAVE] = 5; eng_p[P_KEYWAVE] = 7; quiet(); eng_note_on(21, 127); run(8820); CHECK(eng_slot() == 0, "UW 2, keys below the table: wave %d", (int)eng_slot()); for (i = 0; i < NPARAM; i++) eng_p[i] = was[i]; }
    eng_hardware(1, 0, 0); { int steps = 0; float last = 0; double lv; quiet(); eng_note_on(69, 127); run(13 * 32 * 60); for (i = 1; i < 60; i++) { float pk = 0; for (int j = 0; j < 200; j++) pk = fmaxf(pk, fabsf(out[i * 13 * 32 - 210 + j])); lv = db(pk); if (last && last - lv > .2) steps++; last = (float)lv; } CHECK(steps > 50, "software ticks: %d steps in 60 ticks of 9.4 ms", steps); }
    /* a swell above 52 goes on when the key is let go; below it does not */
    for (i = 48; i <= 56; i += 8) { plain(); eng_p[P_A2] = (int8_t)i; eng_p[P_R2] = 20; quiet(); eng_note_on(60, 127); run(4410); eng_all_off(); run(44100); CHECK((eng_env(2) > 0) == (i > 52), "attack %d, key let go early: the swell %s", i, eng_env(2) > 0 ? "goes on" : "ends"); }
    /* levels */
    memcpy((void *)eng_p, DEF, NPARAM); eng_hardware(1, 32, 40); { float pk = 0; quiet(); for (int k = 0; k < 8; k++) eng_note_on(48 + 3 * k, 127); run(44100); for (i = 0; i < N; i++) pk = fmaxf(pk, fabsf(out[i])); CHECK(pk <= 1.0f && pk > 0.3f, "eight notes peak at %.2f", pk); }
    eng_p[P_R2] = 24; eng_all_off(); run(441000); { float pk = 0; run(4096); for (i = 0; i < 4096; i++) pk = fmaxf(pk, fabsf(out[i])); CHECK(pk < 1e-5f && eng_voices() == 0, "silent after release (%.1e), %u voices", pk, eng_voices()); }
    /* random programs: never a NaN, never over */
    srand(3); { int bad = 0; float pk = 0;
#define X(id, name, lo, hi, def, step, fmt) eng_p[P_##id] = (int8_t)(lo + rand() % (hi - lo + 1));
        for (int t = 0; t < 600; t++) { PARAM_LIST(X) eng_hardware((uint32_t)rand() % 3, (uint32_t)rand() % 64, (uint32_t)rand() % 64); eng_tempo(40 + rand() % 200); for (int k = 0; k < 6; k++) { eng_note_on(24 + rand() % 80, 1 + rand() % 127); run(2000); if (rand() & 1) eng_note_off(24 + rand() % 80); for (i = 0; i < 1984; i++) { if (!isfinite(out[i])) bad++; pk = fmaxf(pk, fabsf(out[i])); } } eng_bend((rand() % 5) / 2.f - 1); eng_pressure(-1, rand() % 128); eng_wheel(rand() % 128); eng_lock(rand() % 65 - 1, rand() % 65 - 1); if (rand() % 4 == 0) eng_all_off(); }
        CHECK(!bad && pk <= 1.0f, "600 random programs: %d bad samples, peak %.3f", bad, pk); }
#undef X
    printf(fails ? "\n%d FAILED\n" : "\nall ok\n", fails); return fails != 0;
}
