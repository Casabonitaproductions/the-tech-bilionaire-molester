#!/usr/bin/env python3
"""mp3/wav -> tableau C 16 bits mono 22,05 kHz pour le firmware THE TECH BILIONAIRE MOLESTER.

    tools/mkvoice.py assets/dont_touch.mp3 firmware/gen/dont_touch.h vc_touch [--name TOUCH]

Rogne le silence, normalise la crete a ~30000 et ecrit un `static const signed
short <sym>[]` plus `<SYM>_LEN`. Le moteur audio tourne a 44,1 kHz : un sample a
22,05 kHz se lit avec un pas de 0,5, donc la hauteur ne bouge pas.
"""
import os
import struct
import subprocess
import sys
import tempfile
import wave

RATE = 22050
PEAK = 30000


def decode(src, dst):
    subprocess.run(
        ["ffmpeg", "-v", "error", "-y", "-i", src, "-ac", "1", "-ar", str(RATE),
         "-af", "silenceremove=start_periods=1:start_threshold=-45dB:start_silence=0.02,"
                "areverse,silenceremove=start_periods=1:start_threshold=-45dB:start_silence=0.02,areverse",
         "-sample_fmt", "s16", "-f", "wav", dst],
        check=True)


def main():
    if len(sys.argv) < 4:
        print(__doc__)
        return 1
    src, out, sym = sys.argv[1], sys.argv[2], sys.argv[3]
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as t:
        tmp = t.name
    try:
        decode(src, tmp)
        w = wave.open(tmp)
        n = w.getnframes()
        s = list(struct.unpack("<%dh" % n, w.readframes(n)))
    finally:
        os.unlink(tmp)

    peak = max(1, max(abs(x) for x in s))
    g = PEAK / peak
    s = [max(-32767, min(32767, int(round(x * g)))) for x in s]

    lines = [
        "/* genere par tools/mkvoice.py — ne pas editer */",
        "#define %s_LEN %du" % (sym.upper(), len(s)),
        "static const signed short %s[%s_LEN] = {" % (sym, sym.upper()),
    ]
    for i in range(0, len(s), 16):
        lines.append(",".join(str(x) for x in s[i:i + 16]) + ",")
    lines.append("};")
    os.makedirs(os.path.dirname(out) or ".", exist_ok=True)
    with open(out, "w") as f:
        f.write("\n".join(lines) + "\n")
    print("%s: %d echantillons, %.2f s, gain %.3f -> %s" % (sym, len(s), len(s) / RATE, g, out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
