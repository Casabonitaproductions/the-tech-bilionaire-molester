#!/usr/bin/env python3
"""Genere firmware/gen/bank.h depuis tools/bank_selection.json.

22,05 kHz mono 16 bits, normalise a 32000, fade-in de 16 samples.

Boucle de sustain *cuite dans le sample* : la fin du sample est fondue
(46 ms) sur le segment qui precede le point de boucle, et la region de
boucle recoit une compensation de niveau (pente RMS mesuree) pour que le
volume ne pompe pas a chaque passage. L'ISR n'a donc qu'un test de
depassement et une soustraction, pas de fondu a calculer.

Les percussions, les hits courts et les queues mortes restent one-shot
(loop = 0) avec un fade-out court.

    python3 tools/mkbank16.py            # ecrit firmware/gen/bank.h
    python3 tools/mkbank16.py --stats    # mesures seules
"""
import json
import os
import re
import subprocess
import sys

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SEL = os.environ.get("BANK_SEL", os.path.join(ROOT, "tools/bank_selection.json"))
BANKS = os.environ.get("BANK_SRC", os.path.join(ROOT, "tools/bank_src"))
GEN = os.path.join(ROOT, "firmware/gen/bank.h")

SR = 22050
DUR = {"metal": 0.70, "voice": 0.75, "perc": 0.28}   # secondes gardees
ONE_SHOT = {"perc"}
XF = 1024          # fondue de boucle, 46 ms
WIN = 1024         # fenetre de comparaison, 46 ms
MIN_LOOP = 2000    # 91 ms
MAX_LOOP = 6000    # 272 ms
MIN_DUR = 0.45     # en dessous : one-shot


def rd(path):
    r = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-f", "s16le", "-ac", "1",
                        "-ar", str(SR), "-"], capture_output=True)
    return np.frombuffer(r.stdout, dtype=np.int16).astype(np.float64)


def rms(x):
    return float(np.sqrt((x * x).mean() + 1e-12))


def f0(a):
    """autocorrelation : f0 + confiance, ou (0, 0)."""
    st = int(len(a) * 0.12)
    seg = a[st:st + 4096]
    if len(seg) < 1024:
        seg = a[:min(len(a), 2048)]
    seg = seg - seg.mean()
    if len(seg) < 400:
        return 0.0, 0.0
    r = np.correlate(seg, seg, "full")[len(seg) - 1:]
    if not r[0]:
        return 0.0, 0.0
    r = r / r[0]
    lo, hi = 28, 900
    r[:lo] = 0
    pk = int(np.argmax(r[lo:hi])) + lo
    for k in (2, 3):
        q = pk // k
        if q >= lo and r[q] > 0.9 * r[pk]:
            pk = q
    return SR / pk, float(r[pk])


