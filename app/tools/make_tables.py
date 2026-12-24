#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""SCAN-8's wavetables, computed from formulas (nothing is taken from any instrument's ROM) -> dsp/tables.h

The format is the 1982 one: a table is 64 waves of 128 samples of 8 bits. Only the first half of a wave is kept; the
second half is its mirror image, upside down, so every wave is an odd function (a sum of sines) without DC. A table
holds key waves some slots apart (8, 4, 2 or 1: a table that changes fast needs more of them); the waves between two
keys are their mix. Slots 60..63 are the same in every table: triangle, pulse, square, saw.

Tables 00..29 follow the published descriptions of the 1982 tables, number for number: what kind of sweep each one is.
The waves themselves are not theirs. Tables 30..37 are SCAN-8's own."""
import math, random, sys
from pathlib import Path
N, K = 64, 9                                    # half a wave; keys a table (slots 0, 8 .. 64)
TH = [math.pi * (i + 0.5) / N for i in range(N)]

def add(h):                                     # {harmonic: amplitude} -> half a wave
    return [sum(a * math.sin(k * t) for k, a in h.items() if 0 < k < 62) for t in TH]

def signs(h, seed=0):                           # the same spectrum, flatter: alternate the signs as a chirp would
    n = max(h) if h else 1
    return {k: a * (1 if math.cos(math.pi * k * k / n + seed) >= 0 else -1) for k, a in h.items()}

def norm(w):                                    # even loudness, never over 8 bits
    pk = max(abs(x) for x in w) or 1
    rms = math.sqrt(sum(x * x for x in w) / N) or 1
    g = min(1 / pk, 0.62 / rms)
    return [max(-127, min(127, round(127 * g * x))) for x in w]

def saw(n=60, tilt=1.0): return {k: 1 / k ** tilt for k in range(1, n)}
def peak(k, c, w): return math.exp(-((k - c) / w) ** 2)
def formant(cs, base=1.0, f0=110.0, floor=0.02):  # cs: [(Hz, width Hz, level)] at f0
    return {k: sum(l * peak(k * f0, c, w) for c, w, l in cs) + floor / k ** base for k in range(1, 50)}
def mix(a, b, t):
    return {k: a.get(k, 0) * (1 - t) + b.get(k, 0) * t for k in set(a) | set(b)}
def seq(frames, t):                             # step through a list of spectra
    x = t * (len(frames) - 1); i = min(int(x), len(frames) - 2)
    return mix(frames[i], frames[i + 1], x - i)

VOW = {"a": [(730, 130, 1), (1090, 140, .6), (2440, 220, .22)], "e": [(530, 110, 1), (1840, 180, .5), (2480, 220, .3)],
       "i": [(280, 90, 1), (2250, 200, .45), (2950, 240, .3)], "o": [(480, 110, 1), (840, 130, .55), (2410, 240, .1)],
       "u": [(300, 90, 1), (760, 130, .3), (2240, 240, .06)]}
def vox(order, t, f0=110.0): return signs(seq([formant(VOW[v], f0=f0) for v in order], t))


def lp(k, fc, o=4): return 1 / math.sqrt(1 + (k / fc) ** (2 * o))
def hp(k, fc, o=3): return 1 / math.sqrt(1 + (fc / k) ** (2 * o))
def reso(src, fc, q, w=.8, o=4): return {k: a * lp(k, fc, o) + q * k ** -.4 * peak(k, fc, w + .05 * fc) for k, a in src.items()}
def ex(a, b, t): return a * (b / a) ** t             # an even sweep in octaves
SAW, SQR, PLS = saw(), {k: 1 / k for k in range(1, 60, 2)}, {k: 1 / k ** .35 for k in range(1, 56)}

# ---- 00..29: after the descriptions of the originals
def resonance(t): return add({1: 1} if t == 0 else reso(SAW, ex(1.2, 34, t), .8 * min(1, 5 * t)))
def twin(t):
    a, b = reso(SAW, ex(1.2, 22, t), .7 * min(1, 5 * t)), {k: .9 * peak(k, ex(4, 46, t), 1.4) * min(1, 4 * t) for k in range(3, 58)}
    return add({k: a.get(k, 0) + b.get(k, 0) for k in range(1, 60)})
