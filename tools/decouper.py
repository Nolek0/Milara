"""Decoupe l'enregistrement d'un personnage (toutes ses repliques a la suite) en une voix par replique.

  python tools/decouper.py luca fichier.mp3

Les repliques doivent avoir ete lues dans l'ordre de docs/voix.md, une par paragraphe.
Le decoupage se fait dans les silences les plus longs ; chaque morceau est compare a la longueur de son texte.
"""
import difflib
import json
import re
import subprocess
import unicodedata
import pathlib
import sys
import wave

import numpy as np

import son
import voix

RATE = 24000
ROOT = pathlib.Path(__file__).resolve().parent.parent
STEP = 0.01  # secondes


def loudness(x):
    n = int(RATE * STEP)
    frames = len(x) // n
    return np.sqrt(np.mean(x[:frames * n].reshape(frames, n) ** 2, axis=1))


def gaps(level, floor):
    """Silences : (debut, fin) en pas de 10 ms."""
    quiet = level < floor
    out, start = [], None
    for i, q in enumerate(quiet):
        if q and start is None:
            start = i
        elif not q and start is not None:
            out.append((start, i))
            start = None
    return out


def words(text):
    text = unicodedata.normalize("NFD", text.lower())
    text = "".join(c for c in text if unicodedata.category(c) != "Mn")
    return re.findall(r"[a-z0-9]+", text)


def listen(path, wanted):
    """Aligne le texte attendu sur les mots reconnus ; renvoie (fin, debut suivant) pour chaque coupure."""
    tool = ROOT / "tools" / "ecoute.ps1"
    wav = ROOT / "build" / "ecoute.wav"
    try:
        subprocess.run([son.ffmpeg(), "-y", "-loglevel", "error", "-i", str(path), "-ac", "1", "-ar", "16000", str(wav)], check=True)
        out = subprocess.run(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(tool), str(wav)], capture_output=True, timeout=600).stdout
    except (OSError, subprocess.SubprocessError):
        return None
    heard = []
    for line in out.decode("mbcs", "replace").splitlines():
        parts = line.split("	")
        if len(parts) == 3:
            for w in words(parts[2]):
                heard.append((float(parts[0].replace(",", ".")), float(parts[1].replace(",", ".")), w))
    expected = [(k, w) for k, (_, text) in enumerate(wanted) for w in words(text)]
    if len(heard) < len(expected) * 0.4:
        return None
    # Alignement de deux suites de mots (Needleman-Wunsch), les mots proches comptent.
    n, m = len(expected), len(heard)
    score = np.zeros((n + 1, m + 1))
    score[:, 0] = -0.6 * np.arange(n + 1)
    score[0, :] = -0.6 * np.arange(m + 1)
    for i in range(1, n + 1):
        e = expected[i - 1][1]
        for j in range(1, m + 1):
            h = heard[j - 1][2]
            same = difflib.SequenceMatcher(None, e, h).ratio()
            score[i, j] = max(score[i - 1, j - 1] + (2.0 * same - 0.8), score[i - 1, j] - 0.6, score[i, j - 1] - 0.6)
    pairs, i, j = {}, n, m
    while i > 0 and j > 0:
        same = difflib.SequenceMatcher(None, expected[i - 1][1], heard[j - 1][2]).ratio()
        if abs(score[i, j] - (score[i - 1, j - 1] + 2.0 * same - 0.8)) < 1e-9:
            if same > 0.34:
                pairs[i - 1] = j - 1
            i, j = i - 1, j - 1
        elif abs(score[i, j] - (score[i - 1, j] - 0.6)) < 1e-9:
            i -= 1
        else:
            j -= 1
    out = []
    for k in range(len(wanted) - 1):
        mine = [pairs[i] for i, (line, _) in enumerate(expected) if line == k and i in pairs]
        theirs = [pairs[i] for i, (line, _) in enumerate(expected) if line == k + 1 and i in pairs]
        if not mine or not theirs or max(mine) >= min(theirs):
            return None
        out.append((heard[max(mine)][1], heard[min(theirs)][0]))
    return out


