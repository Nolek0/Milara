"""Musiques de Milara : melodies originales, instruments calcules (aucun enregistrement).

Lancer avec le Python de Blender (il a numpy) : python.exe tools/musique.py [morceau]
"""
import pathlib
import sys
import wave

import numpy as np

import son

ROOT = pathlib.Path(__file__).resolve().parent.parent
RATE = 24000
rng = np.random.default_rng(5)
NAMES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


def hz(note):
    """'A4', 'C#5', 'Bb3' -> frequence."""
    n = NAMES[note[0]] + (1 if "#" in note else 0) - (1 if "b" in note[1:] else 0) + 12 * (int(note[-1]) + 1)
    return 440.0 * 2 ** ((n - 69) / 12)


CHORDS = {"": (0, 4, 7), "m": (0, 3, 7), "7": (0, 4, 7, 10), "m7": (0, 3, 7, 10), "9": (0, 4, 10, 14), "o": (0, 3, 6, 9), "6": (0, 4, 7, 9), "m6": (0, 3, 7, 9)}


def chord(name, octave):
    root = name[0] + (name[1] if len(name) > 1 and name[1] in "#b" else "")
    kind = name[len(root):]
    base = hz(root + str(octave))
    return [base * 2 ** (i / 12) for i in CHORDS[kind]], base


class Track:
    """Une piste stereo qui boucle : ce qui depasse la fin revient au debut."""

    def __init__(self, seconds):
        self.n = int(seconds * RATE)
        self.mix = np.zeros((self.n, 2))
        self.wet = np.zeros((self.n, 2))

    def add(self, x, at, gain=1.0, pan=0.0, reverb=0.25):
        i = int(at * RATE) % self.n
        left, right = np.cos((pan + 1) * np.pi / 4), np.sin((pan + 1) * np.pi / 4)
        while len(x):
            k = min(len(x), self.n - i)
            part = x[:k, None] * np.array([left, right]) * gain
            self.mix[i:i + k] += part
            self.wet[i:i + k] += part * reverb
            x, i = x[k:], 0

    def finish(self, name, size=1.7, level=0.16):
        m = int(size * 1.6 * RATE)
        t = np.arange(m) / RATE
        out = self.mix.copy()
        for c in range(2):
            ir = rng.normal(size=m) * np.exp(-t * 6.2 / size)
            ir[: int(0.012 * RATE)] *= 0.2
            smooth = np.cumsum(ir)
            ir = 0.55 * ir + 0.45 * (smooth - np.concatenate([np.zeros(7), smooth[:-7]])) / 7 * 2
            ir /= np.sqrt(np.sum(ir ** 2))
            size_fft = self.n  # circulaire : la boucle reste parfaite
            kernel = np.zeros(size_fft)
            kernel[: min(m, size_fft)] = ir[: min(m, size_fft)]
            out[:, c] += np.fft.irfft(np.fft.rfft(self.wet[:, c]) * np.fft.rfft(kernel), size_fft)
        out -= out.mean(0)
        out *= level / np.sqrt(np.mean(out ** 2))
        out = np.tanh(out * 1.15) / 1.15
        path = ROOT / "assets" / "audio" / "musique" / f"{name}.son"
        son.write(path, out * 0.95, RATE)
        check = ROOT / "build" / f"{name}.wav"
        check.parent.mkdir(exist_ok=True)
        with wave.open(str(check), "wb") as w:
            w.setnchannels(2)
            w.setsampwidth(2)
            w.setframerate(RATE)
            w.writeframes((np.clip(out, -1, 1) * 32767).astype(np.int16).tobytes())
        print(f"{name:18} {self.n / RATE:5.1f} s  {path.stat().st_size / 1e6:.2f} Mo  crete {np.abs(out).max():.2f}")


