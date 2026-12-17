import wave, struct, sys, math

path = sys.argv[1]
t0 = float(sys.argv[2]) if len(sys.argv) > 2 else 2.0
step = float(sys.argv[3]) if len(sys.argv) > 3 else 0.117
count = int(sys.argv[4]) if len(sys.argv) > 4 else 16

w = wave.open(path)
n = w.getnframes()
s = struct.unpack('<%dh' % (n * 2), w.readframes(n))
L = s[0::2]


def f0(a, dur=0.05):
    N = int(dur * 44100)
    x = [L[a + i] for i in range(N)]
    best = (0, 1)
    for lag in range(int(44100 / 260), int(44100 / 38)):
        c = sum(x[i] * x[i + lag] for i in range(0, N - lag, 2))
        if c > best[0]:
            best = (c, lag)
    r = math.sqrt(sum(v * v for v in x) / N)
    return 44100 / best[1], r


for k in range(count):
    a = int((t0 + k * step) * 44100) + int(0.012 * 44100)
    if a + 4410 * 3 > len(L):
        break
    f, r = f0(a)
    print("pas %2d  t=%5d ms  rms %7.1f  f0 %7.1f Hz" % (k, (t0 + k * step) * 1000, r, f if r > 60 else 0))
