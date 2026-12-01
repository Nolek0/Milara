"""Voix des dialogues, avec ElevenLabs (offre gratuite : citer ElevenLabs, pas d'usage commercial).

La cle ne va JAMAIS dans le projet : une seule ligne dans  %USERPROFILE%/.milara/elevenlabs.txt

  python tools/voix.py feuille   ecrit docs/voix.md : toutes les phrases et leur numero (gratuit)
  python tools/voix.py voix      liste les voix que ta cle peut utiliser (gratuit)
  python tools/voix.py           fabrique les voix qui manquent
  python tools/voix.py importer  prend les fichiers faits a la main : dossier  voix/<numero>.mp3 (ou .wav, .m4a)

Le choix des voix est dans data/voix.json. Une phrase changee est refaite seule, les autres sont gardees.
"""
import hashlib
import json
import os
import pathlib
import sys
import urllib.error
import urllib.request

try:
    import numpy as np
except ModuleNotFoundError:  # le Python de Blender, lui, a numpy
    import glob
    import subprocess
    found = sorted(glob.glob("C:/Program Files/Blender Foundation/*/*/python/bin/python.exe"))
    if not found:
        raise SystemExit("Il manque numpy : python -m pip install numpy")
    sys.exit(subprocess.call([found[-1], *sys.argv]))

import son

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "assets" / "audio" / "voix"
RATE = 24000
API = "https://api.elevenlabs.io/v1"
sys.stdout.reconfigure(encoding="utf-8")


def lines():
    """Toutes les phrases de l'histoire, dans l'ordre : (numero, qui, texte)."""
    story = json.loads((ROOT / "assets" / "story" / "histoire.json").read_text(encoding="utf-8"))
    out = []

    def walk(x):
        if isinstance(x, dict):
            for k, v in x.items():
                if k == "say":
                    for who, text in v:
                        number = fnv(f"{who}|{text}")
                        if all(number != o[0] for o in out):
                            out.append((number, who, text))
                else:
                    walk(v)
        elif isinstance(x, list):
            for v in x:
                walk(v)

    walk(story)
    return out


def fnv(text):
    """Le meme numero que dans le jeu (Story.cpp) : FNV-1a sur 64 bits."""
    h = 0xCBF29CE484222325
    for byte in text.encode("utf-8"):
        h = ((h ^ byte) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return f"{h:016x}"


def spoken(text):
    for a, b in (("*", ""), ("«", ""), ("»", ""), ("€", " euros"), ("Dernier message reçu :", "Dernier message reçu."), ("Marco :", "")):
        text = text.replace(a, b)
    return " ".join(text.split())


def key():
    path = pathlib.Path.home() / ".milara" / "elevenlabs.txt"
    value = path.read_text(encoding="utf-8-sig").strip() if path.exists() else os.environ.get("ELEVENLABS_API_KEY", "").strip()
    if not value:
        raise SystemExit(f"Pas de cle. Mets-la, seule, dans le fichier {path}")
    return value


def ask(url, body=None, accept="application/json"):
    headers = {"xi-api-key": key(), "Accept": accept}
    if body is not None:
        headers["Content-Type"] = "application/json"
    request = urllib.request.Request(url, headers=headers, data=None if body is None else json.dumps(body).encode("utf-8"))
    try:
        with urllib.request.urlopen(request, timeout=120) as answer:
            return answer.read()
    except urllib.error.HTTPError as e:
        raise RuntimeError(f"ElevenLabs refuse ({e.code}) : {e.read().decode('utf-8', 'replace')[:300]}") from None


def voices():
    return [(v["name"], v["voice_id"], v.get("category", "?"), (v.get("labels") or {})) for v in json.loads(ask(API + "/voices"))["voices"]]


def casting():
    return json.loads((ROOT / "data" / "voix.json").read_text(encoding="utf-8"))


def sheet():
    cast = casting()["personnages"]
    text = ["# Feuille des voix", "", "Un fichier par phrase, nommé avec son numéro. Les voix déjà faites ont une croix.", ""]
    for who in dict.fromkeys(w for _, w, _ in lines()):
        c = cast.get(who, {})
        text += [f"## {c.get('nom', who)}", "", f"Voix voulue : {c.get('description', 'à choisir')}", "", "| | Numéro | Phrase |", "| --- | --- | --- |"]
        text += [f"| {'x' if (OUT / (n + '.son')).exists() else ''} | {n} | {t} |" for n, w, t in lines() if w == who] + [""]
    (ROOT / "docs" / "voix.md").write_text("\n".join(text), encoding="utf-8", newline="\n")
    print("Feuille ecrite : docs/voix.md")


def keep(number, audio):
    son.write(OUT / f"{number}.son", son.tidy(audio, RATE), RATE)


def make():
    settings = casting()
    cast = settings["personnages"]
    todo = [line for line in lines() if not (OUT / (line[0] + ".son")).exists()]
    if not todo:
        print("Toutes les voix sont deja faites.")
        return
    known = voices()
    chosen = {}
    for who in dict.fromkeys(w for _, w, _ in todo):
        for wish in cast.get(who, {}).get("voix", []):
            found = next((v for v in known if v[0].lower().startswith(wish.lower())), None)
            if found:
                chosen[who] = found
                break
        print(f"  {who:8} -> {chosen[who][0] if who in chosen else 'AUCUNE VOIX (voir data/voix.json)'}")
    total = sum(len(spoken(t)) for _, w, t in todo if w in chosen)
    print(f"{len(todo)} phrases, environ {total} credits.")
    if "--oui" not in sys.argv and input("On y va ? (o/n) ").strip().lower() != "o":
        return
    made = 0
    for number, who, text in todo:
        if who not in chosen:
            continue
        c = cast.get(who, {})
        body = {"text": spoken(text), "model_id": settings.get("modele", "eleven_multilingual_v2"),
                "voice_settings": {"stability": c.get("stabilite", 0.45), "similarity_boost": 0.8, "style": c.get("style", 0.35), "use_speaker_boost": True}}
        url = f"{API}/text-to-speech/{chosen[who][1]}?output_format="
        try:
            try:
                audio = np.frombuffer(ask(url + "pcm_24000", body, "*/*"), np.int16) / 32768.0
            except RuntimeError as e:
                if "output_format" not in str(e) and "subscription" not in str(e):
                    raise
                path = OUT / "essai.mp3"
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(ask(url + "mp3_44100_128", body, "audio/mpeg"))
                audio = son.read(path, RATE)
                path.unlink()
        except RuntimeError as e:
            print(f"ARRET sur {who} : {e}")
            break
        keep(number, audio)
        made += 1
        print(f"[{made}] {who} : {text[:60]}")
    print(f"{made} voix faites.")
    sheet()


def bring():
    count = 0
    for number, _, _ in lines():
        for ending in (".wav", ".mp3", ".m4a", ".ogg", ".aac", ".flac"):
            path = ROOT / "voix" / (number + ending)
            if path.exists():
                keep(number, son.read(path, RATE))
                count += 1
                break
    print(f"{count} voix importees.")
    sheet()


if __name__ == "__main__":
    what = next((a for a in sys.argv[1:] if not a.startswith("-")), "")
    if what == "feuille":
        sheet()
    elif what == "voix":
        for name, _, kind, labels in voices():
            print(f"{name:34} {kind:14} {labels.get('gender', ''):8} {labels.get('age', ''):12} {labels.get('accent', ''):12}")
    elif what == "importer":
        bring()
    else:
        make()
