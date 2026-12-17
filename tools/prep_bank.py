#!/usr/bin/env python3
"""Prepare THE TECH BILIONAIRE MOLESTER sample bank from CC0 source material.

Each source recording gets a small tone shape (gentle bass lift, soft treble
cut, 30 Hz high-pass) and a very light early-reflection reverb, then is
re-encoded as 24-bit / 48 kHz mono FLAC under its own name.

    python3 tools/prep_bank.py OUT_DIR [SRC_DIR]

SRC_DIR defaults to ./bank_src (layout: see SOURCES.md).
"""
import json
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent

# name, category, source file (relative to SRC_DIR), start s, length s
PLAN = [
    ("TITAN",   "metal", "bsb_1485.mp3",                  0.0,  3.0),
    ("ANVIL",   "metal", "bsb_3589.mp3",                  0.0,  2.0),
    ("BELL",    "metal", "bsb_0135.mp3",                  0.0,  3.0),
    ("IRON",    "metal", "metal-impact/bing1.wav",        0.0,  0.72),
    ("SHEET",   "metal", "metal-wood/metal_sheet_03.ogg", 0.0,  1.5),
    ("SLAM",    "perc",  "metal-wood/metal_slam_01.ogg",  0.0,  0.57),
    ("CLAP",    "perc",  "phaseforge/Clap_01_Crisp.wav",  0.0,  0.60),
    ("CHOIR",   "voice", "zodik_-_deep_choir.mp3",        7.0,  3.0),
    ("MONSTER", "voice", "creatures/monster_04.ogg",      0.0,  1.28),
    ("SCREAM",  "voice", "screams/female_scream_1.ogg",   0.0,  1.82),
    ("HOWL",    "voice", "screams/female_hurt_grunts_groans_1.ogg", 0.0, 2.0),
    ("YELL",    "voice", "voices/3yell13.wav",            0.0,  3.0),
    ("RADIO",   "voice", "radio/TargetAcquired.wav",      0.0,  1.08),
    ("WEIRD",   "voice", "creatures/alien_03.ogg",        0.0,  0.83),
    ("GROAN",   "voice", "zombies/zombieYell3.wav",       0.0,  0.51),
]

# tone shape + very light reverb, in ffmpeg filter syntax
CHAIN = (
    "highpass=f=30,"
    "bass=g=1.5:f=110:t=q:w=0.9,"
    "treble=g=-1.5:f=5500:t=q:w=0.8,"
    "aecho=0.85:0.9:31|53|79|113:0.09|0.07|0.05|0.035"
)


def main():
    out = Path(sys.argv[1]).resolve()
    src = Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else (HERE.parent / "bank_src").resolve()
    out.mkdir(parents=True, exist_ok=True)
    sel = {"title": "THE TECH BILIONAIRE MOLESTER", "samples": []}
    for i, (name, cat, rel, start, length) in enumerate(PLAN, 1):
        s = src / rel
        if not s.exists():
            raise SystemExit(f"missing source: {s}")
        dst = out / f"{i:02d}_{name}.flac"
        cmd = ["ffmpeg", "-v", "error", "-y", "-ss", f"{start}", "-t", f"{length}", "-i", str(s),
               "-af", CHAIN, "-ar", "48000", "-ac", "1", "-c:a", "flac", "-compression_level", "8", str(dst)]
        subprocess.run(cmd, check=True)
        sel["samples"].append({"key": dst.name, "label": name, "cat": cat, "name": name})
        print(f"{dst.name:22s} {cat:5s} <- {rel}")
    (out / "selection.json").write_text(json.dumps(sel, indent=1) + "\n")
    print("written", out / "selection.json")


if __name__ == "__main__":
    main()
