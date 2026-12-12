"""Pose la cle GitHub sur la carte SD, pour la mise a jour automatique de Milara.

Usage :
  python tools/cle_github.py --vers DOSSIER   dossier dezippe qui contient switch, a copier ensuite avec DBI
  python tools/cle_github.py                  cherche la carte SD de la Switch branchee
  python tools/cle_github.py --vers E:\\       (Windows) ou --vers /Volumes/SWITCH (Mac) : la carte elle-meme

La cle (en lecture seule, limitee au depot Milara) est demandee sans s'afficher,
verifiee aupres de GitHub, puis ecrite dans switch/Milara/cle-github.txt.
Elle ne va jamais dans le depot ni dans les versions publiees.
"""
import argparse
import getpass
import json
import os
import pathlib
import string
import sys
import urllib.error
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parent.parent


def find_cards():
    """Cartes de Switch branchees : un volume avec un dossier switch, Nintendo ou atmosphere."""
    if os.name == "nt":
        roots = [pathlib.Path(f"{letter}:\\") for letter in string.ascii_uppercase]
    else:
        volumes = pathlib.Path("/Volumes")
        roots = [p for p in volumes.iterdir() if p.is_dir()] if volumes.is_dir() else []
    found = []
    for root in roots:
        try:
            if any((root / name).is_dir() for name in ("switch", "Nintendo", "atmosphere")):
                found.append(root)
        except OSError:
            pass
    return found


def check(key, repo):
    request = urllib.request.Request(
        f"https://api.github.com/repos/{repo}/releases?per_page=1",
        headers={"Authorization": f"Bearer {key}", "Accept": "application/vnd.github+json",
                 "User-Agent": "Milara-cle"})
    try:
        with urllib.request.urlopen(request, timeout=20) as answer:
            return answer.status == 200, ""
    except urllib.error.HTTPError as error:
        reasons = {401: "cle refusee (mal copiee ou expiree)",
                   404: "la cle n'a pas acces au depot " + repo}
        return False, reasons.get(error.code, f"GitHub repond {error.code}")
    except OSError as error:
        return None, str(error)


def main():
    parser = argparse.ArgumentParser(description="Pose la cle GitHub sur la carte SD")
    parser.add_argument("--vers", type=pathlib.Path, help="racine de la carte SD, ou dossier qui contient switch")
    options = parser.parse_args()
    repo = json.loads((ROOT / "assets/config/mise-a-jour.json").read_text(encoding="utf-8"))["depot"]

    target = options.vers
    if target is None:
        cards = find_cards()
        if len(cards) != 1:
            sys.exit("Aucune carte de Switch trouvee. Avec DBI : --vers DOSSIER (le dossier dezippe qui contient switch)." if not cards
                     else f"Plusieurs cartes : {', '.join(map(str, cards))}. Precise --vers.")
        target = cards[0]
    if not target.is_dir():
        sys.exit(f"Introuvable : {target}")

    key = "".join(c for c in getpass.getpass("Colle la cle GitHub (elle ne s'affiche pas) puis Entree : ")
                  if c.isalnum() or c == "_")
    if not key:
        sys.exit("Aucune cle.")
    ok, reason = check(key, repo)
    if ok is False:
        sys.exit(f"Cle non posee : {reason}.")
    if ok is None:
        print(f"GitHub injoignable ({reason}) : cle posee sans verification.")
    place = target / "switch" / "Milara" / "cle-github.txt"
    place.parent.mkdir(parents=True, exist_ok=True)
    place.write_text(key + "\n", encoding="ascii")
    print(f"Cle posee : {place}")


if __name__ == "__main__":
    main()
