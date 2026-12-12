"""Publie une version de Milara sur GitHub, pour la mise a jour automatique de la Switch.

Usage :
  python tools/publier.py 0.11.1 --notes notes.md
  python tools/publier.py 0.11.1 --dossier build/carte-sd --titre "Milara 0.11.1 : ..."
  python tools/publier.py 0.11.1 --essai build/essai-maj --essai-url http://127.0.0.1:8765/assets

Le dossier (par defaut build/carte-sd, prepare par `tools/installer.py --dossier`)
contient switch/Milara/milara.nro et switch/Milara/data/.

Ce qui est envoye dans la version vX.Y.Z (pre-version) :
  - chaque fichier nouveau sous le nom f-<empreinte> (les fichiers deja envoyes
    dans une ancienne version sont repris de la-bas : ne supprime pas les
    anciennes versions, ou republie) ;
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
import shutil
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


def link_or_copy(source, dest):
    try:
        os.link(source, dest)
    except OSError:
        shutil.copyfile(source, dest)


def build_zip(path, files, hashes):
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as archive:
        for name, source in files.items():
            archive.write(source, name)
        # Meme liste que tools/installer.py : la Switch sait ce qui est deja la.
        archive.writestr(PREFIX + "manifest.json", json.dumps(hashes, indent=1))


def manifest(version, files, hashes, urls):
    return {
        "version": version,
        "date": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "fichiers": [
            {"chemin": name, "sha256": hashes[name], "taille": files[name].stat().st_size,
             "url": urls[hashes[name]]}
            for name in files
        ],
    }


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
        if path.stat().st_size >= 2 * 1024 ** 3:
            sys.exit(f"{name} depasse 2 Go : GitHub refuse les fichiers aussi gros.")
    print(f"Empreintes de {len(files)} fichiers...")
    hashes = {name: digest(path) for name, path in files.items()}
    by_hash = {}
    for name, sha in hashes.items():
        by_hash.setdefault(sha, files[name])
    total = sum(path.stat().st_size for path in files.values())

    if options.essai:
        out = options.essai
        out.mkdir(parents=True, exist_ok=True)
        for sha, path in by_hash.items():
            dest = out / f"f-{sha}"
            if not dest.exists():
                link_or_copy(path, dest)
        urls = {sha: f"{options.essai_url}/f-{sha}" for sha in by_hash}
        (out / LIST_NAME).write_text(json.dumps(manifest(version, files, hashes, urls), indent=1), encoding="utf-8")
        print(f"Essai pret dans {out} ({len(files)} fichiers, {total / 1e6:.1f} Mo).")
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

    # Fichiers deja sur GitHub (dans n'importe quelle version), entiers.
    known = {}
    for (t, name), (url, size) in assets.items():
        if name.startswith("f-") and len(name) == 66:
            sha = name[2:]
            if sha in by_hash and size == by_hash[sha].stat().st_size:
                known[sha] = url
    missing = [sha for sha in by_hash if sha not in known]
    size = sum(by_hash[sha].stat().st_size for sha in missing)
    print(f"{len(by_hash) - len(missing)} fichier(s) deja sur GitHub, {len(missing)} a envoyer ({size / 1e6:.1f} Mo).")

    with tempfile.TemporaryDirectory() as temp:
        temp = pathlib.Path(temp)
        batch = []
        for i, sha in enumerate(missing, 1):
            dest = temp / f"f-{sha}"
            link_or_copy(by_hash[sha], dest)
            batch.append(str(dest))
            if len(batch) == 10 or i == len(missing):
                print(f"  envoi {i}/{len(missing)}")
                gh("release", "upload", tag, *batch, "--repo", repo, "--clobber", capture=False)
                for path in batch:
                    os.remove(path)
                batch = []
        if not options.sans_zip:
            archive = temp / f"Milara-{version}-Switch.zip"
            print(f"Zip pour l'installation a la main : {archive.name}")
            build_zip(archive, files, hashes)
            gh("release", "upload", tag, str(archive), "--repo", repo, "--clobber", capture=False)

        assets = all_assets(repo)
        for (t, name), (url, _) in assets.items():
            if t == tag and name.startswith("f-") and name[2:] in by_hash:
                known[name[2:]] = url
        lost = [sha for sha in by_hash if sha not in known]
        if lost:
            sys.exit(f"{len(lost)} fichier(s) introuvables sur GitHub apres l'envoi. Relance la commande.")
        listing = temp / LIST_NAME
        listing.write_text(json.dumps(manifest(version, files, hashes, known), indent=1), encoding="utf-8")
        gh("release", "upload", tag, str(listing), "--repo", repo, "--clobber", capture=False)
    print(f"Publie : {tag}. Les Switch connectees l'installeront au prochain lancement de Milara.")


if __name__ == "__main__":
    main()
