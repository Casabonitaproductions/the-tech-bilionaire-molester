#!/usr/bin/env python3
"""Convertit un sample (flac/wav) en tableau C 16 bits mono 22.05 kHz pour le firmware."""
import subprocess, sys, numpy as np, os

SRC = sys.argv[1]
OUT = sys.argv[2]
ROOT = int(sys.argv[3]) if len(sys.argv) > 3 else 55      # note MIDI du sample
SECS = float(sys.argv[4]) if len(sys.argv) > 4 else 2.0
NAME = os.path.splitext(os.path.basename(OUT))[0].replace("-", "_")

raw = subprocess.run(["ffmpeg", "-v", "error", "-i", SRC, "-f", "s16le", "-ac", "1",
                      "-ar", "22050", "-"], capture_output=True).stdout
a = np.frombuffer(raw, dtype=np.int16).astype(np.float64)
n = min(len(a), int(SECS * 22050))
a = a[:n].copy()

# fondu d'entrée/sortie court pour éviter les clics
fi, fo = int(0.004 * 22050), int(0.05 * 22050)
a[:fi] *= np.linspace(0, 1, fi)
a[-fo:] *= np.linspace(1, 0, fo)

peak = np.abs(a).max()
if peak > 0:
    a *= 32000.0 / peak

x = np.round(a).astype(np.int16)

with open(OUT, "w") as f:
    f.write("/* genere par tools/mksample.py — ne pas editer */\n")
    f.write(f"#define SMP_{NAME.upper()}_LEN {len(x)}\n")
    f.write(f"#define SMP_{NAME.upper()}_ROOT {ROOT}\n")
    f.write(f"static const signed short smp_{NAME}[SMP_{NAME.upper()}_LEN] = {{\n")
    for i in range(0, len(x), 16):
        f.write(",".join(str(int(v)) for v in x[i:i + 16]) + ",\n")
    f.write("};\n")
print(f"{OUT}: {len(x)} échantillons = {len(x)*2} octets, root MIDI {ROOT}")