def pluck(f, seconds, bright=0.5, hold=0.996, body=0.0):
    """Corde pincee (Karplus-Strong)."""
    s = (1 - bright) * 0.5  # le filtre qui eteint les aigus retarde un peu : on en tient compte pour rester juste
    n = int(RATE / f - s)
    frac = RATE / f - s - n
    total = int(seconds * RATE)
    line = rng.uniform(-1, 1, n + 2)
    for _ in range(int((1 - bright) * 8)):
        line = 0.5 * (line + np.roll(line, 1))
    line -= line.mean()
    line /= np.abs(line).max() + 1e-9
    out = np.empty(total + n + 2)
    out[: n + 2] = line
    i = n + 2
    while i < total + n + 2:  # par blocs d'une periode
        k = min(n, total + n + 2 - i)
        x0, x1, x2 = (out[i - n - d: i - n - d + k] for d in (0, 1, 2))
        out[i: i + k] = hold * ((1 - s) * ((1 - frac) * x0 + frac * x1) + s * ((1 - frac) * x1 + frac * x2))
        i += k
    out = out[n + 2:]
    t = np.arange(len(out)) / RATE
    if body:
        out = out + body * np.sin(2 * np.pi * 110 * t) * np.exp(-t * 25)
    fade = min(int(0.04 * RATE), len(out))
    out[-fade:] *= np.linspace(1, 0, fade)
    attack = min(40, len(out))
    out[:attack] *= np.linspace(0, 1, attack)
    return out


def tremolo(f, seconds):
    """Mandoline : deux cordes, coups rapides."""
    out = np.zeros(int((seconds + 0.5) * RATE))
    t = 0.0
    k = 0
    while t < seconds - 0.03:
        for d in (1.0, 1.0035):
            x = pluck(f * d, 0.42, 0.72, 0.9915) * (0.8 + 0.25 * rng.random()) * (1.0 if k % 2 == 0 else 0.82)
            i = int((t + rng.uniform(0, 0.004)) * RATE)
            m = min(len(x), len(out) - i)
            out[i: i + m] += x[:m] * 0.5
        t += 0.076 + rng.uniform(-0.004, 0.004)
        k += 1
    n = len(out)
    swell = np.interp(np.arange(n) / RATE, [0, 0.06, seconds * 0.4, seconds, seconds + 0.5], [0.55, 0.9, 1.0, 0.75, 0.0])
    return out * swell


def tone(f, seconds, harmonics, attack=0.03, release=0.12, vibrato=0.0, speed=5.4, detune=(1.0,), decay=0.0, late=0.25):
    n = int((seconds + release) * RATE)
    t = np.arange(n) / RATE
    depth = vibrato * np.clip((t - late) / 0.25, 0, 1)
    out = np.zeros(n)
    for d in detune:
        phase = 2 * np.pi * np.cumsum(f * d * (1 + depth * np.sin(2 * np.pi * speed * t + d * 40))) / RATE + rng.uniform(0, 6.28)
        for k, a in enumerate(harmonics, 1):
            if f * k < RATE * 0.45 and a:
                out += a * np.sin(phase * k + k) * np.exp(-t * decay * (1 + 0.5 * k))
    env = np.interp(t, [0, attack, max(seconds, attack + 0.001), seconds + release], [0, 1, 0.85, 0])
    return out * env / len(detune) ** 0.6


STRINGS = [1 / k ** 1.35 for k in range(1, 13)]
REEDS = [1, 0.55, 0.65, 0.35, 0.42, 0.2, 0.24, 0.1, 0.12, 0.06]
HORN = [0.6, 1.0, 0.85, 0.6, 0.5, 0.28, 0.2, 0.12, 0.08]
WOOD = [1, 0.06, 0.42, 0.05, 0.2, 0.03, 0.08]
PIANO = [1, 0.5, 0.32, 0.22, 0.14, 0.09, 0.06, 0.03]
VIBES = [1, 0.0, 0.0, 0.35, 0.0, 0.0, 0.0, 0.0, 0.0, 0.10]


def strings(f, s):
    return tone(f, s, STRINGS, 0.18, 0.35, 0.004, 5.2, (0.9965, 0.999, 1.002, 1.0045))


