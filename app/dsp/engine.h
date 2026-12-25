/* SPDX-License-Identifier: MPL-2.0 */
/* The synth: eight voices of two wavetable oscillators, an analog-style filter and amplifier each, three envelopes and
 * an LFO, then ensemble, delay and space. No I/O of its own: seq.c feeds it notes, app.c edits the program. */
#pragma once
#include <stdint.h>
#include "params.h"

#define NVOICE 8
#define CB 32u                              /* control block: 32 frames, 0.73 ms */

extern volatile int8_t eng_p[NPARAM];       /* the program being played (the UI writes bytes, the render reads them) */

void eng_init(void);
void eng_note_on(int32_t note, uint32_t vel);
void eng_note_off(int32_t note);
void eng_notes_off(const uint32_t set[4]);   /* bit n & 31 of set[n / 32]: several at once */
void eng_pressure(int32_t note, uint32_t v);          /* note < 0: every voice */
void eng_bend(float x);                     /* the wheel, -1..1: the program says what it bends */
void eng_wheel(uint32_t v);
void eng_all_off(void);                     /* let every note go */
void eng_panic(void);                       /* silence now */
void eng_lock(int32_t wave, int32_t cut);   /* a sequencer step's own wave and cutoff, -1 none */
void eng_tempo(float bpm);
void eng_tune(float cents);
void eng_hardware(uint32_t steps, uint32_t tolerance, uint32_t basis);   /* software ticks 0 fine, 1 9.4 ms, 2 38.5 ms;
                                             * how much the voice cards differ; the stereo base: 0..63 */
void eng_render(float *l, float *r);        /* CB frames, full scale +-1 */

float eng_attack_s(int32_t v);               /* what the numbers mean: seconds, Hz */
float eng_decay_s(int32_t v);
float eng_lfo_hz(int32_t v);
float eng_cut_hz(int32_t v);
int32_t eng_slot(void);                     /* the newest voice's wave now, 0..127 in the ring (table, then upper) */
float eng_env(int which);                   /* the newest voice's envelope 1..3 now */
uint32_t eng_voices(void);                  /* how many sound */
void eng_wave(uint32_t table, int32_t slot16, int8_t out[64]);   /* half a wave of the ring, slot16: 1/16 slots */
