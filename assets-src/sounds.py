# The sounds, made here (no recordings): the village's tune in three layers that loop together (the lute and the fiddle's
# drone; the whistle's melody; the drums of danger), the morning's birds, the sea, the bell, a dog, steel, a horn, earth.
#   python3 assets-src/sounds.py <out dir>    writes 32 kHz .wav; scripts then make .ogg of them (ffmpeg -q:a 4)
import sys, wave
import numpy as np
OUT = sys.argv[1]; SR = 32000; rng = np.random.default_rng(5)
hz = lambda m: 440 * 2 ** ((m - 69) / 12)
def save(name, x, peak):
    x = np.asarray(x, float); x = x / (np.abs(x).max() + 1e-9) * peak
    if x.ndim == 1: x = np.stack([x, x], 1)
    with wave.open(f'{OUT}/{name}.wav', 'wb') as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes((x * 32767).astype('<i2').tobytes())
    print(name, '%.1f s' % (len(x) / SR))
def low(x, f):
    n = len(x); X = np.fft.rfft(x); k = np.fft.rfftfreq(n, 1 / SR); return np.fft.irfft(X / (1 + (k / f) ** 4), n)
def band(x, a, b):
    n = len(x); X = np.fft.rfft(x); k = np.fft.rfftfreq(n, 1 / SR); return np.fft.irfft(X * np.exp(-((np.log(k + 1) - np.log((a * b) ** .5)) / (np.log(b / a) / 2)) ** 2), n)
def add(buf, x, at, pan=0.0, g=1.0):  # wraps past the end, so a loop has no seam
    i = (int(at * SR) + np.arange(len(x))) % len(buf)
    np.add.at(buf[:, 0], i, x * g * np.sqrt((1 - pan) / 2)); np.add.at(buf[:, 1], i, x * g * np.sqrt((1 + pan) / 2))
def hall(buf, wet=0.28):  # a soft room, looped
    n = len(buf); out = buf.copy()
    for c in (0, 1):
        ir = rng.standard_normal(int(SR * 1.6)) * np.exp(-np.arange(int(SR * 1.6)) / SR * 3.6); ir = low(ir, 3500); ir /= np.sqrt((ir ** 2).sum())
        h = np.zeros(n); h[:len(ir)] = ir
        out[:, c] += wet * np.fft.irfft(np.fft.rfft(buf[:, c]) * np.fft.rfft(h), n)
    return out
Q = 0.66; BARS = 16; LEN = int(BARS * 3 * Q * SR)
def lute(m, dur=2.2):
    n = int(SR * dur); p = int(SR / hz(m)); d = low(rng.standard_normal(p), 5000); y = np.zeros(n); y[:p] = d
    for i in range(p, n, p):
        k = min(p, n - i); prev = y[i - p:i][:k]; y[i:i + k] = 0.4975 * (prev + np.roll(y[i - p:i], 1)[:k])
    return y * np.minimum(1, (n - np.arange(n)) / (0.2 * SR))
def whistle(m, dur):
    n = int(SR * (dur + 0.12)); t = np.arange(n) / SR
    vib = 1 + 0.006 * np.sin(2 * np.pi * 5.2 * t) * np.clip((t - 0.22) * 4, 0, 1); ph = 2 * np.pi * np.cumsum(hz(m) * vib * (1 - 0.02 * np.exp(-t * 40))) / SR
    e = np.clip(t / 0.045, 0, 1) * np.clip((dur + 0.10 - t) / 0.10, 0, 1) * (0.85 + 0.15 * np.exp(-t * 6))
    return (np.sin(ph) + 0.16 * np.sin(2 * ph) + 0.05 * np.sin(3 * ph) + 0.05 * band(rng.standard_normal(n), hz(m) * 0.9, hz(m) * 2.4) * 3) * e
def fiddle(m, dur):
    n = int(SR * (dur + 0.5)); t = np.arange(n) / SR; ph = 2 * np.pi * hz(m) * np.cumsum(1 + 0.004 * np.sin(2 * np.pi * 5.6 * t + m)) / SR
    y = sum(np.sin(k * ph) / k ** 1.25 * (1.25 if k in (2, 3, 5) else 1) for k in range(1, 12)); return low(y, 2600) * np.clip(t / 0.30, 0, 1) * np.clip((dur + 0.45 - t) / 0.45, 0, 1)
D, G, A, Bm = (50, 57, 62, 66), (43, 55, 59, 62), (45, 57, 61, 64), (47, 54, 59, 62)
CH = [D, G, D, A, D, G, A, D, Bm, G, D, A, D, G, A, D]
TUNE = [[(74, 1), (76, .5), (78, .5), (81, 1)], [(79, 1.5), (78, .5), (76, 1)], [(78, 1), (74, 1), (69, 1)], [(76, 2.5)], [(74, 1), (76, .5), (78, .5), (81, 1)], [(83, 1.5), (81, .5), (79, 1)], [(78, 1), (76, 1), (73, 1)], [(74, 2.5)],
  [(83, 1), (81, .5), (83, .5), (86, 1)], [(83, 1.5), (81, .5), (79, 1)], [(81, 1), (78, 1), (74, 1)], [(76, 2.5)], [(74, 1), (76, .5), (78, .5), (81, 1)], [(79, 1), (78, .5), (76, .5), (74, 1)], [(76, 1), (73, 1), (69, 1)], [(74, 2.5)]]