def accordion(f, s):
    return tone(f, s, REEDS, 0.035, 0.06, 0.0, 5, (0.9975, 1.0, 1.0032)) * 0.6


def horn(f, s):
    return tone(f, s, HORN, 0.05, 0.14, 0.006, 5.6, (1.0,), 0.0, 0.2) * 0.5


def clarinet(f, s):
    return tone(f, s, WOOD, 0.03, 0.07, 0.004, 5.5) * 0.7


def piano(f, s):
    return tone(f, s + 0.4, PIANO, 0.004, 0.3, 0, 5, (0.9997, 1.0004), 0.75) * 0.8


def vibes(f, s):
    x = tone(f, s + 0.8, VIBES, 0.004, 0.4, 0, 5, (1.0,), 0.8)
    return x * (1 + 0.18 * np.sin(2 * np.pi * 5.3 * np.arange(len(x)) / RATE))


def bass(f, s):
    return pluck(f, min(s + 0.25, 1.6), 0.16, 0.9945, 0.35) * 1.3


def guitar(f, s):
    return pluck(f, min(s + 0.6, 2.2), 0.36, 0.9955, 0.12)


def noise(seconds, low, high, decay):
    n = int(seconds * RATE)
    spec = np.fft.rfft(rng.normal(size=n))
    f = np.fft.rfftfreq(n, 1 / RATE)
    spec *= (f > low) & (f < high)
    x = np.fft.irfft(spec, n)
    x /= np.abs(x).max() + 1e-9
    return x * np.exp(-np.arange(n) / RATE * decay)


def kick(power=1.0):
    t = np.arange(int(0.3 * RATE)) / RATE
    return np.sin(2 * np.pi * (48 * t + 5 * (1 - np.exp(-t * 35)))) * np.exp(-t * 13) * power


def timpani(f, seconds=1.4):
    t = np.arange(int(seconds * RATE)) / RATE
    x = sum(a * np.sin(2 * np.pi * f * k * t) * np.exp(-t * d) for a, k, d in ((1, 1, 3.0), (0.5, 1.5, 4.5), (0.3, 1.98, 6), (0.2, 2.44, 8)))
    return x * np.clip(t / 0.004, 0, 1) + noise(seconds, 60, 500, 40) * 0.4


def song(line):
    """'A4 1, D5 .5, - 1' -> [(note ou None, temps)]"""
    out = []
    for item in line.replace("|", ",").split(","):
        item = item.strip()
        if item:
            note, beats = item.split()
            out.append((None if note == "-" else note, float(beats)))
    return out


def play(track, line, beat, start, instrument, gain, pan=0.0, reverb=0.3, octave=1.0, late=0.012):
    at = start
    for note, beats in song(line):
        if note:
            track.add(instrument(hz(note) * octave, beats * beat * 0.97), at + rng.uniform(0, late), gain * rng.uniform(0.9, 1.05), pan, reverb)
        at += beats * beat
    return at


# ------------------------------------------------------------------ morceaux

