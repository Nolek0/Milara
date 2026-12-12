"""Publie une version de Milara sur GitHub, pour la mise a jour automatique de la Switch.

Usage :
  python tools/publier.py 0.11.1 --notes notes.md
  python tools/publier.py 0.11.1 --dossier build/carte-sd --titre "Milara 0.11.1 : ..."
  python tools/publier.py 0.11.1 --essai build/essai-maj --essai-url http://127.0.0.1:8765/assets

Le dossier (par defaut build/carte-sd, prepare par `tools/installer.py --dossier`)
contient switch/Milara/milara.nro et switch/Milara/data/.

Ce qui est envoye dans la version vX.Y.Z (pre-version) :
  - les fichiers nouveaux, colles bout a bout dans un ou plusieurs paquets
    p-<empreinte> (GitHub limite une version a 1000 fichiers). Les fichiers
    inchanges sont repris des paquets des anciennes versions : ne supprime pas
    les anciennes versions, ou republie ;
  - Milara-X.Y.Z-Switch.zip, pour une installation a la main ;
  - milara-maj.json en dernier : la liste que lit la Switch.
Il faut gh connecte (gh auth login). Relancer la meme commande reprend un envoi coupe.
"""
import argparse
import datetime
import hashlib
import json
import os
import pathlib
import subprocess
import sys
import tempfile
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
PREFIX = "switch/Milara/"
LIST_NAME = "milara-maj.json"