def decay_db(a, s, e):
    """pente RMS en dB/s sur [s, e)."""
    blk = 256
    n = max((e - s) // blk, 1)
    ed = np.array([20 * np.log10(max(rms(a[s + i * blk:s + (i + 1) * blk]), 1e-6))
                   for i in range(n)])
    t = np.arange(n) * blk / SR
    A = np.vstack([t, np.ones_like(t)]).T
    return float(np.linalg.lstsq(A, ed, rcond=None)[0][0])


def make_loop(a):
    """boucle (debut, periode) cuite dans a, ou None."""
    e = len(a)
    hi = min(MAX_LOOP, e - WIN - 1)
    if hi <= MIN_LOOP:
        return None
    tail = a[e - WIN:e]
    tn = tail - tail.mean()
    te = float((tn * tn).sum())
    if te <= 1.0:
        return None
    best = (-9.0, 0, 0.0)
    for p in range(MIN_LOOP, hi + 1):
        d = a[e - WIN - p:e - p]
        dn = d - d.mean()
        de = float((dn * dn).sum())
        if de <= 1.0:
            continue
        c = float((tn * dn).sum() / np.sqrt(te * de))
        slope = decay_db(a, e - p, e)
        sc = c + 0.00003 * p - 0.03 * abs(slope * p / SR)
        if sc > best[0]:
            best = (sc, p, c)
    _, p, c = best
    if p == 0:
        return None
    s = e - p
    slope = decay_db(a, s, e)
    gain_end = float(np.clip(10 ** (-slope * p / SR / 20), 0.35, 2.8))
    room = 32000.0 / max(float(np.abs(a[s:e]).max()), 1.0)   # la compensation ne doit pas ecrêter
    gain_end = max(min(gain_end, room), 0.35)
    a[s:e] *= np.linspace(1.0, gain_end, p)
    xf = min(XF, s, p // 2)
    for i in range(xf):
        t = (i + 1.0) / xf
        a[e - xf + i] = a[e - xf + i] * (1.0 - t) + a[s - xf + i] * t
    return s, p, c, gain_end, slope


def make_perc_loop(a):
    """Pour un one-shot (percussion, hit court) : une boucle courte prise sur la
    partie la plus dense, apres le transitoire. Le coup reste joue une fois,
    puis la boucle tient la note : le sample devient une waveform jouable."""
    n = len(a)
    L = 1024                      # 46 ms
    st = int(n * 0.10)
    en = int(n * 0.80)
    if en - st < L + 512:
        return None
    best = (-1.0, st)
    for s0 in range(st, en - L, 64):
        w = a[s0:s0 + L]
        e = float((w * w).sum())
        if e > best[0]:
            best = (e, s0)
    e0, ls = best
    if e0 <= 1.0:
        return None
    le = ls + L
    xf = 256
    if ls < xf:
        return None
    for i in range(xf):           # raccord : la fin reprend la forme d'avant la boucle
        t = (i + 1.0) / xf
        a[le - xf + i] = a[le - xf + i] * (1.0 - t) + a[ls - xf + i] * t
    return ls, le


def load(sample):
    key = sample["key"]
    path = None
    for f in sorted(os.listdir(BANKS)):
        stem = f.rsplit(".", 1)[0]
        if stem == key or key in stem:
            path = os.path.join(BANKS, f)
            break
    if not path:
        raise SystemExit("introuvable: " + key)
    a = rd(path)
    thr = np.abs(a).max() * 0.02
    st = 0
    while st < len(a) - 1 and abs(a[st]) < thr:
        st += 1
    a = a[st:]
    cat = sample["cat"]
    a = a[:int(DUR[cat] * SR)]
    peak = float(np.abs(a).max())
    if peak > 0:
        a = a * (32000.0 / peak)
    a[:16] *= np.linspace(0, 1, 16)
    loop = 0
    info = None
    tail_db = 20 * np.log10(max(rms(a[-512:]), 1e-9) / 32768.0)
    if cat not in ONE_SHOT and len(a) >= int(MIN_DUR * SR) and tail_db > -45.0:
        info = make_loop(a)
        if info:
            loop = info[0]
    if not loop:                      # one-shot : il doit tenir la note quand meme
        pl = make_perc_loop(a)
        if pl:
            ls, le = pl
            a = a[:le].copy()
            loop = ls
            info = (ls, le - ls, 0.0, 1.0, 0.0)
    if not loop:                      # pas de boucle possible : evite le clic de fin
        a[-96:] *= np.linspace(1, 0, 96)
    x = np.clip(np.round(a), -32000, 32000).astype(np.int16)
    return x, loop, info


def main():
    sel = json.load(open(SEL))["samples"]
    out = []
    for s in sel:
        x, loop, info = load(s)
        fr, conf = f0(x.astype(np.float64))
        midi = round(69 + 12 * np.log2(fr / 440)) if fr and conf > 0.6 else 0
        # racine : la note ecrite dans le nom du fichier fait foi (C5, G2, F2...),
        # sinon la hauteur mesuree, sinon G3 (55) pour les percussions.
        root = 0
        for k in (s.get("file", ""), s.get("label", ""), s.get("path", "")):
            m = re.search(r"([A-G])(#|b)?([0-9]).*?(?:_|$)", os.path.basename(str(k))) or \
                re.search(r"([A-G])(#|b)?([0-9])", os.path.basename(str(k)))
            if m:
                root = 12 * (int(m.group(3)) + 1) + "C D EF G A B".index(m.group(1))
                if m.group(2) == "#": root += 1
                if m.group(2) == "b": root -= 1
                break
        if not root:
            root = midi if midi else 55
        out.append(dict(label=s["label"], cat=s["cat"], x=x, loop=loop, info=info,
                        f0=fr, conf=conf, midi=midi, root=root))
        d = f'BOUCLE {loop/SR*1000:5.0f}ms gain {info[3]:4.2f}' if info else "one-shot"
        print(f'{s["label"]:15s} {len(x)/SR:5.2f}s {d:28s} f0={fr:6.1f} r={conf:4.2f}')
    tot = sum(len(o["x"]) for o in out)
    print(f'total {tot} echantillons = {tot*2/1024:.0f} Ko')
    if "--stats" in sys.argv:
        return
    with open(GEN, "w") as f:
        f.write("/* sample bank — 15 entries, sustain loop baked in (see docs/SOUNDS.md) */\n")
        for i, o in enumerate(out):
            f.write(f"static const signed short s{i}[{len(o['x'])}] = {{\n")
            for j in range(0, len(o["x"]), 16):
                f.write(",".join(str(int(v)) for v in o["x"][j:j + 16]) + ",\n")
            f.write("};\n")
        f.write("\n#define NBANK %du\n" % len(out))
        f.write("typedef struct { const signed short *d; unsigned len; unsigned loop;"
                " unsigned char root; const char *name; } bank_t;\n")
        f.write("static const bank_t BANK[NBANK] = {\n")
        for i, o in enumerate(out):
            f.write(f'    {{s{i}, {len(o["x"])}u, {o["loop"]}u, {o["root"]}u, "{o["label"]}"}},\n')
        f.write("};\n")
    print("bank.h ecrit:", GEN)


if __name__ == "__main__":
    main()