def famille():
    """Valse lente en re mineur : la maison, les repas, les promesses."""
    beat = 60 / 92
    bars = "Dm Dm Gm Dm A7 A7 Dm Dm Gm Gm Dm Dm E7 A7 Dm Dm F C7 C7 F Bb F A7 Dm Gm Gm Dm Dm E7 A7 Dm Dm".split()
    t = Track(len(bars) * 3 * beat)
    first = "A4 1, D5 1, F5 1 | E5 1.5, D5 .5, C#5 1 | D5 2, Bb4 1 | A4 3 | G4 1, A4 1, Bb4 1 | C#5 1.5, E5 .5, G5 1 | F5 2, E5 1 | D5 3"
    second = "Bb4 1, D5 1, G5 1 | F5 1.5, E5 .5, D5 1 | F5 1, A5 2 | F5 3 | E5 1, D5 1, B4 1 | A4 1, C#5 1, E5 1 | D5 3 | D5 2, - 1"
    middle = "C5 1, F5 1, A5 1 | G5 2, E5 1 | Bb5 1, A5 1, G5 1 | A5 3 | D5 1, F5 1, Bb5 1 | A5 2, F5 1 | E5 1, F5 .5, E5 .5, C#5 1 | D5 3"
    at = play(t, first + "|" + second, beat, 0, tremolo, 0.42, 0.22, 0.4)
    at = play(t, middle, beat, at, accordion, 0.10, -0.25, 0.35)
    play(t, second, beat, at, tremolo, 0.42, 0.22, 0.4)
    play(t, second, beat, at, strings, 0.10, -0.4, 0.5, 0.5)
    for i, name in enumerate(bars):
        notes, root = chord(name, 3)
        start = i * 3 * beat
        t.add(bass(root / 2 if root > 150 else root, beat * 1.6), start, 0.55, 0.0, 0.12)
        for b in (1, 2):
            for k, f in enumerate(notes[-3:]):
                t.add(guitar(f, beat * 0.8), start + b * beat + k * 0.014 + rng.uniform(0, 0.008), 0.24, -0.3, 0.25)
        if i >= 8 and i % 4 == 0:
            for f in notes[:3]:
                t.add(strings(f, 4 * 3 * beat * 0.95), start, 0.028, 0.45, 0.6)
    t.finish("famille", 1.9)


def ville():
    """Jazz de nuit : contrebasse, balais, vibraphone, trompette bouchee."""
    beat = 60 / 74
    bars = "Am7 D9 Am7 E7 Am7 D9 F7 E7 Dm7 G9 C6 A7 Dm7 E7 Am7 E7 Am7 D9 Am7 E7 Dm7 E7 Am6 Am6".split()
    t = Track(len(bars) * 4 * beat)
    swing = beat * 0.64
    for i, name in enumerate(bars):
        notes, root = chord(name, 2)
        start = i * 4 * beat
        following, after = chord(bars[(i + 1) % len(bars)], 2)
        walk = [root, notes[1] if i % 2 else notes[2], notes[2] if i % 2 else notes[1], after * (2 ** (-1 / 12) if i % 3 else 2 ** (1 / 12))]
        for b, f in enumerate(walk):
            t.add(bass(f / 2 if f > 125 else f, beat * 0.9), start + b * beat + rng.uniform(0, 0.012), 0.6, 0.0, 0.1)
        t.add(noise(0.5, 1500, 9000, 7), start + beat, 0.05, 0.2, 0.2)
        t.add(noise(0.5, 1500, 9000, 7), start + 3 * beat, 0.055, 0.2, 0.2)
        for b in range(4):
            t.add(noise(0.18, 5000, 11500, 26), start + b * beat, 0.05, 0.35, 0.15)
            if b % 2:
                t.add(noise(0.12, 5000, 11500, 34), start + b * beat + swing, 0.035, 0.35, 0.15)
        for k, f in enumerate(notes):  # vibraphone, en deux touches
            t.add(vibes(f * 2, beat * 1.6), start + (0 if i % 2 else swing) + k * 0.02, 0.075, -0.4, 0.5)
            if i % 2:
                t.add(vibes(f * 2, beat), start + 2 * beat + swing, 0.05, -0.4, 0.5)
    theme = "- 1, E5 .66, G5 .34, A5 2 | - 1, F#5 .66, E5 .34, D5 2 | - .66, C5 .34, E5 1, D5 .66, C5 .34, A4 1 | B4 3, - 1"
    reply = "- 1, A5 .66, G5 .34, E5 2 | - 1, F#5 1, A5 2 | C6 1, A5 .66, F5 .34, Eb5 2 | E5 1.5, D5 .5, B4 1, G#4 1"
    bridge = "F5 1, A5 1, C6 1.5, A5 .5 | B5 1, G5 1, F5 2 | E5 1, G5 1, B5 2 | C#6 2, A5 2 | A5 1, F5 1, D5 2 | E5 1, G#4 1, B4 2 | C5 3, - 1 | - 4"
    at = play(t, theme, beat, 0, horn, 0.15, 0.3, 0.55)
    at = play(t, reply, beat, at, horn, 0.15, 0.3, 0.55)
    at = play(t, bridge, beat, at, clarinet, 0.15, 0.1, 0.5)
    play(t, theme, beat, at, horn, 0.15, 0.3, 0.55)
    t.finish("ville", 2.1)


