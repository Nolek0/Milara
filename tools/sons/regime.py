"""Suit le regime d'un moteur 4 temps dans un enregistrement.

On cherche la frequence du cycle complet (deux tours : tous les cylindres ont allume une fois) :
c'est la vraie periode du son, celle qu'on decoupe ensuite. regime = cycle * 120."""
import numpy as np


def spectrum_score(mag, freqs, cands, top):
    out = np.empty(len(cands))
    for j, c in enumerate(cands):
        k = np.arange(1, int(top / c) + 1)
        on = np.interp(k * c, freqs, mag).mean()
        off = np.interp((k - 0.5) * c, freqs, mag).mean()
        out[j] = on - off
    return out


def track(x, rate, lo_rpm=600.0, hi_rpm=7500.0, hop=0.01, win=0.12, top=1800.0):
    n = int(win * rate)
    h = int(hop * rate)
    pad = 8 * n
    cands = np.geomspace(lo_rpm / 120.0, hi_rpm / 120.0, 500)
    window = np.hanning(n)
    starts = list(range(0, max(len(x) - n, 1), h))
    freqs = np.fft.rfftfreq(pad, 1 / rate)
    score = np.zeros((len(starts), len(cands)))
    for i, s in enumerate(starts):
        seg = x[s:s + n]
        if len(seg) < n:
            seg = np.pad(seg, (0, n - len(seg)))
        mag = np.log1p(np.abs(np.fft.rfft(seg * window, pad)) * 200)
        score[i] = spectrum_score(mag, freqs, cands, top)
    # Chemin le plus regulier (le regime change de moins de ~5 % en 10 ms).
    logc = np.log(cands)
    jump = 0.05
    acc = score[0].copy()
    back = np.zeros((len(starts), len(cands)), int)
    span = int(np.ceil(jump / (logc[1] - logc[0])))
    for i in range(1, len(starts)):
        new = np.empty_like(acc)
        for j in range(len(cands)):
            a, b = max(j - span, 0), min(j + span + 1, len(cands))
            pen = acc[a:b] - 2.0 * ((np.arange(a, b) - j) / span) ** 2
            m = int(np.argmax(pen))
            back[i, j] = a + m
            new[j] = pen[m] + score[i, j]
        acc = new
    path = [int(np.argmax(acc))]
    for i in range(len(starts) - 1, 0, -1):
        path.append(back[i, path[-1]])
    path.reverse()
    t = np.array([(s + n / 2) / rate for s in starts])
    return t, cands[np.array(path)] * 120.0  # tr/min
