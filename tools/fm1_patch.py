#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Archive the FM-1's patch bank over USB-MIDI, and turn it into the firmware's
factory values.

  python3 tools/fm1_patch.py dump      # lit le bank de l'appareil -> build/user_patch.json
  python3 tools/fm1_patch.py bake      # ecrit firmware/gen/user_patch.h depuis le JSON

Protocole (cote firmware, dinghy.c) : une note ON canal 16, note 120, velocite
= index de bloc de 16 octets ; chaque octet revient en deux CC (122 = quatre
bits hauts, 123 = quatre bits bas). Le blob commence par magic/ver/cnt puis
NBANK patchs de 36 int32.

Sans argument, fait les deux et affiche un resume.
"""
import json
import struct
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
JSON = ROOT / "build" / "user_patch.json"
HEADER = ROOT / "firmware" / "gen" / "user_patch.h"

FIELDS = ["smp_lvl", "syn_lvl", "noi_lvl", "cutoff", "reso", "ftype", "fenv", "alg",
          "a1", "d1", "s1", "r1", "a2", "d2", "s2", "r2", "ntype", "oct",
          "viol", "dis", "awar", "rev", "dtype", "mtype", "awtype", "rtype",
          "envsel", "intv",
          "l1w", "l1d", "l1r", "l1a", "l2w", "l2d", "l2r", "l2a"]
MAGIC = 0x494D5032


def ports():
    import mido
    ins = [n for n in mido.get_input_names() if "Felucca" in n or "FM-1" in n or "SMK" in n]
    outs = [n for n in mido.get_output_names() if "Felucca" in n or "FM-1" in n or "SMK" in n]
    if not ins or not outs:
        raise SystemExit("FM-1 introuvable sur l'USB-MIDI (cable data ?)")
    return ins[0], outs[0]


def dump(chunks=128, timeout=1.5):
    import mido
    iname, oname = ports()
    buf = bytearray()
    zeros = 0
    with mido.open_input(iname) as inp, mido.open_output(oname) as out:
        time.sleep(0.2)
        for k in range(chunks):
            while inp.poll() is not None:                # purge
                pass
            out.send(mido.Message("note_on", channel=15, note=120, velocity=k))
            seq = []
            deadline = time.time() + timeout
            while time.time() < deadline and len(seq) < 64:
                m = inp.poll()
                if m is None:
                    continue
                if m.type == "control_change" and m.channel == 15 and m.control in (124, 125):
                    seq.append((m.control, m.value))
            got = bytearray()
            i = 0
            while i + 1 < len(seq):
                if seq[i][0] == 124 and seq[i + 1][0] == 125:
                    got.append(((seq[i][1] & 0x0F) << 4) | (seq[i + 1][1] & 0x0F))
                    i += 2
                else:
                    i += 1
            if not any(got):
                zeros += 1
                if zeros >= 6:
                    break
            else:
                zeros = 0
            buf += got
            print(f"\r  bloc {k:3d}  {len(buf):5d} octets", end="", flush=True)
    print()
    return bytes(buf)


def parse(raw):
    if len(raw) < 12:
        raise SystemExit("dump trop court — rien reçu de l'appareil")
    magic, ver, cnt = struct.unpack_from("<III", raw, 0)
    if magic != MAGIC:
        raise SystemExit(f"magic inattendu 0x{magic:08X} (attendu 0x{MAGIC:08X})")
    need = 12 + cnt * 4 * len(FIELDS)
    if len(raw) < need:
        raise SystemExit(f"dump incomplet : {len(raw)} octets, il en faut {need}")
    patches = []
    for n in range(cnt):
        vals = struct.unpack_from("<%di" % len(FIELDS), raw, 12 + n * 4 * len(FIELDS))
        patches.append(dict(zip(FIELDS, vals)))
    return {"magic": magic, "cnt": cnt, "patches": patches}


def bake(data):
    rows = []
    for n, pt in enumerate(data["patches"]):
        body = ", ".join(str(int(pt[f])) for f in FIELDS)
        rows.append(f"    {{ {body} }},   /* {n:02d} */")
    text = ("/* SPDX-License-Identifier: GPL-3.0-only */\n"
            "/* Bank de l'utilisateur, ecrit par tools/fm1_patch.py (dump MIDI du FM-1).\n"
            " * C'est la valeur d'origine du firmware : un flash ne peut plus perdre\n"
            " * les reglages, et le factory reset les restaure. */\n"
            "#pragma once\n#define HAVE_USER_PATCH 1\n"
            "#define USER_PATCH_LIST { \\\n" + " \\\n".join(rows) + " \\\n}\n")
    HEADER.write_text(text)
    print(f"ecrit {HEADER.relative_to(ROOT)}  ({len(data['patches'])} patchs)")


def main():
    what = sys.argv[1] if len(sys.argv) > 1 else "all"
    if what in ("dump", "all"):
        raw = dump()
        data = parse(raw)
        JSON.write_text(json.dumps(data, indent=1))
        print(f"{len(data['patches'])} patchs lus -> {JSON.relative_to(ROOT)}")
        for n in range(min(4, len(data["patches"]))):
            pt = data["patches"][n]
            print(f"  {n:02d} SMP {pt['smp_lvl']:3d} SIN {pt['syn_lvl']:3d} VIO {pt['viol']:3d} REV {pt['rev']:3d}")
    if what in ("bake", "all"):
        data = json.loads(JSON.read_text())
        bake(data)


if __name__ == "__main__":
    main()