def tension():
    """Poursuite et bagarre : cordes graves obstinees, timbales, tic-tac."""
    beat = 60 / 116
    t = Track(24 * 4 * beat)
    low = ["D2", "D2", "F2", "D2", "Eb2", "D2", "C2", "D2"]
    high = ["D2", "D2", "F2", "D2", "G2", "F2", "Eb2", "C#2"]
    for bar in range(24):
        start = bar * 4 * beat
        pattern = high if bar % 4 == 3 else low
        shift = 2 ** (3 / 12) if 8 <= bar < 12 else 2 ** (5 / 12) if 16 <= bar < 20 else 1.0
        for k, name in enumerate(pattern):
            f = hz(name) * shift
            t.add(tone(f, beat * 0.30, STRINGS, 0.012, 0.05, 0, 5, (0.997, 1.0, 1.003)), start + k * beat / 2, 0.20 if k % 4 == 0 else 0.14, -0.15, 0.2)
            t.add(tone(f * 2, beat * 0.22, STRINGS, 0.012, 0.05, 0, 5, (0.998, 1.002)), start + k * beat / 2, 0.08, 0.2, 0.2)
        for k in range(8):
            t.add(noise(0.05, 4500, 10000, 90), start + k * beat / 2, 0.07 if k % 2 else 0.11, 0.5, 0.1)
        t.add(kick(), start, 0.55, 0, 0.05)
        t.add(kick(), start + 2.5 * beat, 0.40, 0, 0.05)
        if bar % 2 == 1:
            t.add(noise(0.28, 300, 7000, 16), start + 3 * beat, 0.20, 0.1, 0.35)
        if bar % 4 == 0:
            t.add(timpani(hz("D2") * shift), start, 0.45, -0.2, 0.4)
        if bar % 4 == 3:
            for k in range(6):
                t.add(timpani(hz("D2") * shift, 0.7), start + (2.5 + k * 0.25) * beat, 0.16 + 0.05 * k, -0.2, 0.35)
        if bar % 4 == 2 and bar >= 4:  # accord qui monte
            for name in ("D4", "Eb4", "A4"):
                x = strings(hz(name) * shift, beat * 7)
                x = x * np.linspace(0.1, 1, len(x)) ** 2
                t.add(x * (1 + 0.5 * np.sin(2 * np.pi * 9 * np.arange(len(x)) / RATE)), start, 0.05, 0.35, 0.5)
    for start_bar, line in ((8, "F4 3, Eb4 1 | D4 4 | Ab4 3, G4 1 | F4 4"), (16, "G4 3, F4 1 | Eb4 2, G4 2 | Bb4 3, Ab4 1 | G4 4")):
        play(t, line, beat, start_bar * 4 * beat, horn, 0.22, 0.0, 0.5, 0.5)
    t.finish("tension", 1.6, 0.17)


