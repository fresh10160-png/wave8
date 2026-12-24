# How close SCAN-8 is to a PPG Wave 2.2

SCAN-8 rebuilds what is publicly documented, checks some of it against recordings of a real PPG Wave, estimates the rest,
and says which is which. [tests/engine_test.c](../tests/engine_test.c) checks the first table against theory.

## Rebuilt from documentation

| Part | In SCAN-8 | Source |
|---|---|---|
| Oscillator clock | 183 824 Hz (25 MHz / 8 / 17), every step held, no smoothing. Alias tones land where an exact simulation of the counter puts them, within 0.6 dB | [1] |
| Two oscillators, one converter | They take turns and are never added; the second lasts 9 parts of 17, the first 8 | [1] |
| End of a table | Past 63 a sweep runs on into the upper waves, below 0 as well: a ring (UW 0) | [11] |
| Pitch | A 20-bit counter, its top 7 bits the address. Steps of 0.175 Hz: an A at 55 Hz can sit 2.8 cents off | [2] |
| Waves | 128 samples, 8 bits, half a wave stored and the other half mirrored, 64 to a table, the ones between key waves interpolated, 60..63 the same four in every table | [2] [3] [4] |
| Envelopes | Straight lines from software. Straight on the wave, exponential at the filter (volts per octave) and at the amplifier (decibels) | [5] |
| Envelope knobs | 16 steps of attack, 32 of decay, sustain 1 and release, 64 of sustain 2; attack up to 14 s, decay and release up to 30 s; above 52 the loudness swell finishes by itself | [4] [6] |
| Filter | Four-pole ladder of the SSM 2044 kind, the passband sinks as emphasis rises, it sings at the end of the knob | [7] [8] |
| Codes and ranges | WT UW SW KW KF KL MW MF ML MO MS EO ES TW TF TL TM VF VL BD BI DETU KEYB 0..3 SEMIT 1..8, knobs 0..63 | [4] |
| Voices | 8 / 4 / 2 / 1 notes, a transposition for each voice, odd voices left and even ones right | [4] [9] |

## Checked against recordings

91 public recordings of the Wave 2.2's factory programs on a real PPG Wave [12] (SynthMania's is a Wave 2.3 that switches to 2.2), one voice on each stereo channel, were measured. No
recording and no part of one is in SCAN-8.

| What | On the recordings | In SCAN-8 |
|---|---|---|
| Steps of the software | A moving pitch stays put for 40.1 ms, then jumps (program 72) | 39.9 ms since 1.2 (it was 9.4) |
| Two oscillators apart | Most differences are whole multiples of 0.175 Hz | The same counter |
| Detuning of the sub | Mostly about 12.5 cents, a few about 7 | DETU 3: 12.5, DETU 2: 7 since 1.2 (11 and 6) |
| Release | A straight line in decibels, through more than 60 dB (programs 69, 70, 72) | The same |
| Stereo | Left and right share nothing: alternate voices | BASIS at its end |
| Tone of all programs together | median spectrum | From 800 Hz to 16 kHz mostly within 3 dB since 1.2 (it was up to 12 dB brighter). Different notes and patches, so only a rough guide |

**F01..F20.** For twenty of the recordings a program searched SCAN-8's knobs for the setting whose notes measure most like
the recorded ones: 12 harmonics and 10 bands above them at up to 12 moments, and the loudness curve. The best is 0.4 dB off
on average (F01, after program 43), most are 1.5 to 4, the worst are about 5 (F09, F19); differences under 1.5 dB count as
none. Some settings were then rounded by hand. The knobs were searched for, not read from PPG's program data, and the
waves are still SCAN-8's own: what remains different is mostly them. Program 17's sweep looks like the ring above: it
collapses to a few harmonics about half a second in and builds up again. F02 does so where its second oscillator passes 63.

Which DETU number gives which of the two detunings is a guess.

## Estimated

- **A new key.** Whether it waits for the next 40 ms step is not known. SCAN-8 serves it at once. A published measurement
  of a Wave 2.3 gives 38.4 ms for the refresh of filter and amplifier [1]. GLO, HARDWARE, TICKS chooses 9 ms or none.
- **Time of each knob step** between the shortest and the longest, the 60 dB span of the amplifier, 8 bits of control
  voltage, the drive into the filter, the amount of difference between voice cards (TOLERANCE), the LFO's range and depth,
  the cents of DETU 1 and 4.

## Different on purpose or by necessity

- **The wavetables are not PPG's.** Tables 00..29 are computed after published descriptions of the originals [10], number for
  number, so a patch sheet gives the same kind of sweep, not the same waves. 30..37 are SCAN-8's own.
- One sound at a time: no second group (KEYB 4..8, splits) and no eight-track sequencer. The FM-1 has 27 keys.
- UW 2 (a sweep stops at the end of its table), SCAN SMOOTH, GLIDE, DETUNE, ENSEMBLE, DELAY and SPACE were not there.
  F01..F52 use UW 2 (F02 does not) and none of the others.

## Sources

1. Till Kopper, Demystifying the PPG wave 2.2 & 2.3: https://till-kopper.de/ppg-wave_demystfied.html
2. PPG Webpages, Wave 2.2: https://ppg.synth.net/wave22/
3. Jacajack, PPG Wave EPROM data extraction: https://jacajack.github.io/music/2019/12/10/PPG-EPROM.html
4. PPG Wave 2.2 Bedienungsanleitung (Hermann Seib's copy): https://www.hermannseib.com/documents/wave22getxt.pdf
5. Owners' notes on the CEM 3360 and the envelopes: https://gearspace.com/threads/behringer-ppg-wave.1321587/
6. PPG Wave 2, Electronics & Music Maker, July 1981: https://www.muzines.co.uk/articles/ppg-wave-2-synthesiser/2693 (the Wave 2's times)
7. SSI2144 data sheet, the SSM2044's successor with the same circuit: https://www.soundsemiconductor.com/downloads/ssi2144datasheet.pdf
8. PPG Wave, Wikipedia: https://en.wikipedia.org/wiki/PPG_Wave
9. Behringer Wave review, Audiofanzine: https://en.audiofanzine.com/hybrid-synth/behringer/bbg-wave/editorial/reviews/testing-the-behringer-wave.html
10. Microwave wavetable descriptions: https://medias.audiofanzine.com/files/mw-wavetables-476510.pdf
11. Waldorf Edition, PPG Wave 2.V manual: https://www.scribd.com/document/368739948/Waldorf-Edition-Manual-EN-pdf
12. SynthMania, PPG Wave 2.2 audio demos: https://www.synthmania.com/ppg_wave_2.html
