#!/bin/bash
# Fabrique les personnages du jeu : assets/models/persos/*.prs. Usage : bash tools/persos.sh [nom...]
cd "$(dirname "$0")/.." || exit 1
B="${BLENDER:-/c/Program Files/Blender Foundation/Blender 4.5/blender.exe}"
TMP="${TMPDIR_PERSOS:-$LOCALAPPDATA/milara-persos}"
mkdir -p "$TMP"
names="${*:-luca sofia don enzo marco dante giulia}"
for p in $names; do
    for l in 0 1 2; do
        mkdir -p "$TMP/$p$l"
        JEU="$TMP" LEGER=$l PERSO=$p LUCA_TETE=B "$B" -b --factory-startup -P tools/make_perso.py -- "$TMP/$p$l" 2>&1 | grep -E "^JEU|Error|line " &
    done
    wait
done
"$B" -b --factory-startup -P tools/make_prs.py -- "$TMP" assets/models/persos $names 2>&1 | grep -E "^PRS|Error|line "
