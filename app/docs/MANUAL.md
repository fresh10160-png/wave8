# SCAN-8

SCAN-8 is a wavetable synth for the M-VAVE FM-1, after the PPG Wave 2.2 of 1982. It lives on the FM-1 alone, no phone needed.

## Install

Back up your own sounds from the firmware you have now: SCAN-8 can overwrite them when it saves. Connect the FM-1,
switched on and at least half charged, by USB to a computer or an Android phone, open the
[installer](https://fresh10160-png.github.io/wave8/install/) in Chrome or Edge, and leave the cable alone until it is done.

![The update screen: the wavetable fills as SCAN-8 is written](img/update.png "While SCAN-8 is being installed")

## First minutes

1. SCAN-8 always starts on F01. You can play during the opening picture; a key, a button or a knob ends it.
2. Turn PRESETS for another sound: F01 to F64 are SCAN-8's, U01 to U80 yours.
3. Start with WAVES OSC and ENV1 WAVES. The first picks a place in the table, the second how far envelope 1 travels
   through it. That movement is the sound of this kind of synth.

![HOME: the wavetable as a landscape, the wave that sounds in white](img/home.png "HOME")

## The controls

| Control | What it does |
| --- | --- |
| PRESETS | the sound |
| ALGORITHM | the wavetable (WT) |
| K1 to K4 | what the bottom of the screen says |
| The same button again | the next page of that section. SELECT goes through all of them |
| HOME | wave, envelope to wave, cutoff, emphasis; then the filter |
| EDIT | waves; WT UW SW DETU; keys to wave, filter and loudness (KW KF KL); the bender (BD BI) |
| ENV | ENV 1 filter and waves, ENV 2 loudness, ENV 3 pitch (EO ES) or sub waves (SW 2) |
| LFO | MOD WHEEL is the depth; MW MF ML MO MS choose where it goes |
| SEL | KEYB 0 to 3: 8, 4, 2 or 1 notes. Then touch, velocity and SEMIT 1 to 8 |
| FX | ensemble, delay, space: not in the original |
| ARP | direction, rate, octaves, gate, latch |
| SEQ | the sequencer |
| GLO | the sound out, the hardware settings |
| SAVE | keep the sound (on SEQ and GLO: patterns and settings) |
| OCT- with OCT+ | all notes off |

Knobs read from 0 to 63 and switches carry the Wave 2.2's own names, so settings from its manual or a patch sheet can be
typed in. The screen says what each code does.

![EDIT, second page: WT, UW, SW and DETU, each with what it does](img/codes.png "EDIT, second page")

## Sounds

F01 to F20 are set after recordings of a real PPG Wave; F01 to F52 use only what it had, and UW 2.

**The tables.** 00 to 29 follow the originals number by number: the same kind of sweep, not the same waves. 30 to 37 are new. A table
ends with four waves that every table shares: 60 triangle, 61 pulse, 62 square, 63 saw. What happens when WAVES
OSC plus ENV1 WAVES reaches past them is up to UW on the EDIT page:

- UW 0: the original's way. The sweep jumps through the four and runs on into the upper waves. An orange line on the PLAY
  page says so.
- UW 1: the upper waves in place of the table.
- UW 2: the sweep stops at wave 59 and stays in its table (not in the original). The factory sounds use this, but F02, whose second
  oscillator goes round as the original's does.

**The envelopes.** Envelope 2 works in decibels, as the original's amplifier did. A slow attack stays quiet for long and then rises
fast. Above 52 it finishes even when you let go early.

![ENV 1: straight lines with the times they take](img/env.png "ENV 1")

**One key, many notes.** SEMIT transposes each voice by itself. With KEYB 2 and 0, 3, 7, 10 one key plays a minor seventh: that is
WAREHOUSE STAB. Hold SEL and turn any of them to move all eight.

**The hardware** (GLO, second page):

- TICKS: how coarsely the software moves the filter and the loudness. FINE is smooth, 40 MS, the default, is how often a real
  PPG Wave moves (measured on a recording), and 9 MS lies between.
- TOLERANCE: how unlike the eight analog voices are.
- BASIS: odd voices left, even voices right, from mono to full width.

![GLO, second page: TICKS, TOLERANCE and BASIS](img/hardware.png "GLO, second page")

## Patterns and steps

Eight patterns of up to 64 steps. A step can keep its own wave and cutoff.

| How | What to do |
| --- | --- |
| Step by step | while stopped: REC, then play notes or chords. SEL is a rest. REC ends it |
| Live | PLAY, then REC and play. Turns of WAVES OSC and CUTOFF are recorded too |
| By hand | on the SEQ page the 16 white keys switch the 16 steps. Hold one and turn K1 to K4: note, gate, wave, cutoff |
| Bars | OCT- and OCT+, or the first four black keys |
| Clear | SEL twice on the SEQ page |

![Recording step by step](img/steprec.png "Recording step by step")

## Effects and the finish

FX has an ensemble, a delay and SPACE, a room. The original had none of them, and F01 to F52 do without.

## Saving and files

A star beside the number means the sound was changed: save it before you switch off, changes that are not saved are gone. Press SAVE,
choose a slot with K1, write a name with K2 and K3, and press SAVE again. On the SEQ and GLO pages SAVE keeps patterns and settings.

The [backup page](https://fresh10160-png.github.io/wave8/backup/) copies your sounds, patterns and settings to a file, and back.

## With other gear

- SPEAKER AUTO (GLO): while a phone or computer takes the sound over USB, the FM-1's speaker and headphone output rest.
  Choose ON when the FM-1 also feeds another device through its headphone output.
- USB LEVEL FULL: the recording is always at full level, MASTER only sets the speaker.
- CLOCK AUTO: a MIDI clock at MIDI IN or over USB leads the sequencer, the arpeggiator and the delay. Start and Stop run
  the pattern.
- MIDI controllers: 1 modulation, 64 sustain pedal, 70 wave, 71 emphasis, 72 release, 73 attack, 74 cutoff, 91 space, 93 ensemble, 94 delay.
  The pedal also holds what you play on the FM-1's own keys, and the arpeggiator's chord.

## Close to the original, and not

- **Rebuilt from what is documented:** the 184 kHz clock, two oscillators that take turns at one converter, straight envelopes, the
  filter's kind, the codes and ranges.
- **Set after recordings** of a real PPG Wave: F01 to F20, the 40 ms ticks, the detunings.
- **Not PPG's:** the wavetables are computed after published descriptions. None of PPG's ROM data is here.
- **Different:** one sound at a time, no splits and no eight-track sequencer. No Wave 2.2 was at hand.

[More about it](https://github.com/fresh10160-png/wave8/blob/main/docs/ACCURACY.md).

## Back to another firmware

The [installer](https://fresh10160-png.github.io/wave8/install/) puts M-VAVE's own firmware back; any other FM-1 firmware goes on from its own page.

SCAN-8 is not affiliated with PPG, Waldorf or M-VAVE. You install it at your own risk.