def digest(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while block := f.read(1 << 20):
            h.update(block)
    return h.hexdigest()


def wanted(folder):
    """Fichiers de la version : chemin sur la carte -> fichier du PC (comme installer.py)."""
    base = folder / "switch" / "Milara"
    nro = base / "milara.nro"
    if not nro.is_file():
        sys.exit(f"Pas de {nro}. Prepare le dossier avec : python tools/installer.py --dossier")
    files = {PREFIX + "milara.nro": nro}
    for path in sorted((base / "data").rglob("*")):
        if path.is_file() and not path.name.endswith((".part", ".ancien")):
            files[PREFIX + "data/" + path.relative_to(base / "data").as_posix()] = path
    if len(files) < 2:
        sys.exit(f"Pas de donnees dans {base / 'data'}.")
    return files


def gh(*args, capture=True):
    try:
        result = subprocess.run(["gh", *args], check=True, text=True, encoding="utf-8",
                                stdout=subprocess.PIPE if capture else None)
    except FileNotFoundError:
        sys.exit("gh introuvable : installe GitHub CLI puis lance gh auth login.")
    except subprocess.CalledProcessError as error:
        sys.exit(f"gh {' '.join(args[:3])} a echoue (code {error.returncode}).")
    return result.stdout if capture else ""


def all_assets(repo):
    """(etiquette, nom) -> adresse de l'API, pour toutes les versions."""
    out = gh("api", "--paginate", f"repos/{repo}/releases",
             "--jq", '.[] | .tag_name as $t | .assets[] | [$t, .name, .url, (.size|tostring)] | @tsv')
    assets = {}
    for line in out.splitlines():
        if line.strip():
            tag, name, url, size = line.split("\t")
            assets[(tag, name)] = (url, int(size))
    return assets


def build_zip(path, files, hashes):
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as archive:
        for name, source in files.items():
            archive.write(source, name)
        # Meme liste que tools/installer.py : la Switch sait ce qui est deja la.
        archive.writestr(PREFIX + "manifest.json", json.dumps(hashes, indent=1))


PACK_LIMIT = 1536 * 1024 ** 2  # GitHub refuse les fichiers de plus de 2 Go


def make_packs(names, files, hashes, folder):
    """Colle les fichiers nouveaux dans des paquets. Rend {sha: (nom du paquet, debut)}."""
    packs = []
    current, size, seen = None, 0, set()
    for name in names:
        sha = hashes[name]
        if sha in seen:
            continue
        seen.add(sha)
        length = files[name].stat().st_size
        if current is None or (size + length > PACK_LIMIT and size > 0):
            current = {"path": folder / f"paquet-{len(packs)}", "items": []}
            packs.append(current)
            size = 0
        current["items"].append((sha, files[name], size))
        size += length
    result = {}
    for pack in packs:
        h = hashlib.sha256()
        with open(pack["path"], "wb") as out:
            for sha, source, start in pack["items"]:
                with open(source, "rb") as f:
                    while block := f.read(1 << 20):
                        h.update(block)
                        out.write(block)
        final = pack["path"].with_name("p-" + h.hexdigest())
        os.replace(pack["path"], final)
        pack["path"] = final
        for sha, source, start in pack["items"]:
            result[sha] = (final.name, start)
    return result, [pack["path"] for pack in packs]


def manifest(version, files, hashes, places):
    """places : sha -> (adresse du paquet, debut)."""
    return {
        "version": version,
        "date": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "fichiers": [
            {"chemin": name, "sha256": hashes[name], "taille": files[name].stat().st_size,
             "url": places[hashes[name]][0], "debut": places[hashes[name]][1]}
            for name in files
        ],
    }


def previous_places(repo, assets):
    """Fichiers deja publies : sha -> (adresse du paquet, debut, taille), si le paquet existe encore."""
    urls = {url for url, _ in assets.values()}
    places = {}
    for (tag, name) in sorted(assets):
        if name != LIST_NAME:
            continue
        text = gh("release", "download", tag, "--repo", repo, "--pattern", LIST_NAME, "--output", "-")
        for item in json.loads(text).get("fichiers", []):
            if item.get("url") in urls:
                places.setdefault(item["sha256"], (item["url"], item.get("debut", 0), item["taille"]))
    return places


def main():
    parser = argparse.ArgumentParser(description="Publie une version de Milara sur GitHub")
    parser.add_argument("version", help="par exemple 0.11.1")
    parser.add_argument("--dossier", type=pathlib.Path, default=ROOT / "build/carte-sd")
    parser.add_argument("--titre")
    parser.add_argument("--notes", type=pathlib.Path, help="texte de la version (Markdown)")
    parser.add_argument("--cible", help="branche ou commit de l'etiquette (par defaut la branche courante)")
    parser.add_argument("--sans-zip", action="store_true")
    parser.add_argument("--depot", help="proprietaire/depot (par defaut assets/config/mise-a-jour.json)")
    parser.add_argument("--essai", type=pathlib.Path, help="n'envoie rien : prepare les fichiers dans ce dossier")
    parser.add_argument("--essai-url", default="http://127.0.0.1:8765/assets")
    options = parser.parse_args()

    version = options.version.lstrip("v")
    tag = "v" + version
    files = wanted(options.dossier.resolve())
    for name, path in files.items():
        if path.stat().st_size > PACK_LIMIT:
            sys.exit(f"{name} depasse 1,5 Go : GitHub refuse les fichiers aussi gros.")
    print(f"Empreintes de {len(files)} fichiers...")
    hashes = {name: digest(path) for name, path in files.items()}
    by_hash = {}
    for name, sha in hashes.items():
        by_hash.setdefault(sha, files[name])
    total = sum(path.stat().st_size for path in files.values())

    if options.essai:
        out = options.essai
        out.mkdir(parents=True, exist_ok=True)
        known = {}
        listing = out / LIST_NAME
        if listing.is_file():  # essai precedent : ses paquets sont repris
            for item in json.loads(listing.read_text(encoding="utf-8"))["fichiers"]:
                known.setdefault(item["sha256"], (item["url"], item["debut"]))
        new = [name for name in files if hashes[name] not in known]
        made, _ = make_packs(new, files, hashes, out)
        for sha, (pack, start) in made.items():
            known[sha] = (f"{options.essai_url}/{pack}", start)
        listing.write_text(json.dumps(manifest(version, files, hashes, known), indent=1), encoding="utf-8")
        print(f"Essai pret dans {out} ({len(files)} fichiers, {len(new)} nouveaux, {total / 1e6:.1f} Mo).")
        return

    repo = options.depot or json.loads((ROOT / "assets/config/mise-a-jour.json").read_text(encoding="utf-8"))["depot"]
    print(f"Depot {repo}, version {tag}")
    assets = all_assets(repo)
    tags = {t for t, _ in assets} | set(gh("release", "list", "--repo", repo, "--limit", "200",
                                           "--json", "tagName", "--jq", ".[].tagName").split())
    if (tag, LIST_NAME) in assets:
        sys.exit(f"{tag} est deja publiee avec sa liste. Choisis un autre numero.")
    if tag not in tags:
        target = options.cible or subprocess.run(["git", "rev-parse", "--abbrev-ref", "HEAD"], cwd=ROOT,
                                                 check=True, text=True, stdout=subprocess.PIPE).stdout.strip()
        args = ["release", "create", tag, "--repo", repo, "--prerelease", "--target", target,
                "--title", options.titre or f"Milara {version}"]
        args += ["--notes-file", str(options.notes)] if options.notes else ["--notes", f"Milara {version}."]
        gh(*args, capture=False)

    # Fichiers deja publies dans un paquet qui existe encore.
    known = {}
    for sha, (url, start, length) in previous_places(repo, assets).items():
        if sha in by_hash and length == by_hash[sha].stat().st_size:
            known[sha] = (url, start)
    new = [name for name in files if hashes[name] not in known]
    size = sum(files[name].stat().st_size for name in new)
    print(f"{len(files) - len(new)} fichier(s) deja sur GitHub, {len(new)} nouveau(x) ({size / 1e6:.1f} Mo).")

    with tempfile.TemporaryDirectory() as temp:
        temp = pathlib.Path(temp)
        if new:
            made, packs = make_packs(new, files, hashes, temp)
            for i, pack in enumerate(packs, 1):
                if (tag, pack.name) in assets:
                    continue  # deja envoye par un essai coupe
                print(f"  envoi du paquet {i}/{len(packs)} ({pack.stat().st_size / 1e6:.0f} Mo)")
                gh("release", "upload", tag, str(pack), "--repo", repo, "--clobber", capture=False)
                pack.unlink()
            assets = all_assets(repo)
            for sha, (pack, start) in made.items():
                if (tag, pack) not in assets:
                    sys.exit(f"Paquet {pack} introuvable sur GitHub apres l'envoi. Relance la commande.")
                known[sha] = (assets[(tag, pack)][0], start)
        if not options.sans_zip:
            archive = temp / f"Milara-{version}-Switch.zip"
            print(f"Zip pour l'installation a la main : {archive.name}")
            build_zip(archive, files, hashes)
            gh("release", "upload", tag, str(archive), "--repo", repo, "--clobber", capture=False)
            archive.unlink()
        listing = temp / LIST_NAME
        listing.write_text(json.dumps(manifest(version, files, hashes, known), indent=1), encoding="utf-8")
        gh("release", "upload", tag, str(listing), "--repo", repo, "--clobber", capture=False)
    print(f"Publie : {tag}. Les Switch connectees l'installeront au prochain lancement de Milara.")


if __name__ == "__main__":
    main()
