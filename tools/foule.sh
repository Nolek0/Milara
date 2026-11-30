#!/bin/bash
# Fabrique les passants : assets/models/persos/passant_*.prs. Chacun a son visage (FOULE), sa tenue et sa couleur de cheveux.
cd "$(dirname "$0")/.." || exit 1
B="${BLENDER:-/c/Program Files/Blender Foundation/Blender 4.5/blender.exe}"
TMP="$LOCALAPPDATA/milara-persos"
one() { # nom perso tete tenue graine cheveux
    for l in 0 1 2; do
        mkdir -p "$TMP/$1$l"
        FOULE=$5 NOM=$1 JEU="$TMP" LEGER=$l PERSO=$2 LUCA_TETE=$3 TENUE=$4 CHEVEUX="$6" "$B" -b --factory-startup -P tools/make_perso.py -- "$TMP/$1$l" 2>&1 | grep -E "^JEU|Error|line |ABSENT"
    done
}
one passant_h1 luca A passant_1 11 "(2.2,1.9,1.6)" & one passant_h2 luca D passant_2 12 "(1,1,1)" & wait
one passant_h3 luca C passant_3 13 "(3.6,2.7,1.7)" & one passant_h4 luca D passant_4 14 "(1.4,1.2,1.1)" & wait
one passant_f1 sofia B passante_1 15 "(1,1,1)" & one passant_f2 giulia B passante_2 16 "(1,1,1)" & wait
"$B" -b --factory-startup -P tools/make_prs.py -- "$TMP" assets/models/persos passant_h1 passant_h2 passant_h3 passant_h4 passant_f1 passant_f2 2>&1 | grep -E "^PRS|Error|line "
