/* SPDX-License-Identifier: MPL-2.0 */
/* Notes in (keys, MIDI), the arpeggiator, the step sequencer and their clock; runs inside the render. */
#pragma once
#include <stdint.h>

#define NSTEP 64u
#define NPAT 8u
typedef struct {
    uint8_t note[4];                        /* 0: none */
    uint8_t vel, len;                       /* len: steps it sounds, 1.. */
    int8_t wave, cut;                       /* this step's own wave and cutoff, -1 none */
} step_t;
typedef struct {
    uint8_t len, bpm, swing, rsv;           /* steps 1..64, 40..240, 0..12 (24ths of a step late) */
    step_t s[NSTEP];
} pattern_t;
extern pattern_t pat[NPAT];
extern volatile uint8_t pat_now;

enum { SQ_ON, SQ_OFF, SQ_PRESS, SQ_ALLOFF, SQ_PANIC, SQ_PLAY, SQ_STOP };
void seq_send(uint32_t type, uint32_t a, uint32_t b);   /* from the main loop */
void seq_midi(uint32_t pkt);                 /* a USB-MIDI packet, inside the render */
void seq_run(void);                          /* once a control block, before eng_render */
void seq_config(int clock_auto, int channel);   /* follow an external clock; MIDI channel 1..16, 0 all */
void seq_skip(uint32_t step, int32_t note);  /* just recorded a little early: do not play it at once */

int seq_playing(void);
int seq_external(void);                      /* an external clock leads */
float seq_step_pos(void);                    /* where the pattern is, in steps */
float seq_bpm(void);
void seq_clear(pattern_t *p);