def mallet(t): return add(seq([{1: 1}, {1: 1, 4: .35}, {1: .9, 4: .6, 10: .2}, {1: .8, 4: .6, 10: .5, 3: .15}, {1: .7, 3: .3, 6: .5, 10: .6, 17: .3}, {1: .6, 4: .4, 9: .6, 16: .5, 25: .4}], t))
def sqsweep(t): return add({1: 1} if t == 0 else reso(SQR, ex(1.3, 44, t), .16))
def bell(t): return add({1: 1, 2: .15, **{p: (.12 + 1.0 * t + (2.2 * (t - .78) if t > .78 else 0)) * a for p, a in ((9, .5), (14, .62), (21, .6), (27, .5), (34, .55), (43, .4), (52, .3))}})
def pulsweep(t): return add(signs({k: a * (lp(k, ex(1.6, 50, t), 3) + .9 * peak(k, ex(3, 44, t), 3)) for k, a in PLS.items()}, 1))
def sawsweep(t): return add({1: 1} if t == 0 else reso(SAW, ex(1.2, 48, t), .16))
def mellow(t): return add({1: 1} if t == 0 else reso(SAW, ex(1.1, 20, t), 0, o=2))
def highpass(t):                                 # opens upward until slot 25, and comes back
    u = t / .417 if t < .417 else 1 - .85 * (t - .417) / .583
    return add(signs({k: a * hp(k, ex(1.5, 17, u)) for k, a in saw(58, .55).items()}, 1))
def midform(t): return add(signs({1: .55, **{k: .06 / k ** .3 + peak(k, 5 + 9 * t, 2.1) + .5 * peak(k, 12 + 14 * t, 2.4) for k in range(2, 50)}}, 1))
def resohigh(t): return add(signs({1: .25, **{k: peak(k, 7 + 13 * t, 1.5) + .8 * peak(k, 16 + 24 * t, 1.8) for k in range(2, 58)}}, .5))
def wind(t):
    c = math.sin(math.pi * t)
    return add({1: 1, 2: .3 + .5 * c, **{k: peak(k, 3 + 3 * c, 1.3) * (.4 + .4 * c) + .25 * c * peak(k, 9, 3) for k in range(3, 24)}})
def highform(t): return add({1: .6, 2: .2, **{k: .9 * peak(k, 12 + 36 * t, 2.6) for k in range(3, 60)}})
def clip(t):
    ph = 2 * math.pi * 2.5 * t
    return add(signs({1: .22, **{k: (.5 + .5 * math.cos(ph + k * .9)) * (k / 20) ** .5 * lp(k, 46) for k in range(4, 58)}}, .9))
def organ(t):
    reg = [{1: 1}, {1: 1, 2: .5}, {1: 1, 3: .6}, {1: .9, 2: .8, 3: .6}, {1: .8, 2: .8, 4: .7}, {1: .8, 3: .7, 6: .5}, {1: .7, 2: .7, 4: .6, 8: .5}, {2: .9, 4: .7, 6: .5, 1: .5},
           {1: .8, 4: .7, 8: .6}, {1: .6, 3: .6, 5: .4, 8: .5}, {1: .7, 2: .6, 3: .6, 4: .5, 6: .5, 8: .5}, {1: .6, 6: .6, 12: .5}, {1: .5, 2: .6, 4: .6, 8: .6, 16: .5},
           {1: .6, 5: .5, 10: .5, 16: .4}, {1: .5, 3: .5, 6: .5, 12: .5, 24: .4}, {1: .5, 2: .5, 4: .5, 8: .5, 16: .5, 32: .4}]
    return add(reg[min(15, round(t * 15))])
def squaresaw(t): return add(mix({1: .5, 2: .9, 3: .8, 5: .2, 7: .15}, saw(56, .85), t))
def wild(t): return add(signs({k: (abs(math.cos(math.pi * (k * .13 + 5.3 * t * (1 + k * .045)))) ** 3) / k ** .25 * lp(k, 44) for k in range(1, 56)}, 1.7))
def polated(t):
    s = round(t * 15); high = math.exp(-((t - .667) / .16) ** 2)
    return add({1: 1, 2: 0 if s in (4, 7, 13) else .8 * (1 - t), **{k: high * .55 * peak(k, 30, 9) for k in range(12, 56)}, 3: .25 if s % 3 == 1 else 0})
def transient(t):
    u = abs(2 * t - 1)
    return add(signs({k: a * lp(k, ex(1.3, 46, u)) for k, a in saw(58, .6).items()}, 1))
