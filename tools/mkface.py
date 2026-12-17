#!/usr/bin/env python3
"""Portraits de fond du FM-1 : 2 ou 3 PNG -> bitmaps 1 bit 240x240 (face.h).

Trois etats, dans cet ordre : jeune premier -> homme age et abime -> mutation
body horror. Le firmware fait un fondu pixel par pixel entre les etages selon la
violence, donc le personnage se deteriore a mesure qu'on salit le patch.

    python3 tools/mkface.py jeune.png vieux.png [monstre.png] [--preview]
"""
import sys, os
from PIL import Image, ImageOps

W = H = 240
STRIDE = W // 8

BAYER = [
    0, 32, 8, 40, 2, 34, 10, 42,
    48, 16, 56, 24, 50, 18, 58, 26,
    12, 44, 4, 36, 14, 46, 6, 38,
    60, 28, 52, 20, 62, 30, 54, 22,
    3, 35, 11, 43, 1, 33, 9, 41,
    51, 19, 59, 27, 49, 17, 57, 25,
    15, 47, 7, 39, 13, 45, 5, 37,
    63, 31, 55, 23, 61, 29, 53, 21,
]


def load(path):
    im = Image.open(path).convert("L")
    w, h = im.size
    # certains rendus sortent avec une bordure claire : on recadre au carre utile
    m = int(min(w, h) * 0.05)
    im = im.crop((m, m, w - m, h - m))
    im = im.resize((W, H), Image.LANCZOS)
    return ImageOps.autocontrast(im, cutoff=1)


def dither(im):
    px = im.load()
    bits = bytearray(W * STRIDE)
    for y in range(H):
        for x in range(W):
            if px[x, y] > (BAYER[(y & 7) * 8 + (x & 7)] * 255 // 63):
                bits[y * STRIDE + (x >> 3)] |= 1 << (7 - (x & 7))
    return bits


def emit(f, name, bits):
    f.write("static const uint8_t %s[%d] = {\n" % (name, len(bits)))
    for i in range(0, len(bits), 24):
        f.write("    " + ",".join(str(b) for b in bits[i:i + 24]) + ",\n")
    f.write("};\n")


def preview(bits, path):
    pv = Image.new("L", (W, H), 0)
    p = pv.load()
    for y in range(H):
        for x in range(W):
            if bits[y * STRIDE + (x >> 3)] >> (7 - (x & 7)) & 1:
                p[x, y] = 255
    pv.resize((480, 480), Image.NEAREST).save(path)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if len(args) < 2:
        print(__doc__)
        return 1
    stages = [("FACE_YOUNG", dither(load(args[0]))), ("FACE_MAD", dither(load(args[1])))]
    if len(args) > 2:
        stages.append(("FACE_MON", dither(load(args[2]))))
    root = os.path.expanduser("~/fm1/src/im")
    out = os.path.join(root, "firmware/gen/face.h")
    with open(out, "w") as f:
        f.write("/* genere par tools/mkface.py — %d portraits 240x240, 1 bit */\n" % len(stages))
        f.write("#define FACE_W 240\n#define FACE_H 240\n#define FACE_STRIDE 30\n")
        for name, bits in stages:
            emit(f, name, bits)
    tot = sum(len(b) for _, b in stages)
    print("ecrit %s : %s, %d octets"
          % (out, ", ".join("%s %d px" % (n, sum(bin(v).count("1") for v in b)) for n, b in stages), tot))
    if "--preview" in sys.argv:
        for i, (n, b) in enumerate(stages):
            preview(b, "/tmp/face-%d.png" % i)
        print("apercus ecrits")
    return 0


if __name__ == "__main__":
    sys.exit(main())
