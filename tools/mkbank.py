#!/usr/bin/env python3
"""Telecharge les 20 samples de la banque de test, les analyse et ecrit le header C."""
import json, os, subprocess, urllib.parse
import numpy as np

TREE = json.load(open(os.path.expanduser("~/fm1/emu_tree.json")))
PATHS = [x["path"] for x in TREE["tree"] if x["type"] == "blob" and x["path"].endswith(".flac")]

BANK = [
    ("SP-1200 - SP_Clanker_F4_", "SP_Clanker_F4", "CLANKER"),
    ("SP-1200 - SP_ClangPad_C4_", "SP_ClangPad_C4", "CLANGPAD"),
    ("Emulator Standards - SteelDrum_U_O_C4", "SteelDrum_U_O_C4", "STEELDRUM"),
    ("SP-1200 - SP_DirtyBell_C5_", "SP_DirtyBell_C5", "DIRTYBELL"),
    ("Emulator Standards - Zarathustra_C2", "Zarathustra_C2", "ZARATHUSTRA"),
    ("SP-1200 - SP_GloomHit_C4_", "SP_GloomHit_C4", "GLOOMHIT"),
    ("SP-1200 - SP_Chunky_B4_", "SP_Chunky_B4", "CHUNKY"),
    ("SP-1200 - SP_Dirt_Strike_", "SP_Dirt_Strike_", "DIRTSTRIKE"),
    ("SP-1200 - SP_Destruck_Hitz", "SP_Destruck_Hitz", "DESTRUCK"),
    ("SP-1200 - SP_Dark_Classic_", "SP_Dark_Classic_", "DARKCLASSIC"),
    ("SP-1200 - SP_Boomer_C4_", "SP_Boomer_C4", "BOOMER"),
    ("SP-1200 - SP_BrokenHat_C4_", "SP_BrokenHat_C4", "BROKENHAT"),
    ("SP-1200 - SP_Airy_Clap_", "SP_Airy_Clap_", "AIRYCLAP"),
    ("PROcussion - Clank", "Clank", "CLANK"),
    ("PROcussion - Ambient_Hammer_1", "Ambient_Hammer_1", "HAMMER"),
    ("Emulator Standards - Female_Voice_G2", "Female_Voice_G2", "FEMVOICE"),
    ("Emulator Standards - Orchevox_G", "Orchevox_G", "ORCHEVOX"),
    ("SP-1200 - Male_Yell_F4_", "Male_Yell_F4_", "MALEYELL"),
    ("SP-1200 - SP_DelayVox_C5_", "SP_DelayVox_C5_", "DELAYVOX"),
    ("Dance Vox      X - CMI_Oi_Voice_E3", "CMI_Oi_Voice_E3", "CMI_OI"),
]

NOTE = {  # MIDI des notes de la gamme chromatique
    0: "C", 1: "C#", 2: "D", 3: "D#", 4: "E", 5: "F", 6: "F#",
    7: "G", 8: "G#", 9: "A", 10: "A#", 11: "B"}


def find(key):
    for p in PATHS:
        if key in p:
            return p
    raise SystemExit("introuvable: " + key)


def rd(path):
    r = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-f", "s16le", "-ac", "1",
                        "-ar", "22050", "-"], capture_output=True)
    return np.frombuffer(r.stdout, dtype=np.int16).astype(np.float64)


def f0(a):
    n = 4096 if len(a) >= 6144 else 2048
    if len(a) < n + 512:
        return 0.0
    seg = a[512:512 + n]
    S = np.abs(np.fft.rfft(seg * np.hanning(n)))
    h = S.copy()
    for k in (2, 3, 4):
        d = S[::k]
        h[:len(d)] *= d
    fr = np.fft.rfftfreq(n, 1 / 22050)
    lo, hi = int(60 / (22050 / n)), int(1200 / (22050 / n))
    f = float(fr[lo + np.argmax(h[lo:hi])])
    return f if 55 < f < 1100 else 0.0


out = []
for key, name, label in BANK:
    p = find(key)
    dst = os.path.join(os.path.expanduser("~/fm1/banks"), name + ".flac")
    if not os.path.exists(dst):
        url = "https://raw.githubusercontent.com/mattetti/e-mu-soundbanks/main/" + urllib.parse.quote(p)
        subprocess.run(["curl", "-sfL", "-o", dst, url], check=False)
    a = rd(dst)
    # coupe le silence du debut
    thr = np.abs(a).max() * 0.02
    st = 0
    while st < len(a) - 1 and abs(a[st]) < thr:
        st += 1
    a = a[st:]
    n = min(len(a), int(0.5 * 22050))
    a = a[:n]
    peak = float(np.abs(a).max())
    if peak > 0:
        a = a * (32000.0 / peak)
    fi = 16
    a[:fi] *= np.linspace(0, 1, fi)
    x = np.round(a).astype(np.int16)
    if len(x) < 2000:
        print("!! court:", name, len(x))
    out.append({"name": name, "label": label, "x": x, "f0": f0(x.astype(np.float64)),
                "dur": len(x) / 22050, "src": p})

for o in out:
    fr = o["f0"]
    midi = round(69 + 12 * np.log2(fr / 440)) if fr else 0
    o["midi"] = midi
    print(f'{o["label"]:12s} {o["dur"]:.2f}s f0={fr:7.1f} -> MIDI {midi:3d} {NOTE[midi%12]}{midi//12-1 if midi else ""}')

json.dump([{k: v for k, v in o.items() if k != "x"} for o in out], open("/tmp/bank.json", "w"), indent=1)

with open(os.path.expanduser("~/fm1/src/im/firmware/gen/bank.h"), "w") as f:
    f.write("/* 20 samples de test — genere par tools/mkbank.py */\n")
    for i, o in enumerate(out):
        f.write(f"static const signed short s{i}[{len(o['x'])}] = {{\n")
        for j in range(0, len(o["x"]), 16):
            f.write(",".join(str(int(v)) for v in o["x"][j:j + 16]) + ",\n")
        f.write("};\n")
    f.write("\n#define NBANK 20u\n")
    f.write("typedef struct { const signed short *d; unsigned len; unsigned char root; const char *name; } bank_t;\n")
    f.write("static const bank_t BANK[NBANK] = {\n")
    for i, o in enumerate(out):
        f.write(f'    {{s{i}, {len(o["x"])}u, {o["midi"]}u, "{o["label"]}"}},\n')
    f.write("};\n")
print("bank.h ecrit")
