#!/bin/bash
# Essaie la mise a jour sur Mac ou Linux, sans Switch : compile le vrai code de
# src/platform/Updater.cpp avec le curl du systeme, et le fait tourner contre
# faux_github.py dans plusieurs situations. Usage : tools/essai-maj/essai.sh [dossier de travail]
set -u
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
work="${1:-$root/build/essai-maj}"
json="$(find "$root/build" -path '*json-src/include' -type d 2>/dev/null | head -1)"
[ -n "$json" ] || { echo "nlohmann/json introuvable : compile d'abord le jeu une fois"; exit 1; }
rm -rf "$work" && mkdir -p "$work"
c++ -std=c++17 -O1 -Wall -Wextra -I"$root/src" -I"$json" "$root/src/platform/Updater.cpp" "$here/essai_maj.cpp" \
    -lcurl -lpthread -o "$work/essai_maj" || exit 1

port=8765
api="http://127.0.0.1:$port"
fails=0
server=""
serve() { stop; python3 -I "$here/faux_github.py" "$@" --port $port & server=$!; sleep 0.6; }
stop() { [ -n "$server" ] && kill "$server" 2>/dev/null && wait "$server" 2>/dev/null; server=""; }
trap stop EXIT
run() { "$work/essai_maj" "$work/sd/" "$api" "Nolek0/Milara" "${1:-cle_essai}" | tee "$work/sortie.txt" | grep ETAT; }
expect() { # etat attendu, message
    if grep -q "ETAT $1" "$work/sortie.txt"; then echo "  OK   $2"; else echo "  RATE $2"; fails=$((fails + 1)); fi
}
same() { # le dossier de la carte correspond au dossier publie
    if diff -rq -x manifest.json -x version.txt -x cle-github.txt -x maj-installee.txt "$1/switch/Milara" "$work/sd/switch/Milara" >/dev/null; then
        echo "  OK   $2"; else echo "  RATE $2"; diff -rq -x manifest.json -x version.txt -x maj-installee.txt "$1/switch/Milara" "$work/sd/switch/Milara" | head; fails=$((fails + 1)); fi
}
publish() { python3 -I "$root/tools/publier.py" "$1" --dossier "$2" --essai "$3" --essai-url "$api/assets" >/dev/null || exit 1; }

# Version A : le .nro et les donnees du depot. Version B : un fichier change, un retire, un ajoute.
a="$work/version-a"; b="$work/version-b"
mkdir -p "$a/switch/Milara" && cp -R "$root/assets" "$a/switch/Milara/data"
head -c 3000000 /dev/urandom > "$a/switch/Milara/milara.nro"
cp -R "$a" "$b"
head -c 3000000 /dev/urandom > "$b/switch/Milara/milara.nro"
echo '{"change": true}' > "$b/switch/Milara/data/config/nouveau.json"
rm "$b/switch/Milara/data/config/settings.json"
# Une seule version servie a la fois, dans le meme dossier : la 0.11.2 reprend les paquets de la 0.11.1.
pub="$work/pub"
publish 0.11.1 "$a" "$pub"

echo "1. Carte vide : tout est installe"
serve "$pub"; run; expect Ready "installation complete"; same "$a" "fichiers identiques"
cp -R "$work/sd" "$work/sd-a"
echo "2. Deuxieme lancement : rien a faire"
run; expect UpToDate "deja a jour"
echo "3. Mauvaise cle : message clair, rien ne bouge"
run mauvaise; expect Failed "cle refusee"; grep -q "expir" "$work/sortie.txt" && echo "  OK   message d'expiration" || { echo "  RATE message"; fails=$((fails + 1)); }
echo "4. Nouvelle version : seulement ce qui a change"
publish 0.11.2 "$b" "$pub"
packs=$(ls "$pub" | grep -c '^p-')
[ "$packs" = 2 ] && echo "  OK   un seul paquet nouveau (2 en tout)" || { echo "  RATE $packs paquets"; fails=$((fails + 1)); }
serve "$pub"; run; expect Ready "mise a jour"; same "$b" "fichiers identiques, ancien fichier retire"
grep -q "fichiers=2/2" "$work/sortie.txt" && echo "  OK   2 fichiers telecharges" || { echo "  RATE nombre de fichiers"; fails=$((fails + 1)); }
echo "5. Connexion coupee en plein paquet : reprise ou on en etait"
rm -rf "$work/sd"; serve "$pub" --coupe 1000000; run; expect Ready "installation malgre les coupures"; same "$b" "fichiers identiques"
octets=$(curl -s "$api/stats" | python3 -c 'import json,sys; print(json.load(sys.stdin)["octets"])')
total=$(du -sk "$b/switch/Milara" | cut -f1)
[ "$octets" -lt $(( (total + 1200) * 1024 )) ] && echo "  OK   reprise sans tout retelecharger ($octets octets)" || { echo "  RATE reprise ($octets octets)"; fails=$((fails + 1)); }
echo "6. Serveur qui ignore les plages : marche quand meme"
rm -rf "$work/sd"; serve "$pub" --sans-plage; run; expect Ready "installation"; same "$b" "fichiers identiques"
echo "7. Paquet abime sur le serveur : refuse, l'ancienne version reste"
rm -rf "$work/sd"; cp -R "$work/sd-a" "$work/sd"; serve "$pub" --abime; run; expect Failed "fichier abime refuse"; same "$a" "ancienne version intacte"
echo "8. Installation a la main sans manifest.json : tout est retelecharge, par securite"
rm -rf "$work/sd"; mkdir -p "$work/sd"; cp -R "$b/switch" "$work/sd/"; serve "$pub"; run; expect Ready "reinstalle"; same "$b" "fichiers identiques"
[ -f "$work/sd/switch/Milara/manifest.json" ] && echo "  OK   manifest.json ecrit" || { echo "  RATE manifest.json"; fails=$((fails + 1)); }

echo "9. Copie interrompue : la liste annonce des fichiers absents de la carte"
rm "$work/sd/switch/Milara/data/fonts/Inter-SemiBold.ttf" "$work/sd/switch/Milara/data/config/gameplay.json"
rm "$work/sd/switch/Milara/maj-installee.txt"
run; expect Ready "fichiers manquants retrouves"; same "$b" "fichiers identiques"
grep -q "fichiers=2/2" "$work/sortie.txt" && echo "  OK   seulement les 2 manquants" || { echo "  RATE nombre de fichiers"; fails=$((fails + 1)); }

echo; [ $fails = 0 ] && echo "Tout est bon." || echo "$fails essai(s) rate(s)."
exit $fails
