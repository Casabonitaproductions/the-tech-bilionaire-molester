#!/usr/bin/env python3
"""Portraits de fond du FM-1 : 9 PNG (3 skins x 3 etats) -> firmware/gen/face.h.

    python3 tools/mkfaces.py <zuk0> <zuk1> <zuk2> <bez0> <bez1> <bez2> <muk0> <muk1> <muk2>

Ordre : skin 0 (ZUK) etats 0/1/2, skin 1 (BEZ), skin 2 (MUK).
Etat 0 = avant, 1 = vieux, 2 = detruit. Le firmware melange les trois selon la
salissure du patch.
"""
import sys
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
    if im.size != (W, H):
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


def main():
    args = sys.argv[1:10]
    if len(args) != 9:
        sys.exit(__doc__)
    out = open("firmware/gen/face.h", "w")
    out.write("/* genere par tools/mkfaces.py — 3 skins x 3 etats, 240x240, 1 bit */\n")
    out.write("#define FACE_W 240\n#define FACE_H 240\n#define FACE_STRIDE 30\n")
    names = []
    for i, p in enumerate(args):
        skin, stage = i // 3, i % 3
        name = "FACE_%d_%d" % (skin, stage)
        bits = dither(load(p))
        out.write("static const uint8_t %s[%d] = {\n" % (name, len(bits)))
        for j in range(0, len(bits), 24):
            out.write("    " + ",".join(str(b) for b in bits[j:j + 24]) + ",\n")
        out.write("};\n")
        names.append(name)
    out.write("\n/* [skin][etat] */\nstatic const uint8_t *const FACE_SKIN[3][3] = {\n")
    for s in range(3):
        out.write("    {%s, %s, %s},\n" % tuple(names[s * 3:s * 3 + 3]))
    out.write("};\n")
    out.close()
    print("face.h ecrit : 9 portraits, %d octets" % (9 * W * STRIDE))


if __name__ == "__main__":
    main()
