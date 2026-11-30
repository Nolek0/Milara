"""Installe Milara sur la carte SD de la Switch, sans limite de taille.

Usage :
  python tools/installer.py                 cherche une carte SD de Switch branchee au PC
  python tools/installer.py --vers E:\\      copie vers ce lecteur
  python tools/installer.py --dossier       prepare build/carte-sd, a glisser sur la Switch en USB

Seuls les fichiers qui ont change sont copies. Seul le dossier switch/Milara de la carte est touche.
Le .nro est pris dans build/switch-pack (tools/switch.sh), les donnees dans assets.
"""
import argparse
import hashlib
import json
import os
import pathlib
import shutil
import string
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
FAT32_LIMIT = 4 * 1024 ** 3 - 1


def digest(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while block := f.read(1 << 20):
            h.update(block)
    return h.hexdigest()


def wanted(nro):
    """Fichiers a installer : chemin sur la carte -> fichier du PC."""
    files = {"switch/Milara/milara.nro": nro}
    for path in sorted((ROOT / "assets").rglob("*")):
        if path.is_file():
            files["switch/Milara/data/" + path.relative_to(ROOT / "assets").as_posix()] = path
    return files


def find_card():
    """Une carte de Switch : lecteur amovible avec un dossier switch, Nintendo ou atmosphere."""
    if os.name != "nt":
        return []
    import ctypes
    kernel = ctypes.windll.kernel32
    kernel.SetErrorMode(1)  # pas de fenetre pour les lecteurs vides
    found = []
    for letter in string.ascii_uppercase:
        root = pathlib.Path(f"{letter}:\\")
        if kernel.GetDriveTypeW(str(root)) != 2:
            continue
        try:
            if any((root / name).is_dir() for name in ("switch", "Nintendo", "atmosphere")):
                found.append(root)
        except OSError:
            pass
    return found


def install(target, nro):
    files = wanted(nro)
    for name, path in files.items():
        if path.stat().st_size > FAT32_LIMIT:
            sys.exit(f"{name} depasse 4 Go : une carte FAT32 ne peut pas le contenir, il faut le couper.")
    manifest_path = target / "switch/Milara/manifest.json"
    try:
        old = json.loads(manifest_path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        old = {}
    new = {name: digest(path) for name, path in files.items()}

    def intact(name):
        place = target / name
        return old.get(name) == new[name] and place.is_file() and place.stat().st_size == files[name].stat().st_size

    todo = [name for name in files if not intact(name)]
    size = sum(files[name].stat().st_size for name in todo)
    if shutil.disk_usage(target).free < size + 50 * 1024 ** 2:
        sys.exit(f"Pas assez de place : il faut {size / 1e6:.0f} Mo.")
    for name in todo:
        place = target / name
        place.parent.mkdir(parents=True, exist_ok=True)
        part = place.with_name(place.name + ".part")
        shutil.copyfile(files[name], part)
        if digest(part) != new[name]:
            part.unlink()
            sys.exit(f"Copie abimee : {name}. Verifie la carte et relance.")
        os.replace(part, place)
        print(f"  {files[name].stat().st_size / 1e6:8.1f} Mo  {name}")
    # Anciens fichiers de Milara, notes par une installation precedente.
    base = (target / "switch/Milara/data").resolve()
    for name in set(old) - set(new):
        place = (target / name).resolve()
        if place.is_relative_to(base) and place.is_file():
            place.unlink()
            print("  retire  ", name)
    manifest_path.parent.mkdir(parents=True, exist_ok=True)
    manifest_path.write_text(json.dumps(new, indent=1), encoding="utf-8")
    total = sum(path.stat().st_size for path in files.values())
    print(f"Installe : {len(todo)} fichier(s) copie(s), {size / 1e6:.1f} Mo sur {total / 1e6:.1f} Mo.")


parser = argparse.ArgumentParser(description="Installe Milara sur la carte SD")
parser.add_argument("--vers", type=pathlib.Path)
parser.add_argument("--dossier", action="store_true")
parser.add_argument("--nro", type=pathlib.Path, default=ROOT / "build/switch-pack/milara.nro")
options = parser.parse_args()
if not options.nro.is_file():
    sys.exit(f"Pas de {options.nro} : lance d'abord tools/switch.sh")
if options.dossier:
    destination = ROOT / "build/carte-sd"
    destination.mkdir(parents=True, exist_ok=True)
elif options.vers:
    destination = options.vers
else:
    cards = find_card()
    if len(cards) != 1:
        sys.exit("Aucune carte de Switch trouvee." if not cards else f"Plusieurs cartes : {cards}. Precise --vers.")
    destination = cards[0]
if not destination.is_dir():
    sys.exit(f"Introuvable : {destination}")
print("Vers", destination)
install(destination, options.nro)
if options.dossier:
    print("Glisse le dossier 'switch' de build/carte-sd a la racine de la carte SD de la Switch.")
