import wave, struct, sys, math

path = sys.argv[1]
spans = []
for a in sys.argv[2:]:
    lo, hi, label = a.split(':')
    spans.append((float(lo), float(hi), label))

w = wave.open(path)
n = w.getnframes()
s = struct.unpack('<%dh' % (n * 2), w.readframes(n))
L = s[0::2]
for t0, t1, label in spans:
    a, b = int(t0 * 44100), int(t1 * 44100)
    seg = L[a:b]
    if not seg:
        continue
    print("%-12s peak %6d  rms %7.1f  (%d ech.)" % (label, max(abs(x) for x in seg),
                                                    math.sqrt(sum(x * x for x in seg) / len(seg)), len(seg)))
