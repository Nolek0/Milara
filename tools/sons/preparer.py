"""Prepare les sons des voitures du jeu a partir d'enregistrements Freesound (tous CC0).

    python tools/sons/preparer.py DOSSIER_WAV

DOSSIER_WAV contient <id>.wav (mono, 32 kHz) pour chaque id de tools/sons/sources.tsv.
Ecrit assets/audio/voiture/*.son et assets/audio/voiture/voiture.json (les reglages, a retoucher a l'oreille).
"""
import json
import pathlib
import sys
import wave

import numpy as np

ICI = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(ICI.parent))
import son  # noqa: E402  (tools/son.py : format .son du jeu)

RATE = 32000
OUT = ICI.parent.parent / "assets" / "audio" / "voiture"


def read(folder, ident):
    w = wave.open(str(folder / f"{ident}.wav"))
    assert w.getframerate() == RATE and w.getnchannels() == 1, ident
    return np.frombuffer(w.readframes(w.getnframes()), np.int16).astype(np.float32) / 32768


def rms(x):
    return float(np.sqrt(np.mean(np.square(x)) + 1e-12))


def level(x, db):
    """Meme niveau moyen pour tous : les volumes se reglent ensuite dans voiture.json."""
    return x * (10 ** (db / 20) / rms(x))


def peak(x, db):
    return x * (10 ** (db / 20) / (np.abs(x).max() + 1e-9))


def envelope(x, ms=10):
    n = int(RATE * ms / 1000)
    frames = len(x) // n
    return np.sqrt(np.mean(np.square(x[: frames * n].reshape(frames, n)), axis=1) + 1e-12), n


