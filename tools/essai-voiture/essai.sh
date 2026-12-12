#!/bin/sh
# Essai de la voiture Jolt sur Mac, sans image. Il faut avoir compile une fois la version Switch (sources de Jolt).
set -e
ici=$(cd "$(dirname "$0")" && pwd)
cmake -S "$ici" -B "$ici/build" -G Ninja >/dev/null
cmake --build "$ici/build" >/dev/null
"$ici/build/essai_voiture"