def epiano(t): return add({1: 1, 2: .32 + .2 * t, 3: .12, **{k: (.10 + .16 * t) * abs(math.sin(k * 1.37)) * lp(k, 34) for k in range(6, 48)}, 14: .3 + .15 * t})
def robot(t):
    s = round(t * 60); rnd = random.Random(1000 + s // 2)
    if s == 0: return add({1: 1})
    c = rnd.uniform(1.5, 6) if (s // 2) % 2 else rnd.uniform(14, 44)
    return add({1: .45, **{k: peak(k, c, 1.1 + c * .05) for k in range(2, 58)}})
def strong(t): return add({1: 1 - .65 * t, **{k: 1.1 * min(1, 1.6 * t) * peak(k, 4 + 34 * t, 1.2 + 2 * t) for k in range(2, 58)}})
def bumps(t, at, w): return sum(a * math.exp(-((t - p) / w) ** 2) for p, a in at)
def percorgan(t):
    if t == 0: return add({1: 1})
    b = bumps(t, ((.07, 1), (.34, .75), (.58, .6), (.8, .5)), .055)
    return add({1: .8, 2: .5, 3: .4, 6: .7 * b, 8: .6 * b, 12: .6 * b * (1 - t), 16: .6 * b * t, 24: .5 * b * t, 4: .25})
def clipsweep(t): return add(signs({1: .3, **{k: hp(k, ex(2, 26, t), 2) * lp(k, 52) for k in range(2, 58)}}, 1.1))
def harmonics(t):
    n = 1 + round(t * 30)
    return add({1: .8, 2: .3, n: .9} if n > 2 else {1: 1, 2: .3 * (n - 1)})
def echoes(t):
    b = math.exp(-t * 7) + bumps(t, ((.36, .7), (.7, .4)), .05)
    return add({1: 1, **{k: b * (1 / k ** .45) * (.4 + peak(k, 8 + 16 * t, 5)) for k in range(2, 48)}})
def brassform(t): return add({k: a * (.35 + 2.4 * peak(k, 5 + 7 * t, 2.2) + 2.8 * peak(k, 13 + 13 * t, 3)) for k, a in saw(58, .8).items()})
def vocal(t): return add(signs(seq([formant(VOW[v], f0=130, floor=.04) for v in "ouaeiaou"], t), 2))
def sync(t):
    r = 1 + 7 * t
    return [(((x / math.pi) * r) % 1) * -2 + 1 for x in TH]
def pwm(t):
    n = max(3, round(64 - 61 * t))
    return [1.0 if i < n else 0.0 for i in range(N)]
def upper(t): return add(seq([{1: 1}, {3: 1}, {5: 1, 1: .3}, {8: 1, 1: .3}, {12: .9, 3: .5}, {17: .8, 5: .5}, {24: .7, 8: .6}, {31: .6, 11: .6, 1: .4}, {40: .5, 20: .6, 10: .5, 1: .5}], t))

# ---- 30..37: SCAN-8's own
def glass(t):
    sets = [{1: 1}, {1: 1, 4: .5}, {1: .9, 4: .6, 9: .4}, {1: .8, 5: .4, 9: .5, 14: .35}, {1: .7, 6: .3, 13: .5, 21: .35}, {1: .6, 7: .3, 17: .5, 29: .4}]
    return add(seq(sets, t))
def cold(t):
    pr = [1, 2, 7, 11, 13, 19, 23, 31, 37, 43]
    return add(signs({p: (1 / (1 + i * .35)) * (1 if i < 2 else min(1, max(0, t * 9 - i + 2))) for i, p in enumerate(pr)}, 1))
def ice(t): return add({1: 1 - .5 * t, 2: .35, **{k: .8 * peak(k, 6 + 34 * t, 1.6) for k in range(3, 50)}})
def choir(t): return add(signs(seq([formant(VOW[v], f0=165, floor=.05) for v in "uoaoe"], t), 2))
def strings(t): return add({k: a * (.35 + .65 * abs(math.cos(k * (0.2 + 1.3 * t)))) for k, a in saw(60, .9).items()})
def fm(c, m, top): return lambda t: [math.sin(c * x + top * t * math.sin(m * x)) for x in TH]
def fold(t): return [math.sin((1 + 8.5 * t) * math.sin(x)) for x in TH]
def dust(t):
    rnd = random.Random(99); n = [rnd.uniform(-1, 1) for _ in range(N)]; w = [math.sin(x) for x in TH]
    m = max(1, int(16 - 15 * t)); s = [n[(i // m) * m] for i in range(N)]
    return [a * (1 - .8 * t) + b * (.25 + .6 * t) for a, b in zip(w, s)]

# name, waves, log2 of the slots between two keys
TABLES = [("RESONANCE", resonance, 3), ("TWIN PEAK", twin, 3), ("MALLET", mallet, 3), ("SQUARE SWEEP", sqsweep, 3), ("BELL", bell, 3),
          ("PULSE SWEEP", pulsweep, 3), ("SAW SWEEP", sawsweep, 3), ("MELLOW SAW", mellow, 3), ("HIGHPASS", highpass, 2), ("MID FORMANT", midform, 3),
          ("HIGH RESO", resohigh, 3), ("WIND", wind, 3), ("HIGH FORMANT", highform, 3), ("CLIPPED", clip, 2), ("ORGAN", organ, 2),
          ("SQUARE TO SAW", squaresaw, 3), ("WILD FORMANT", wild, 1), ("INTERPOLATED", polated, 2), ("TRANSIENT", transient, 2), ("E PIANO", epiano, 3),
          ("ROBOT", robot, 0), ("STRONG HIGHS", strong, 3), ("PERC ORGAN", percorgan, 1), ("CLIP SWEEP", clipsweep, 3), ("HARMONICS", harmonics, 1),
          ("TWO ECHOES", echoes, 1), ("BRASS FORMANT", brassform, 3), ("VOCAL", vocal, 2), ("SYNC", sync, 1), ("PULSE WIDTH", pwm, 0),
          ("GLASS", glass, 3), ("COLD", cold, 3), ("ICE", ice, 3), ("CHOIR", choir, 3), ("STRINGS", strings, 3), ("FM 2:7", fm(2, 7, 3), 3), ("FOLD", fold, 3), ("DUST", dust, 3)]
def keyset(f, sh):
    n = -(-60 // (1 << sh)) + 1
    return [norm(f(min(1.0, (i << sh) / 60))) for i in range(n)]
data = [(n, keyset(f, sh), sh) for n, f, sh in TABLES] + [("UPPER", keyset(upper, 3), 3)]
std = [norm([1 - abs(2 * x / math.pi - 1) for x in TH]), norm([1 if i < 6 else -.05 for i in range(N)]), norm([1.0] * N), norm([1 - x / math.pi for x in TH])]

if __name__ == "__main__":
    assert all(len(n) <= 13 for n, _, _ in data)
    at, off = [], 0
    for _, ks, _ in data: at.append(off); off += len(ks)
    o = ["/* made by tools/make_tables.py: do not edit */", "#pragma once", "#include <stdint.h>", f"#define NTABLES {len(TABLES)}", f"#define TB_UPPER {len(TABLES)}",
         "static const char *const TABLE_NAME[NTABLES] = {" + ", ".join(f'"{n}"' for n, _, _ in TABLES) + "};",
         f"static const uint16_t TB_AT[{len(data)}] = {{" + ",".join(map(str, at)) + "};      /* a table's first key wave */",
         f"static const uint8_t TB_SH[{len(data)}] = {{" + ",".join(str(sh) for _, _, sh in data) + "};      /* log2 of the slots between its keys */",
         f"static const int8_t TB[{off}][64] = {{"]
    for n, ks, _ in data: o.append("  /* " + n + " */\n" + "\n".join("  {" + ",".join(map(str, w)) + "}," for w in ks))
    o += ["};", "static const int8_t TB_STD[4][64] = {"] + ["  {" + ",".join(map(str, w)) + "}," for w in std] + ["};"]
    Path(__file__).resolve().parents[1].joinpath("dsp/tables.h").write_text("\n".join(o) + "\n")
    # the update loader's picture (loader/ldr_screen.c): 17 waves of one table
    n, ks, sh = data[1]
    def at_slot(s):
        k, f = s >> sh, (s & ((1 << sh) - 1)) / (1 << sh)
        return [round(x + (y - x) * f) for x, y in zip(ks[min(k, len(ks) - 1)], ks[min(k + 1, len(ks) - 1)])]
    Path(__file__).resolve().parents[1].joinpath("loader/ldr_wave.h").write_text("/* made by tools/make_tables.py: do not edit */\n"
        "static const int8_t LDR_WAVE[17][64] = {\n" + "".join("  {" + ",".join(map(str, at_slot(min(59, i * 59 // 16)))) + "},\n" for i in range(17)) + "};\n")
    if len(sys.argv) > 1:
        from PIL import Image, ImageDraw
        W, H = 250, 150; im = Image.new("RGB", (W * 8, H * 5), (8, 16, 52)); d = ImageDraw.Draw(im)
        for q, (n, ks, sh) in enumerate(data):
            ox, oy = (q % 8) * W, (q // 8) * H; d.text((ox + 6, oy + 4), f"{q:02d} {n}", fill=(255, 255, 255))
            for j in range(9):
                w = ks[min(len(ks) - 1, round(j * 7.5 / (1 << sh)))]; full = w + [-x for x in reversed(w)]
                d.line([(ox + 15 + j * 6 + i * 1.3, oy + 40 + j * 10 - full[i] * .16) for i in range(128)], fill=(90 + 18 * j, 150 + 11 * j, 255))
        im.save(sys.argv[1])
    print(len(data), "tables", off * 64, "bytes")