def loop(x, fade=0.08):
    """Boucle sans raccord : la fin se fond dans le debut."""
    f = int(fade * RATE)
    f = min(f, len(x) // 3)
    w = np.sin(np.linspace(0, np.pi / 2, f)) ** 2
    body = x[: len(x) - f].copy()
    body[:f] = x[:f] * w + x[len(x) - f:] * (1 - w)
    return body


def trim(x, start=0.04, end=0.04):
    return x[int(start * RATE): len(x) - int(end * RATE)]


def steady(x, seconds, band=None):
    """La fenetre la plus reguliere (et la plus forte dans la bande voulue)."""
    if band:
        spec = np.fft.rfft(x)
        freqs = np.fft.rfftfreq(len(x), 1 / RATE)
        spec[(freqs < band[0]) | (freqs > band[1])] = 0
        y = np.fft.irfft(spec, len(x))
    else:
        y = x
    env, n = envelope(y, 50)
    k = max(int(seconds * RATE / n), 1)
    best, at = -1e9, 0
    for i in range(0, len(env) - k):
        part = env[i:i + k]
        score = np.log(part.mean()) * (3 if band else 0.3) - np.std(np.log(part))
        if score > best:
            best, at = score, i
    s = at * n
    return x[s: s + int(seconds * RATE)]


def events(x, count, gap=0.15, longest=1.5, quiet=34):
    """Les coups les plus forts d'un enregistrement (portieres, tole...), du plus fort au plus faible."""
    env, n = envelope(x, 5)
    db = 20 * np.log10(env)
    found = []
    used = np.zeros(len(env), bool)
    for i in np.argsort(db)[::-1]:
        if used[i] or db[i] < db.max() - 30:
            continue
        a = i
        while a > 0 and db[a - 1] > db[i] - 30 and i - a < int(0.3 * RATE / n):
            a -= 1
        b = i
        while b < len(env) - 1 and db[b] > db[i] - quiet and (b - a) * n < longest * RATE:
            b += 1
        lo, hi = max(a - int(gap * RATE / n), 0), min(b + int(gap * RATE / n), len(env))
        if used[lo:hi].any():
            continue
        used[lo:hi] = True
        s, e = max(a * n - int(0.01 * RATE), 0), min(b * n + int(0.05 * RATE), len(x))
        clip = x[s:e].copy()
        tail = min(int(0.04 * RATE), len(clip) // 3)
        clip[-tail:] *= np.linspace(1, 0, tail)
        found.append(clip)
        if len(found) == count:
            break
    return found


def write(name, x):
    son.write(OUT / f"{name}.son", np.clip(x, -1, 1), RATE)
    return f"voiture/{name}.son"


def main():
    folder = pathlib.Path(sys.argv[1])
    OUT.mkdir(parents=True, exist_ok=True)
    for old in OUT.glob("*.son"):
        old.unlink()
    r = lambda i: read(folder, i)  # noqa: E731

    # --- Moteur essence, banc d'essai : regimes mesures sur le spectre (pics d'allumage) ---
    # charge 0 : pied leve ; 1 : pleine charge. dedans : micro dans le compartiment moteur.
    loops = [
        (162515, 162516, 1005, 0.0),
        (162518, 162519, 2430, 0.0),
        (162521, 162522, 6300, 0.0),
        (162509, 162510, 2560, 1.0),
        (162512, 162513, 6210, 1.0),
    ]
    essence = []
    for outside, inside, rpm, load in loops:
        for ident, where in ((outside, "dehors"), (inside, "dedans")):
            x = loop(level(trim(r(ident)), -18))
            essence.append({"fichier": write(f"essence_{rpm}_{'plein' if load else 'vide'}_{where}", x),
                            "regime": rpm, "charge": load, "dedans": where == "dedans"})

    # --- Diesel (camions) : un moteur diesel qui tourne regulierement ---
    diesel = loop(level(steady(r(723104), 4.0), -18), 0.12)
    diesel_loops = [{"fichier": write("diesel", diesel), "regime": 750, "charge": 0.5, "dedans": False}]

    # --- Pneus qui crissent, roulement dans l'habitacle, klaxon ---
    squeal = loop(level(steady(np.concatenate([r(71739), r(71738)]), 1.8, band=(900, 5000)), -18), 0.15)
    road = loop(level(steady(r(237374), 6.0), -18), 0.3)
    horn = loop(level(steady(r(162540), 1.6), -18), 0.3)

    # --- Coups ---
    door_events = events(r(556690), 2)
    shots = {
        "DoorOpen": [write("portiere_ouvre_1", peak(door_events[-1], -3))]
        + [write(f"portiere_ouvre_{i + 2}", peak(e, -3)) for i, e in enumerate(events(r(162532), 6)[3:5])],
        "DoorClose": [write("portiere_ferme_1", peak(r(778421), -1)), write("portiere_ferme_2", peak(door_events[0], -1))]
        + [write(f"portiere_ferme_{i + 3}", peak(e, -1)) for i, e in enumerate(events(r(162532), 2))],
        "Start": [write("demarrage", peak(trim(r(162528)[int(1.2 * RATE):int(4.5 * RATE)], 0, 0.02), -3))],
        "Crash": [write("accident_1", peak(r(592388), -1)), write("accident_2", peak(r(237375), -1)),
                  write("capot", peak(events(r(329516), 1, longest=2.5)[0], -1))],
        "Metal": [write(f"tole_{i + 1}", peak(e, -2)) for i, e in enumerate(events(r(798843), 6, longest=1.2))],
        "Scrape": [write("raclement", peak(r(697758), -2))],
        "Glass": [write("verre", peak(r(861043), -2))],
        "Shift": [write(f"vitesse_{i + 1}", peak(e, -6)) for i, e in enumerate(events(r(117558), 4, longest=0.4))],
        "Backfire": [write(f"petarade_{i + 1}", peak(e, -1)) for i, e in enumerate(events(r(675723), 3, longest=0.5))],
    }

    settings = {
        "_aide": "Sons des voitures (tools/sons/preparer.py). Les volumes et hauteurs se retouchent ici, sans recompiler.",
        "moteurs": {
            "essence": {"boucles": essence, "volume": 0.9, "aigus_pied_leve": 0.55},
            "diesel": {"boucles": diesel_loops, "volume": 1.0, "aigus_pied_leve": 0.7},
        },
        # hauteur : multiplie la hauteur du son, selon le type de voiture
        "types": {
            "normale": {"moteur": "essence", "hauteur": 1.0},
            "sportive": {"moteur": "essence", "hauteur": 0.92, "volume": 1.2},
            "v8": {"moteur": "essence", "hauteur": 0.72, "volume": 1.15, "grondement": 0.35},
            "camion": {"moteur": "diesel", "hauteur": 1.0, "volume": 1.1},
        },
        "pneus": {"fichier": write("pneus", squeal), "volume": 0.55},
        "route": {"fichier": write("route", road), "volume": 0.5},
        "klaxon": {"fichier": write("klaxon", horn), "volume": 0.8, "grave": 0.7},
        "coups": shots,
        "volumes": {"DoorOpen": 0.8, "DoorClose": 1.0, "Start": 0.9, "Crash": 1.0, "Metal": 0.9, "Scrape": 0.8,
                    "Glass": 0.8, "Shift": 0.35, "Backfire": 0.7},
    }
    (OUT / "voiture.json").write_text(json.dumps(settings, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    total = sum(p.stat().st_size for p in OUT.glob("*.son"))
    print(f"{len(list(OUT.glob('*.son')))} sons, {total / 1e6:.1f} Mo dans {OUT}")


if __name__ == "__main__":
    main()