base, lead, dread = np.zeros((LEN, 2)), np.zeros((LEN, 2)), np.zeros((LEN, 2))
for b in range(BARS):
    c, t0 = CH[b], b * 3 * Q
    for k, m in enumerate((c[0], c[2], c[1], c[3], c[2], c[1])): add(base, lute(m), t0 + k * Q / 2 + rng.uniform(0, .012), -0.3 + 0.1 * (k % 3), 0.55 if k else 0.8)
    for m in (c[0], c[1]): add(base, fiddle(m, 3 * Q), t0, 0.35, 0.055)
    t = t0
    for m, l in TUNE[b]: add(lead, whistle(m, l * Q * 0.94), t + rng.uniform(0, .012), 0.12, 0.5); t += l * Q
    if b >= 8: add(lead, fiddle(c[3], 3 * Q), t0, -0.35, 0.10)
    for k, g in ((0, 1.0), (1.5, 0.55), (2, 0.8)):
        n = int(SR * 0.9); tt = np.arange(n) / SR; dr = np.sin(2 * np.pi * (46 * tt + 7 * (1 - np.exp(-tt * 18)))) * np.exp(-tt * 5) + 0.25 * low(rng.standard_normal(n), 700) * np.exp(-tt * 30)
        add(dread, dr, t0 + k * Q, 0, g)
    for m, g in ((38, .5), (45, .3), (46 if b % 4 == 3 else 41, .22)): add(dread, low(fiddle(m, 3 * Q), 600), t0, -0.2, g * 0.6)
save('tune_base', hall(base), 0.55); save('tune_lead', hall(lead, 0.4), 0.50); save('tune_dread', hall(dread), 0.70)
# the birds: little phrases, each bird its own, over twenty seconds
n = 20 * SR; bd = np.zeros((n, 2))
for _ in range(26):
    at, pan, f0, kind = rng.uniform(0, 20), rng.uniform(-.8, .8), rng.uniform(2300, 4300), rng.integers(3); g = rng.uniform(.15, .6)
    for k in range(rng.integers(2, 7)):
        d = rng.uniform(.05, .13); t = np.arange(int(d * SR)) / SR; u = t / d
        f = f0 * (1 + (0.35 * u if kind == 0 else -0.30 * u if kind == 1 else 0.18 * np.sin(u * 20)))
        add(bd, np.sin(2 * np.pi * np.cumsum(f) / SR) * np.sin(np.pi * u) ** 1.5, at + k * d * rng.uniform(1.15, 1.6), pan, g)
save('birds', hall(bd, 0.5), 0.35)
n = 16 * SR; sea = np.zeros((n, 2)); t = np.arange(n) / SR
for c in (0, 1): sea[:, c] = band(rng.standard_normal(n), 120, 1800) * (0.55 + 0.30 * np.sin(2 * np.pi * t / 8 + c * 0.7) + 0.15 * np.sin(2 * np.pi * t * 3 / 16))
save('sea', sea, 0.4)
n = int(3.2 * SR); t = np.arange(n) / SR
save('bell', sum(a * np.sin(2 * np.pi * 523 * r * t + r) * np.exp(-t * d) for r, a, d in ((.5, .5, .9), (1, 1, 1.2), (1.19, .7, 1.7), (1.5, .4, 2.2), (2, .8, 2.4), (2.51, .4, 3.4), (3.01, .3, 4.5), (4.17, .25, 7), (5.4, .2, 11))) * np.minimum(1, t / 0.002), 0.6)
n = int(.26 * SR); t = np.arange(n) / SR; f = 520 * np.exp(-((t - .05) / .07) ** 2) + 260
bark = np.sign(np.sin(2 * np.pi * np.cumsum(f) / SR)) * .5 + .7 * rng.standard_normal(n)
save('bark', band(bark, 450, 2200) * np.clip(t / .012, 0, 1) * np.exp(-t * 13), 0.5)
for k in range(3):
    n = int(.5 * SR); t = np.arange(n) / SR; b = 900 + 260 * k
    save(f'clash{k}', sum(np.sin(2 * np.pi * b * r * t + r) * np.exp(-t * (14 + 5 * r)) for r in (1, 1.71, 2.43, 3.77, 5.2)) + 1.4 * band(rng.standard_normal(n), 900, 6000) * np.exp(-t * 55), 0.4)
n = int(2.2 * SR); t = np.arange(n) / SR; f = np.where(t < .55, hz(50), hz(57)) * (1 + .004 * np.sin(2 * np.pi * 5 * t)); ph = 2 * np.pi * np.cumsum(f) / SR
save('horn', low(sum(np.sin(k * ph) / k for k in range(1, 14)), 1100) * np.clip(t / .09, 0, 1) * np.clip((2.2 - t) / .6, 0, 1), 0.55)
n = int(.7 * SR); t = np.arange(n) / SR
save('earth', low(rng.standard_normal(n), 220) * np.exp(-t * 5) * np.clip(t / .03, 0, 1) + .25 * band(rng.standard_normal(n), 500, 2500) * np.exp(-t * 14), 0.6)
n = int(.4 * SR); t = np.arange(n) / SR
save('door', low(rng.standard_normal(n), 500) * np.exp(-t * 22) + .8 * np.sin(2 * np.pi * 95 * t) * np.exp(-t * 18), 0.6)