def tarantelle():
    """Radio : danse du sud, accordeon et tambourin, en 6/8."""
    beat = 60 / 138 / 3 * 1.0  # une croche
    bars = "Am Am E7 Am Am Am E7 Am C G7 G7 C Dm Am E7 Am F C G7 C Dm Am E7 Am".split()
    t = Track(len(bars) * 6 * beat)
    a = "E5 1, A5 1, B5 1, C6 2, B5 1 | A5 1, C6 1, A5 1, E5 3 | D5 1, E5 1, F5 1, E5 2, D5 1 | C5 1, B4 1, A4 1, A4 3"
    b = "E5 1, A5 1, B5 1, C6 2, E6 1 | D6 1, C6 1, B5 1, A5 3 | G#5 1, B5 1, D6 1, C6 1, B5 1, G#5 1 | A5 3, A5 3"
    c = "G5 1, E5 1, G5 1, C6 2, G5 1 | F5 1, D5 1, F5 1, B5 2, F5 1 | F5 1, G5 1, A5 1, B5 1, A5 1, G5 1 | C6 3, G5 3"
    d = "F5 1, A5 1, D6 1, C6 1, B5 1, A5 1 | E5 1, A5 1, C6 1, B5 1, A5 1, E5 1 | G#5 1, A5 1, B5 1, D6 1, B5 1, G#5 1 | A5 3, A5 3"
    e = "A5 2, F5 1, C6 2, A5 1 | G5 2, E5 1, C6 3 | B5 1, A5 1, G5 1, F5 1, E5 1, D5 1 | E5 3, C5 3"
    play(t, "|".join((a, b, c, d, e, d)), beat, 0, accordion, 0.13, 0.15, 0.2, 1.0, 0.004)
    for i, name in enumerate(bars):
        notes, root = chord(name, 3)
        start = i * 6 * beat
        for k, f in ((0, root / 2), (3, notes[2] / 2)):
            t.add(bass(f, beat * 2), start + k * beat, 0.5, 0, 0.08)
        for k in (2, 5):
            for q, f in enumerate(notes[:3]):
                t.add(guitar(f, beat), start + k * beat + q * 0.006, 0.22, -0.35, 0.15)
        for k in range(6):
            t.add(noise(0.10, 6000, 11800, 45), start + k * beat, 0.13 if k in (0, 3) else 0.06, 0.4, 0.15)
        t.add(noise(0.12, 200, 2500, 35), start + 3 * beat, 0.16, 0.4, 0.15)
        if i % 8 >= 4 and i % 2 == 0:
            t.add(tremolo(notes[2] * 2, 10 * beat), start, 0.10, -0.2, 0.3)
    t.finish("radio_tarantelle", 1.1)


