/* SPDX-License-Identifier: MPL-2.0 */
/* A program: one signed byte a parameter, in the original's own numbers (0..63, some knobs in steps of 2 or 4 as its
 * converter read them) and under its own names. X(id, name on the panel, lowest, highest, default, step, how it reads)
 * Append only: saved programs keep their order. */
#pragma once
enum { F_NUM, F_TABLE, F_SLOT, F_ONOFF, F_SCAN, F_SUB, F_SEMI, F_DETU, F_KEYB, F_SHAPE, F_ATT, F_DEC, F_LDEL, F_GLIDE, F_HZ, F_CUT, F_E3, F_DIV, F_ARP, F_OCT, F_PCT, F_BD, F_BI, F_GATE };
#define PARAM_LIST(X) \
    /* the analog panel */ \
    X(LDELAY,   "DELAY",      0,  60,   0, 4, F_LDEL) \
    X(LSHAPE,   "WAVESHAPE",  0,   3,   0, 1, F_SHAPE) \
    X(LRATE,    "RATE",       0,  62,  40, 2, F_HZ) \
    X(A1,       "ATTACK",     0,  60,   0, 4, F_ATT) \
    X(D1,       "DECAY",      0,  62,  34, 2, F_DEC) \
    X(S1,       "SUSTAIN",    0,  62,  20, 2, F_NUM) \
    X(R1,       "RELEASE",    0,  62,  30, 2, F_DEC) \
    X(CUT,      "CUTOFF",     0,  63,  40, 1, F_CUT) \
    X(RES,      "EMPHASIS",   0,  60,   0, 4, F_NUM) \
    X(WAVE,     "WAVES OSC",  0,  63,   0, 1, F_SLOT) \
    X(SUBWAVE,  "WAVES SUB",  0,  63,   0, 1, F_NUM) \
    X(E1CUT,    "ENV1 VCF",   0,  62,  20, 2, F_NUM) \
    X(E1WAVE,   "ENV1 WAVES", 0,  62,   0, 2, F_NUM) \
    X(E2LOUD,   "ENV2 LOUDN", 0,  63,  58, 1, F_NUM) \
    X(A2,       "ATTACK",     0,  60,   0, 4, F_ATT) \
    X(D2,       "DECAY",      0,  62,  40, 2, F_DEC) \
    X(S2,       "SUSTAIN",    0,  63,  52, 1, F_NUM) \
    X(R2,       "RELEASE",    0,  62,  30, 2, F_DEC) \
    X(A3,       "ATTACK",     0,  63,   0, 1, F_ATT) \
    X(D3,       "DECAY",      0,  63,  20, 1, F_DEC) \
    X(E3AMT,    "ENV3 ATT",   0,  63,  32, 1, F_E3) \
    X(MOD,      "MOD WHEEL",  0,  63,   0, 1, F_NUM) \
    /* the digital panel */ \
    X(TABLE,    "WT",         0,  37,   0, 1, F_TABLE) \
    X(UPPER,    "UW",         0,   1,   0, 1, F_ONOFF) \
    X(SUBMODE,  "SW",         0,   3,   0, 1, F_SUB) \
    X(KEYWAVE,  "KW",         0,   7,   0, 1, F_NUM) \
    X(KEYCUT,   "KF",         0,   7,   2, 1, F_NUM) \
    X(KEYLOUD,  "KL",         0,   7,   4, 1, F_NUM) \
    X(MODWAVE,  "MW",         0,   1,   0, 1, F_ONOFF) \
    X(MODCUT,   "MF",         0,   1,   0, 1, F_ONOFF) \
    X(MODLOUD,  "ML",         0,   1,   0, 1, F_ONOFF) \
    X(MODOSC,   "MO",         0,   1,   1, 1, F_ONOFF) \
    X(MODSUB,   "MS",         0,   1,   1, 1, F_ONOFF) \
    X(E3OSC,    "EO",         0,   1,   0, 1, F_ONOFF) \
    X(E3SUB,    "ES",         0,   1,   0, 1, F_ONOFF) \
    X(TOUCHW,   "TW",         0,   1,   0, 1, F_ONOFF) \
    X(TOUCHF,   "TF",         0,   1,   0, 1, F_ONOFF) \
    X(TOUCHL,   "TL",         0,   1,   0, 1, F_ONOFF) \
    X(TOUCHM,   "TM",         0,   1,   0, 1, F_ONOFF) \
    X(VELCUT,   "VF",         0,   1,   0, 1, F_ONOFF) \
    X(VELAMP,   "VL",         0,   1,   1, 1, F_ONOFF) \
    X(BENDTO,   "BD",         0,   7,   1, 1, F_BD) \
    X(BENDINT,  "BI",         0,   3,   0, 1, F_BI) \
    X(DETU,     "DETU",       0,   7,   2, 1, F_DETU) \
    X(KEYB,     "KEYB",       0,   3,   0, 1, F_KEYB) \
    X(SEMI1,    "SEMIT 1",  -24,  36,   0, 1, F_SEMI) \
    X(SEMI2,    "SEMIT 2",  -24,  36,   0, 1, F_SEMI) \
    X(SEMI3,    "SEMIT 3",  -24,  36,   0, 1, F_SEMI) \
    X(SEMI4,    "SEMIT 4",  -24,  36,   0, 1, F_SEMI) \
    X(SEMI5,    "SEMIT 5",  -24,  36,   0, 1, F_SEMI) \
    X(SEMI6,    "SEMIT 6",  -24,  36,   0, 1, F_SEMI) \
    X(SEMI7,    "SEMIT 7",  -24,  36,   0, 1, F_SEMI) \
    X(SEMI8,    "SEMIT 8",  -24,  36,   0, 1, F_SEMI) \
    X(ARPMODE,  "ARPEGGIO",   0,   4,   0, 1, F_ARP) \
    X(ARPDIV,   "RATE",       0,   7,   1, 1, F_DIV) \
    X(ARPOCT,   "OCTAVES",    1,   4,   1, 1, F_OCT) \
    X(ARPGATE,  "GATE",       5, 127,  70, 2, F_GATE) \
    X(ARPLATCH, "LATCH",      0,   1,   0, 1, F_ONOFF) \
    /* not in the original */ \
    X(SCAN,     "SCAN",       0,   1,   0, 1, F_SCAN) \
    X(VDETUNE,  "DETUNE",     0,  63,   0, 1, F_NUM) \
    X(GLIDE,    "GLIDE",      0,  63,   0, 1, F_GLIDE) \
    X(CHORUS,   "ENSEMBLE",   0,  63,   0, 1, F_PCT) \
    X(DMIX,     "DELAY",      0,  63,   0, 1, F_PCT) \
    X(DTIME,    "TIME",       0,   7,   3, 1, F_DIV) \
    X(DFB,      "FEEDBACK",   0,  63,  28, 1, F_PCT) \
    X(RMIX,     "SPACE",      0,  63,   0, 1, F_PCT) \
    X(RSIZE,    "SIZE",       0,  63,  40, 1, F_PCT) \
    X(RDARK,    "DARK",       0,  63,  35, 1, F_PCT)

#define X(id, name, lo, hi, def, step, fmt) P_##id,
enum { PARAM_LIST(X) NPARAM };
#undef X
