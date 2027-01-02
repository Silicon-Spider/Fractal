#!/usr/bin/env bash
# tools/pgo.sh - a profile-guided build of Fractal (the CMake option FRACTAL_PGO), from nothing to checked programs.
#
#   tools/pgo.sh FOLDER [TARGET ...]                                      (targets: default all)
#   CMAKE_ARGS=-DFRACTAL_O3=ON tools/pgo.sh FOLDER [TARGET ...]           (the same at -O3, the fastest build measured)
#
# 1. Builds fractal-selfplay in FOLDER so that it counts branches and calls.
# 2. Trains it: self-play games from random openings and from positions of human games, every search limited in nodes, on a
#    seed of their own (20270101), so that they are not the recorded games that timings use.
# 3. Builds the targets again in the same folder with those counts, and fractal-selfplay with them.
# 4. Plays the training games again. Every game's line must be the same: a build is not to change a search. Two games of each
#    range are played with a test net too (fractal-net test 1), by both builds, outside the counts: the starting net's weights
#    for relations are all 0, and with it a wrong sum of them hardly shows (a known fault changed 1 game in 32; with the test
#    net, 7 in 8).
# 5. On Windows, looks for the compiler's fault with thread_local variables (tools/check_tls.py).
#
# From the environment: TRAIN, the ranges of games (default "16..23 400..407 800..815"; 800 to 999 start from human games and
# need the records in build/t0db, written by data/t0database/to_5dpgn.py); CMAKE_ARGS, more options for CMake, quoted as in a
# shell; JOBS (default 8); PYTHON (default python3). What the engine reads from the environment (FRACTAL_SIMD, REUSE) holds in
# training too: train with what will be used.
#
# The counts belong to the sources they were made from: after a change to the code run this again (g++ stops at a function
# whose shape has changed). Two runs play the same games, but some counts differ a little (what depends on where memory lies),
# so two builds need not be the same to the byte. A build for timing should be compared with the plain build on positions of
# its own, as any other change.
set -euo pipefail
[ $# -ge 1 ] || { awk 'NR > 1 { if (!/^#/) exit; sub(/^# ?/, ""); print }' "$0"; exit 2; }
root=$(cd "$(dirname "$0")/.." && pwd)
[ "$(uname -o 2>/dev/null)" = Msys ] && root=$(cygpath -m "$root")
native() { if [ "$(uname -o 2>/dev/null)" = Msys ]; then cygpath -m "$1"; else echo "$1"; fi; }
build=$1
shift
targets=("$@")
[ ${#targets[@]} -gt 0 ] || targets=(all)
jobs=${JOBS:-8}
python=${PYTHON:-python3}
read -r -a ranges <<< "${TRAIN:-16..23 400..407 800..815}"
eval "more=(${CMAKE_ARGS:-})"
# (Step 5's interpreter, tried before the minutes of building: on Windows python3 may be a stub that only names the Store.)
if [ "$(uname -o 2>/dev/null)" = Msys ]; then
  "$python" -c "" > /dev/null 2>&1 || { echo "pgo: $python does not run; name a Python 3 in PYTHON"; exit 2; }
fi

play() {  # play FILE [OPTION ...]: the games of `playing`, one line a game in FILE, without the milliseconds it took
  : > "$1"
  local r
  for r in "${playing[@]}"; do
    # (Status 1: a game was left undecided. The lines are compared all the same.)
    (cd "$root" && "$program" --seed 20270101 --games "$r" --records build/t0db "${@:2}") > "$1.out" || [ $? -eq 1 ]
    grep '^data ' "$1.out" | sed 's/ ms=[0-9]*//' >> "$1"
  done
  rm "$1.out"
}
play_all() {  # play_all NAME: the training games in pgo-NAME.txt, then the few with the test net in pgo-NAME-net.txt
  playing=("${ranges[@]}")
  play "$build/pgo-$1.txt"
  playing=()
  local r
  for r in "${ranges[@]}"; do playing+=("${r%%..*}..$((${r##*..} > ${r%%..*} ? ${r%%..*} + 1 : ${r%%..*}))"); done
  (
    export GCOV_PREFIX=$build/pgo-aside  # the counting build writes what it counts here, and it is thrown away
    "$build/fractal-net" test 1 "$build/pgo-test.net" > /dev/null
    play "$build/pgo-$1-net.txt" --evalfile "$(native "$build/pgo-test.net")"
  )
  rm -rf "$build/pgo-aside" "$build/pgo-test.net"
}

cmake -S "$root" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release "${more[@]}" -DFRACTAL_PGO=generate
build=$(cd "$build" && pwd)
find "$build" -name '*.gcda' -delete
cmake --build "$build" -j "$jobs" --target fractal-selfplay fractal-net
program=$build/fractal-selfplay
play_all trained
echo "pgo: trained on $(wc -l < "$build/pgo-trained.txt") games"
# (Without counts step 3 would give a plain build and say nothing of it: -Wno-missing-profile.)
[ -n "$(find "$build" -name 'evaluator.cpp*.gcda')" ] || { echo "pgo: the training left no counts in $build"; exit 1; }

cmake -S "$root" -B "$build" -DFRACTAL_PGO=use
cmake --build "$build" -j "$jobs" --target fractal-selfplay fractal-net "${targets[@]}"
play_all checked
for kind in "" -net; do
  cmp "$build/pgo-trained$kind.txt" "$build/pgo-checked$kind.txt" || { echo "pgo: the games differ from the counting build's"; exit 1; }
done
echo "pgo: every game the same"
if compgen -G "$build/*.exe" > /dev/null; then
  "$python" "$root/tools/check_tls.py" "$build"/*.exe
fi