def swing():
    """Radio : petit orchestre de cabaret, clarinette et cuivres."""
    beat = 60 / 148
    bars = "F6 D7 Gm7 C7 F6 D7 Gm7 C7 F7 Bb6 Bbm6 F6 G7 C7 F6 C7 A7 A7 D7 D7 G7 G7 C7 C7 F6 D7 Gm7 C7 Bb6 Bbm6 F6 F6".split()
    t = Track(len(bars) * 4 * beat)
    late = beat * 0.66
    for i, name in enumerate(bars):
        notes, root = chord(name, 3)
        start = i * 4 * beat
        line = [root, notes[1], notes[2], notes[-1]] if i % 2 else [root, notes[2], notes[1], root * 2 ** (-1 / 12)]
        for b, f in enumerate(line):
            t.add(bass(f / 2, beat * 0.9), start + b * beat, 0.55, 0, 0.08)
            for q, g in enumerate(notes[-3:]):
                t.add(guitar(g, beat * 0.35) [: int(beat * 0.5 * RATE)], start + b * beat + q * 0.004, 0.20 if b % 2 else 0.14, -0.4, 0.1)
            t.add(noise(0.22, 5500, 11500, 22), start + b * beat, 0.055, 0.35, 0.12)
            if b % 2:
                t.add(noise(0.12, 5500, 11500, 34), start + b * beat + late, 0.04, 0.35, 0.12)
                t.add(noise(0.14, 900, 7000, 26), start + b * beat, 0.07, 0.1, 0.15)
        if i % 4 == 3:  # reponse des cuivres
            for q, g in enumerate(notes[:3]):
                t.add(horn(g * 2, beat * 0.35), start + beat + late, 0.11, 0.3, 0.25)
                t.add(horn(g * 2, beat * 0.9), start + 2 * beat + late, 0.12, 0.3, 0.25)
    a = "A5 .66, C6 .34, D6 1, C6 .66, A5 .34, F5 1 | F#5 1, A5 .66, C6 .34, A5 2 | Bb5 .66, D6 .34, F6 1, D6 .66, Bb5 .34, G5 1 | E5 1, G5 .66, Bb5 .34, A5 2"
    b = "A5 .66, C6 .34, D6 1, F6 .66, D6 .34, C6 1 | C6 1, A5 .66, F#5 .34, D5 2 | G5 .66, Bb5 .34, D6 1, C6 1, Bb5 1 | A5 1, G5 .66, E5 .34, C5 2"
    c = "F5 1, A5 .66, C6 .34, Eb6 2 | D6 1, Bb5 .66, G5 .34, F5 2 | Db6 1, Bb5 1, F5 2 | C6 1, A5 1, F5 2 | B5 .66, D6 .34, F6 1, D6 1, B5 1 | Bb5 1, G5 1, E5 2 | F5 3, - 1 | - 4"
    d = "C#6 1, E6 1, G6 1, E6 1 | C#6 2, A5 2 | C6 1, D6 1, F#6 1, D6 1 | C6 2, A5 2 | B5 1, D6 1, F6 1, D6 1 | B5 2, G5 2 | Bb5 1, C6 1, E6 1, G6 1 | E6 2, C6 2"
    play(t, "|".join((a, b, c, d, a)), beat, 0, clarinet, 0.15, 0.1, 0.25)
    play(t, "Bb5 1, D6 1, F6 2 | Db6 1, F6 1, G6 2 | C6 1, A5 1, F5 2 | F5 3, - 1", beat, 28 * 4 * beat, clarinet, 0.15, 0.1, 0.25)
    t.finish("radio_swing", 1.0)


def deuil():
    """Piano et cordes, tres lent : les pertes."""
    beat = 60 / 60
    bars = "Cm Ab Eb G7 Cm Fm Cm G7 Ab Eb Fm Cm Fm G7 Cm Cm".split()
    t = Track(len(bars) * 4 * beat)
    for i, name in enumerate(bars):
        notes, root = chord(name, 3)
        start = i * 4 * beat
        t.add(piano(root / 2, beat * 3), start, 0.30, -0.2, 0.4)
        for k, f in enumerate([notes[0], notes[1], notes[2], notes[1] * 2, notes[2], notes[1]]):
            t.add(piano(f, beat * 1.4), start + k * beat * 0.66, 0.15, -0.1, 0.45)
        for f in notes[:3]:
            t.add(strings(f, 4 * beat), start, 0.03, 0.4, 0.6)
    line = "- 1, G4 1, C5 1, Eb5 1 | D5 1.5, C5 .5, Ab4 2 | Bb4 1, G4 1, Eb5 2 | D5 3, - 1 | - 1, G5 1, Eb5 1, C5 1 | Ab5 2, G5 1, F5 1 | Eb5 2, D5 1, C5 1 | B4 3, - 1"
    reply = "C5 1, Eb5 1, Ab5 2 | G5 2, Eb5 2 | F5 1.5, Eb5 .5, D5 1, C5 1 | Eb5 3, - 1 | F5 1, Ab5 1, C6 2 | B5 1, G5 1, D5 2 | C5 4 | - 4"
    at = play(t, line, beat, 0, piano, 0.34, 0.15, 0.5)
    play(t, reply, beat, at, piano, 0.34, 0.15, 0.5)
    play(t, reply, beat, at, strings, 0.07, 0.3, 0.6)
    t.finish("deuil", 2.6, 0.14)


ALL = {"famille": famille, "ville": ville, "tension": tension, "radio_tarantelle": tarantelle, "radio_swing": swing, "deuil": deuil}
if __name__ == "__main__":
    for name, make in ALL.items():
        if len(sys.argv) < 2 or name in sys.argv[1:]:
            make()
