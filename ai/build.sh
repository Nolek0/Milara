#!/bin/sh
# Milara — compile le module IA sans CMake (utile sur le Mac, qui n'a pas CMake).
# Usage : ai/build.sh            compile
#         ai/build.sh test [noms] compile puis lance les tests
# La tour et la Switch utilisent ai/CMakeLists.txt (mêmes fichiers).
set -e
cd "$(dirname "$0")"
AI="$(pwd)"
ROOT="$(cd .. && pwd)"
OUT="$AI/build-mac"
mkdir -p "$OUT/obj" "$AI/out"
CXX="${CXX:-c++}"
# Mêmes règles que sur Switch : C++17, sans exceptions ni RTTI, avertissements stricts.
FLAGS="-std=c++17 -O2 -g -fno-exceptions -fno-rtti -Wall -Wextra -Wshadow -Wno-unused-parameter -I$AI/include -I$AI/tools"

LIB=$(ls src/*.cpp)
SHARED="tools/canvas.cpp tools/city_map.cpp tools/demo_world.cpp $(ls tools/sim_*.cpp 2>/dev/null || true)"
TESTS=$(ls tests/*.cpp)
DEMO="tools/ai_demo.cpp $(ls tools/demo_step*.cpp 2>/dev/null || true)"
GRAPH="tools/ai_graph.cpp"

NEWEST_H=$(ls -t include/milara_ai/*.h tools/*.h src/*.h 2>/dev/null | head -1)
obj() { echo "$OUT/obj/$(echo "$1" | tr '/' '_').o"; }
pids=""
for s in $LIB $SHARED $TESTS $DEMO $GRAPH; do
  [ -f "$s" ] || continue
  o=$(obj "$s")
  if [ ! -f "$o" ] || [ "$s" -nt "$o" ] || [ "$NEWEST_H" -nt "$o" ]; then
    echo "  compile $s"
    $CXX $FLAGS -c "$s" -o "$o" &
    pids="$pids $!"
  fi
done
fail=0
for p in $pids; do wait "$p" || fail=1; done
[ "$fail" = 0 ] || { echo "ECHEC de compilation"; exit 1; }

objs() { for s in "$@"; do [ -f "$s" ] && obj "$s"; done; }
LIBO=$(objs $LIB)
SHAREDO=$(objs $SHARED)
$CXX -o "$OUT/ai_tests" $(objs $TESTS) $SHAREDO $LIBO
$CXX -o "$OUT/ai_demo" $(objs $DEMO) $SHAREDO $LIBO
[ -f "$GRAPH" ] && $CXX -o "$OUT/ai_graph" $(objs $GRAPH) $SHAREDO $LIBO
echo "compilation OK"

if [ "$1" = "test" ]; then
  shift
  cd "$ROOT"
  "$OUT/ai_tests" --root "$ROOT" --out "$AI/out" "$@"
fi
