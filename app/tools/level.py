#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Sets every factory program's ENV2 LOUDN so that they are equally loud (tests/levels.c measures them); run from anywhere"""
import re, subprocess, sys
from pathlib import Path
R = Path(__file__).resolve().parents[1]; T = R / "tools"; F = T / "levels.txt"
TARGET, PEAK = -17.0, -2.0
def make(): subprocess.run([sys.executable, str(T / "make_programs.py")], check=True, cwd=T, stdout=subprocess.DEVNULL)
def measure():
    subprocess.run(["gcc", "-O2", "-DPLAT_HOST", f"-I{R.parent}/base/include", f"-I{R}", f"-I{R}/dsp", str(R.parent / "tests/levels.c"), str(R / "dsp/engine.c"), "-lm", "-o", "/tmp/w8lev"], check=True)
    return [(m[1].strip(), int(m[2]), float(m[3]), float(m[4])) for m in re.finditer(r"^ ?\d+ (.{16}).*?lev +(\d+) +LUFSm +(\S+) +peak +(\S+)", subprocess.run(["/tmp/w8lev"], capture_output=True, text=True, check=True).stdout, re.M)]
F.write_text(""); make()
for _ in range(3):
    F.write_text("".join("%s\t%d\n" % (n, max(30, min(63, round(l + 63 / 60 * min(TARGET - u, PEAK - p))))) for n, l, u, p in measure())); make()
for n, l, u, p in measure(): print("%-16s level %3d  %6.1f LUFS  peak %5.1f dB" % (n, l, u, p))