def split(who, path, write=True):
    wanted = [(n, voix.spoken(t)) for n, w, t in voix.lines() if w == who]
    x = son.read(path, RATE)
    level = loudness(x)
    floor = max(np.percentile(level, 20) * 2.5, level.max() * 0.02)
    silences = [g for g in gaps(level, floor) if g[0] > 0 and g[1] < len(level)]
    need = len(wanted) - 1
    ranked = sorted(silences, key=lambda g: g[1] - g[0], reverse=True)
    clear = need == 0 or (len(ranked) >= need and (len(ranked) == need or (ranked[need - 1][1] - ranked[need - 1][0]) > 1.5 * (ranked[need][1] - ranked[need][0])))
    boundaries = None if clear else listen(path, wanted)
    if clear:  # lu avec [long pause] entre les repliques : les grandes pauses suffisent
        longest = sorted(ranked[:need])
        cuts = [0] + [(a + b) // 2 for a, b in longest] + [len(level)]
        chars = np.array([len(t) for _, t in wanted], float)
    elif boundaries:  # la reconnaissance vocale de Windows dit ou finit chaque replique
        longest = []
        for end, start in boundaries:
            inside = [g for g in silences if g[0] >= end / STEP - 8 and g[1] <= start / STEP + 8]
            g = max(inside, key=lambda g: g[1] - g[0]) if inside else (int(end / STEP), int(start / STEP))
            longest.append(g)
        cuts = [0] + [(a + b) // 2 for a, b in longest] + [len(level)]
        chars = np.array([len(t) for _, t in wanted], float)
    else:
        if len(silences) < need:
            raise SystemExit(f"{who} : {len(silences)} silences pour {need} coupures")
        # Alignement : on choisit les silences qui donnent a chaque replique une duree proche de celle de son texte,
        # en preferant les longues pauses.
        chars = np.array([len(t) for _, t in wanted], float)
        marks = [(0, 0)] + silences + [(len(level), len(level))]
        middle = [(a + b) // 2 for a, b in marks]
        pause = [(b - a) * STEP for a, b in marks]
        total = len(level) * STEP - sum(pause[1:-1]) * 0.5
        rate = total / chars.sum()
        big = 1e18
        m = len(marks)
        cost = np.full((len(wanted) + 1, m), big)
        back = np.zeros((len(wanted) + 1, m), int)
        cost[0][0] = 0.0
        for k in range(1, len(wanted) + 1):
            want = chars[k - 1] * rate
            for j in range(1, m):
                if k == len(wanted) and j != m - 1:
                    continue
                for i in range(max(0, j - 40), j):
                    if cost[k - 1][i] >= big:
                        continue
                    d = (middle[j] - middle[i]) * STEP
                    c = cost[k - 1][i] + 4.0 * np.log((d + 0.35) / (want + 0.35)) ** 2 - (2.5 * pause[j] if j < m - 1 else 0.0)
                    if c < cost[k][j]:
                        cost[k][j], back[k][j] = c, i
        chosen, j = [], m - 1
        for k in range(len(wanted), 0, -1):
            chosen.append(j)
            j = back[k][j]
        chosen = chosen[::-1]
        longest = [marks[j] for j in chosen[:-1]]
    cuts = [0] + [(a + b) // 2 for a, b in longest] + [len(level)]
    lengths = np.array([(b - a) * STEP for a, b in zip(cuts, cuts[1:])])
    rate = lengths.sum() / chars.sum()
    worst = np.max(np.abs(np.log((lengths + 0.4) / (chars * rate + 0.4))))
    print(f"{who} : {len(wanted)} repliques, {lengths.sum():.0f} s, {'pauses nettes' if clear else 'alignement'}, plus petite pause coupee {min((b - a for a, b in longest), default=0) * STEP:.2f} s, plus grand ecart de longueur x{np.exp(worst):.2f}")
    for (number, text), a, b, s in zip(wanted, cuts, cuts[1:], lengths):
        print(f"   {s:5.1f} s  {text[:70]}")
        piece = x[int(a * STEP * RATE):int(b * STEP * RATE)]
        if write:
            voix.keep(number, piece)
        check = ROOT / "build" / "voix" / f"{who}_{number}.wav"
        check.parent.mkdir(parents=True, exist_ok=True)
        with wave.open(str(check), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(16000)
            pcm = np.interp(np.arange(0, len(piece), RATE / 16000), np.arange(len(piece)), piece)
            w.writeframes((np.clip(pcm, -1, 1) * 32767).astype(np.int16).tobytes())
    return worst


if __name__ == "__main__":
    split(sys.argv[1], sys.argv[2], "--essai" not in sys.argv)
    voix.sheet()
