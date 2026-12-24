#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""SCAN-8's factory programs -> programs.h (only what differs from params.h's defaults is written here)
F01..F20: settings searched for by machine until SCAN-8 measured like a recording of a real PPG Wave (docs/ACCURACY.md); the
settings and names are SCAN-8's own. F21..F52 use nothing the Wave 2.2 did not have but UW 2; F53..F62 add the effects."""
import re
from pathlib import Path
import make_tables
ROOT = Path(__file__).resolve().parents[1]
DEF = [(m[1], int(m[2]), int(m[3]), int(m[4]), int(m[5])) for m in re.finditer(r'X\((\w+),\s*"[^"]*",\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(\d+),', (ROOT / "dsp/params.h").read_text())]
T = {n: i for i, (n, _, _) in enumerate(make_tables.TABLES)}
env1 = lambda a, d, s, r: dict(A1=a, D1=d, S1=s, R1=r)
env2 = lambda a, d, s, r: dict(A2=a, D2=d, S2=s, R2=r)
env3 = lambda a, d, amt, osc=1, sub=1: dict(A3=a, D3=d, E3AMT=amt, E3OSC=osc, E3SUB=sub)
semi = lambda *v: {f"SEMI{i + 1}": v[i % len(v)] for i in range(8)}
vib = lambda n, delay=36, rate=48: dict(MOD=n, LDELAY=delay, LRATE=rate)
lfo = lambda n, rate, to, shape=0, delay=0: dict(MOD=n, LRATE=rate, LSHAPE=shape, LDELAY=delay, MODOSC=0, MODSUB=0, **{f"MOD{x}": 1 for x in to.split()})
arp = lambda mode, div, octaves, gate: dict(ARPMODE=mode, ARPDIV=div, ARPOCT=octaves, ARPGATE=gate)
def P(name, table, **k): return name, {"TABLE": T[table], "UPPER": 2, **k}   # UW 2: the sweep stays in its table
PROGS = [
 # after recordings of a real PPG Wave
 P("SHORT CIRCUIT", "MELLOW SAW", D1=30, S1=8, R1=30, CUT=47, RES=4, WAVE=4, E1CUT=18, E1WAVE=62, D2=50, S2=28, R2=30, SUBMODE=3, KEYCUT=0),
 P("RING TRAVELLER", "MELLOW SAW", UPPER=0, A1=44, D1=36, S1=62, R1=62, CUT=58, WAVE=6, SUBWAVE=36, E1CUT=0, E1WAVE=50, A2=4, D2=58, S2=46, R2=40, KEYCUT=3, DETU=3),
 P("VOWEL PAD", "SYNC", A1=0, D1=18, S1=22, R1=22, CUT=50, RES=4, WAVE=57, SUBWAVE=37, E1CUT=0, E1WAVE=0, A2=12, D2=52, S2=63, R2=40, SUBMODE=1, KEYCUT=3, DETU=3),
 P("SOFT HORNS", "TRANSIENT", A1=48, D1=46, S1=44, R1=40, CUT=49, RES=8, WAVE=39, SUBWAVE=63, E1CUT=14, E1WAVE=26, A2=20, D2=14, S2=63, R2=40, E3AMT=28, SUBMODE=1, KEYWAVE=1, KEYCUT=3, E3OSC=1, E3SUB=1, DETU=5),
 P("OPEN REEDS", "ORGAN", A1=16, D1=38, S1=22, R1=44, CUT=41, RES=4, WAVE=28, SUBWAVE=63, D2=62, S2=56, R2=36, SUBMODE=1, KEYCUT=3, DETU=3),
 P("NIGHT ORGAN", "MELLOW SAW", A1=8, D1=62, S1=56, R1=22, CUT=54, WAVE=1, SUBWAVE=21, E1CUT=28, E1WAVE=24, A2=4, D2=60, S2=31, R2=28, SUBMODE=1, KEYCUT=3, DETU=6),
 P("GLASS REED", "SAW SWEEP", A1=12, D1=58, S1=12, R1=44, CUT=46, RES=8, WAVE=60, SUBWAVE=15, E1CUT=42, E1WAVE=54, D2=52, S2=58, R2=34, KEYCUT=3, DETU=3),
 P("WIDE BAND", "HIGHPASS", A1=32, D1=24, S1=10, R1=58, CUT=63, RES=52, WAVE=26, E1CUT=24, E1WAVE=16, A2=4, D2=62, S2=59, R2=36, SUBMODE=1, KEYWAVE=1, KEYCUT=1, KEYLOUD=4, DETU=2),
 P("STEEL GROWL", "PULSE WIDTH", D1=46, S1=40, R1=62, CUT=21, WAVE=49, SUBWAVE=55, E1CUT=42, E1WAVE=8, D2=30, S2=63, R2=32, SUBMODE=2, KEYCUT=3, DETU=0, **semi(-12)),
 P("HEAVY DUTY", "TRANSIENT", A1=24, D1=52, S1=40, CUT=58, WAVE=54, SUBWAVE=63, E1CUT=2, E1WAVE=58, A2=8, D2=62, S2=22, R2=32, SUBMODE=1, KEYWAVE=1, KEYLOUD=5, DETU=3, R1=50, **semi(-12)),
 P("METAL CHOIR", "STRINGS", D1=40, S1=0, R1=32, CUT=56, WAVE=58, SUBWAVE=63, E1CUT=36, E1WAVE=48, A2=16, D2=50, S2=60, R2=38, A3=9, D3=32, E3AMT=47, SUBMODE=1, KEYCUT=3, E3SUB=1, DETU=1, **semi(-12)),
 P("BRASS ENGINE", "DUST", A1=8, D1=40, S1=34, R1=46, CUT=48, WAVE=51, SUBWAVE=51, E1CUT=46, E1WAVE=10, A2=20, D2=54, S2=61, R2=26, SUBMODE=1, KEYCUT=7, KEYLOUD=5, DETU=4, **semi(-12)),
 P("IRON HARP", "TWO ECHOES", D1=32, S1=0, R1=40, CUT=34, WAVE=63, SUBWAVE=20, E1CUT=16, E1WAVE=32, A2=24, D2=48, S2=24, R2=36, SUBMODE=1, KEYWAVE=5, KEYCUT=0, KEYLOUD=5, DETU=7),
 P("PLUCKED STEEL", "STRINGS", A1=44, D1=2, R1=36, CUT=46, RES=20, WAVE=27, SUBWAVE=62, E1CUT=0, E1WAVE=2, A2=24, D2=46, S2=25, R2=32, SUBMODE=1, KEYWAVE=5, KEYLOUD=5, DETU=3),
 P("HOLLOW PLUCK", "VOCAL", A1=0, D1=2, S1=14, R1=12, CUT=35, RES=44, WAVE=34, SUBWAVE=33, E1CUT=4, E1WAVE=0, D2=40, S2=59, R2=18, KEYCUT=3, DETU=7),
 P("MUTED REED", "SQUARE TO SAW", A1=24, D1=42, S1=60, R1=0, CUT=26, WAVE=15, E1CUT=18, E1WAVE=54, D2=52, S2=63, R2=32, SUBMODE=3, KEYCUT=0, **semi(-12)),
 P("ROUND STEPS", "MELLOW SAW", A1=16, D1=52, S1=0, R1=40, CUT=48, RES=20, WAVE=22, E1CUT=22, A2=4, D2=58, S2=63, R2=28, SUBMODE=3, KEYCUT=3, **semi(-12)),
 P("WOOD AND WIRE", "TWO ECHOES", D1=28, S1=2, R1=20, CUT=28, RES=4, WAVE=20, SUBWAVE=5, E1CUT=22, A2=4, D2=48, S2=19, R2=34, SUBMODE=2, KEYWAVE=3, KEYLOUD=2, DETU=7),
 P("TWO STAGE BELL", "MELLOW SAW", A1=12, D1=24, S1=0, R1=26, CUT=34, WAVE=0, SUBWAVE=8, E1CUT=14, E1WAVE=58, A2=0, D2=50, S2=52, R2=40, KEYCUT=3, DETU=7),
 P("KNOCK AND TONE", "STRONG HIGHS", A1=24, D1=32, S1=2, R1=40, CUT=29, RES=40, WAVE=0, SUBWAVE=35, E1CUT=12, E1WAVE=60, D2=14, S2=63, R2=38, SUBMODE=1, KEYCUT=3, DETU=7),
 # pads
 P("BLUE HORIZON", "TWIN PEAK", WAVE=5, E1WAVE=30, CUT=35, RES=16, E1CUT=10, **env1(44, 52, 24, 44), **env2(36, 46, 60, 42), SUBWAVE=4, DETU=3),
 P("NIGHT TRAIN", "VOCAL", WAVE=6, E1WAVE=22, CUT=33, RES=12, E1CUT=10, **env1(44, 54, 20, 44), **env2(36, 46, 60, 42), SUBWAVE=9, DETU=3, **semi(0, 0)),
 P("GLASS CITY", "BELL", WAVE=2, E1WAVE=34, CUT=49, E1CUT=0, **env1(0, 50, 8, 40), **env2(16, 54, 40, 44), SUBMODE=1, SUBWAVE=0, DETU=6),
 P("ZERO KELVIN", "STRONG HIGHS", WAVE=0, E1WAVE=44, CUT=41, RES=20, E1CUT=4, **env1(48, 56, 12, 48), **env2(40, 48, 60, 46), SUBWAVE=6, DETU=4),
 P("DARK MATTER", "RESONANCE", WAVE=3, E1WAVE=20, CUT=23, RES=32, E1CUT=12, **env1(48, 56, 16, 46), **env2(40, 48, 61, 44), SUBWAVE=3, DETU=4, **semi(-12)),
 P("FROZEN CHOIR", "VOCAL", WAVE=26, E1WAVE=10, CUT=41, RES=4, E1CUT=4, **env1(44, 54, 20, 42), **env2(36, 46, 60, 40), SUBWAVE=2, DETU=3, **vib(9)),
 P("SLOW SCAN", "SAW SWEEP", WAVE=26, CUT=43, E1CUT=0, **env2(36, 46, 61, 44), SUBWAVE=5, DETU=3, **lfo(42, 10, "WAVE")),
 P("STRING ROOM", "MELLOW SAW", WAVE=63, CUT=40, E1CUT=6, **env1(36, 46, 36, 36), **env2(32, 44, 61, 38), SUBMODE=1, SUBWAVE=50, DETU=4, **vib(6)),
 P("AURORA", "HARMONICS", WAVE=2, E1WAVE=46, CUT=43, RES=8, E1CUT=0, **env1(52, 58, 0, 48), **env2(40, 48, 60, 46), SUBWAVE=0, DETU=3),
 # keys and bells
 P("DIGI BELL", "BELL", WAVE=4, E1WAVE=52, CUT=53, E1CUT=0, **env1(0, 42, 0, 42), **env2(0, 52, 0, 46), SUBMODE=1, SUBWAVE=0, DETU=0),
 P("COLD KEYS", "E PIANO", WAVE=8, E1WAVE=46, CUT=35, E1CUT=16, **env1(0, 42, 0, 32), **env2(0, 50, 0, 32), SUBWAVE=0, DETU=2, VELCUT=1),
 P("HOUSE ORGAN", "ORGAN", WAVE=29, E1WAVE=14, CUT=47, E1CUT=0, **env1(0, 20, 0, 20), **env2(0, 30, 59, 16), SUBWAVE=0, DETU=1, VELAMP=0),
 P("WAREHOUSE STAB", "SAW SWEEP", WAVE=54, E1WAVE=0, CUT=27, RES=28, E1CUT=24, **env1(0, 32, 0, 28), **env2(0, 42, 0, 34), KEYB=2, SUBWAVE=0, DETU=2, **semi(0, 3, 7, 10)),
 P("MARBLE", "MALLET", WAVE=2, E1WAVE=40, CUT=51, E1CUT=0, **env1(0, 30, 0, 28), **env2(0, 44, 0, 40), SUBMODE=1, SUBWAVE=0, DETU=0),
 P("TIN PIANO", "PULSE SWEEP", WAVE=10, E1WAVE=30, CUT=43, E1CUT=8, **env1(0, 42, 0, 32), **env2(0, 48, 0, 34), SUBWAVE=2, DETU=2, VELCUT=1),
 P("CRYSTAL PLUCK", "HIGH FORMANT", WAVE=4, E1WAVE=42, CUT=56, E1CUT=0, **env1(0, 34, 0, 30), **env2(0, 44, 0, 42), SUBMODE=1, SUBWAVE=1, DETU=6),
 # basses
 P("SUB EIGHT", "RESONANCE", WAVE=0, E1WAVE=6, CUT=41, E1CUT=0, **env1(0, 20, 0, 20), **env2(0, 48, 0, 30), SUBMODE=3, **env3(0, 22, 46), **semi(-12)),
 P("HAMBURG BASS", "SYNC", WAVE=3, E1WAVE=26, CUT=32, RES=24, E1CUT=20, **env1(0, 34, 6, 28), **env2(0, 42, 48, 24), SUBWAVE=0, DETU=2, KEYB=1, **semi(-12)),
 P("DUST BASS", "SQUARE TO SAW", WAVE=36, E1WAVE=0, CUT=32, RES=12, E1CUT=14, **env1(0, 32, 0, 26), **env2(0, 46, 46, 26), SUBMODE=1, SUBWAVE=60, DETU=0, **semi(-12)),
 P("RUBBER WAVE", "RESONANCE", WAVE=2, E1WAVE=42, CUT=47, E1CUT=0, **env1(0, 34, 0, 26), **env2(0, 46, 44, 24), SUBMODE=1, SUBWAVE=0, DETU=0, **semi(-12)),
 P("ACID TABLE", "TWIN PEAK", WAVE=63, E1WAVE=0, CUT=28, RES=48, E1CUT=28, **env1(0, 34, 6, 24), **env2(0, 44, 54, 18), SUBMODE=3, VELCUT=1, KEYB=1, **semi(-12)),
 P("COIL BASS", "MID FORMANT", WAVE=16, E1WAVE=28, CUT=42, RES=12, E1CUT=8, **env1(0, 40, 0, 28), **env2(0, 44, 56, 26), SUBMODE=1, SUBWAVE=60, DETU=0, **semi(-12), **lfo(30, 46, "WAVE", delay=24)),
 P("GARAGE WOOD", "SQUARE SWEEP", WAVE=2, E1WAVE=34, CUT=43, E1CUT=0, **env1(0, 22, 0, 20), **env2(0, 34, 30, 20), SUBMODE=1, SUBWAVE=0, DETU=0, **semi(-12)),
 # leads
 P("NEON LEAD", "SYNC", WAVE=8, E1WAVE=36, CUT=43, RES=8, E1CUT=6, **env1(0, 46, 18, 34), **env2(4, 44, 60, 30), SUBWAVE=0, DETU=3, KEYB=2, **vib(11)),
 P("ICE NEEDLE", "HIGH RESO", WAVE=8, E1WAVE=26, CUT=49, E1CUT=0, **env1(8, 46, 14, 34), **env2(4, 44, 60, 30), SUBWAVE=12, DETU=2, KEYB=1, **vib(10)),
 P("REED MACHINE", "WIND", WAVE=22, E1WAVE=12, CUT=41, E1CUT=6, **env1(16, 36, 24, 28), **env2(12, 40, 61, 26), SUBWAVE=1, DETU=1, **vib(9)),
 P("SOLO SAW", "SAW SWEEP", WAVE=63, CUT=35, RES=16, E1CUT=16, **env1(0, 46, 20, 32), **env2(0, 44, 61, 30), SUBMODE=1, SUBWAVE=63, DETU=4, KEYB=3, **semi(0, 0, -12, 0, 0, 12, 0, 0), **vib(8)),
 # the arpeggiator
 P("BERLIN 82", "PULSE WIDTH", WAVE=8, E1WAVE=40, CUT=29, RES=28, E1CUT=20, **env1(0, 32, 0, 26), **env2(0, 40, 0, 28), SUBWAVE=0, DETU=2, **arp(1, 1, 2, 60)),
 P("CLOCKWORK", "ROBOT", WAVE=2, E1WAVE=30, CUT=43, RES=12, E1CUT=8, **env1(0, 30, 0, 24), **env2(0, 36, 0, 26), SUBWAVE=7, DETU=0, KEYWAVE=2, **arp(3, 1, 2, 44)),
 P("SATELLITE", "ROBOT", WAVE=29, CUT=45, RES=16, E1CUT=0, **env2(0, 48, 40, 40), SUBMODE=3, **lfo(56, 38, "WAVE", 2), **arp(1, 4, 2, 90)),
 P("PULSE GRID", "PULSE WIDTH", WAVE=20, E1WAVE=30, CUT=31, RES=36, E1CUT=18, **env1(0, 30, 0, 24), **env2(0, 38, 0, 26), SUBWAVE=0, DETU=5, **arp(1, 1, 1, 70)),
 P("ICE STEPS", "HARMONICS", WAVE=0, KEYWAVE=4, E1WAVE=10, CUT=47, RES=8, E1CUT=0, **env1(0, 34, 0, 30), **env2(0, 42, 0, 36), SUBMODE=1, SUBWAVE=0, DETU=0, **arp(3, 1, 2, 50)),
 # not 1982: the effects, SCAN-8's own tables
 P("COLD CATHEDRAL", "COLD", WAVE=4, E1WAVE=30, CUT=39, RES=12, E1CUT=8, **env1(44, 54, 24, 46), **env2(36, 46, 60, 44), SUBWAVE=6, DETU=3, CHORUS=28, DMIX=14, DTIME=5, RMIX=38, RSIZE=54),
 P("GLASS RAIN", "GLASS", WAVE=6, E1WAVE=34, CUT=47, E1CUT=0, **env1(0, 42, 0, 38), **env2(0, 48, 0, 44), SUBMODE=1, SUBWAVE=0, DETU=6, DMIX=28, DTIME=3, DFB=38, RMIX=32, RSIZE=50, RDARK=24),
 P("DEEP CHORD", "SAW SWEEP", WAVE=44, CUT=27, RES=20, E1CUT=18, **env1(0, 36, 0, 32), **env2(0, 44, 0, 38), KEYB=2, DETU=2, CHORUS=32, DMIX=30, DTIME=3, DFB=40, RMIX=26, RSIZE=46, **semi(0, 3, 7, 14)),
 P("LOFI FILM", "CHOIR", WAVE=22, E1WAVE=8, CUT=33, E1CUT=6, **env1(20, 46, 24, 38), **env2(20, 46, 58, 38), SUBWAVE=3, DETU=4, CHORUS=40, RMIX=24, RSIZE=36, RDARK=50, **vib(7, 0, 36)),
 P("ICEBREAKER", "ICE", WAVE=10, E1WAVE=44, CUT=17, RES=36, E1CUT=34, **env1(44, 58, 0, 50), **env2(20, 56, 50, 52), DETU=4, KEYB=2, **semi(-24, -12, -12, 0), **env3(0, 58, 24), RMIX=46, RSIZE=62, RDARK=44),
 P("MACHINE VOICE", "VOCAL", WAVE=18, CUT=43, RES=4, E1CUT=0, **env2(4, 44, 61, 28), SUBWAVE=0, DETU=1, KEYB=1, CHORUS=16, DMIX=18, DTIME=3, RMIX=18, **lfo(34, 40, "WAVE", 3), **semi(-12, 0)),
 P("FM TINES", "FM 2:7", WAVE=2, E1WAVE=28, CUT=49, E1CUT=0, **env1(0, 40, 0, 34), **env2(0, 48, 0, 36), SUBMODE=1, SUBWAVE=0, DETU=2, CHORUS=30, RMIX=18, RSIZE=34),
 P("FOLDED BASS", "FOLD", WAVE=2, E1WAVE=32, CUT=38, RES=12, E1CUT=12, **env1(0, 32, 0, 26), **env2(0, 44, 46, 24), SUBMODE=1, SUBWAVE=60, DETU=0, **semi(-12), RMIX=4),
 P("DUST ENGINE", "DUST", WAVE=10, E1WAVE=36, CUT=31, RES=32, E1CUT=16, **env1(24, 48, 10, 38), **env2(12, 46, 56, 40), SUBWAVE=8, DETU=3, DMIX=24, DTIME=5, DFB=44, RMIX=34, RDARK=54),
 P("DESCENT", "SYNC", WAVE=4, E1WAVE=50, CUT=41, RES=16, E1CUT=10, **env1(0, 58, 0, 48), **env2(4, 58, 40, 50), DETU=4, **env3(0, 56, 44), DMIX=26, DTIME=6, DFB=46, RMIX=40, RSIZE=58),
 # the plain ones, to start from
 P("INIT SAW", "RESONANCE", WAVE=63, CUT=63, E1CUT=0, SUBMODE=3, KEYCUT=0, **env2(0, 40, 63, 24)),
 P("INIT TABLE", "RESONANCE", WAVE=0, E1WAVE=60, CUT=63, E1CUT=0, SUBMODE=3, KEYCUT=0, **env1(0, 48, 0, 40), **env2(0, 40, 63, 24)),
]
# equally loud: ENV2 LOUDN from tests/levels.c's measurement (tools/level.py writes levels.txt)
LV = dict(l.rsplit("\t", 1) for l in (Path(__file__).parent / "levels.txt").read_text().splitlines() if l)
for name, k in PROGS: k["E2LOUD"] = int(LV.get(name, 58))
out = ["/* made by tools/make_programs.py: do not edit */", "#pragma once", "#include \"dsp/params.h\"", f"#define NFACTORY {len(PROGS)}u",
       "typedef struct { char name[16]; int8_t p[NPARAM]; } program_t;", "static const program_t FACTORY[NFACTORY] = {"]
for name, k in PROGS:
    assert len(name) <= 14, name
    bad = set(k) - {d[0] for d in DEF}; assert not bad, (name, bad)
    v = [k.get(i, d) for i, lo, hi, d, st in DEF]
    for x, (i, lo, hi, d, st) in zip(v, DEF): assert lo <= x <= hi and (st == 1 or lo or x % st == 0), (name, i, x)
    out.append('    {"%s", {%s}},' % (name, ",".join(map(str, v))))
(ROOT / "programs.h").write_text("\n".join(out + ["};"]) + "\n")
print(len(PROGS), "programs of", len(DEF), "parameters")
