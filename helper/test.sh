#!/bin/sh
# Test the helper on a PC (Linux or WSL with gcc and libasound2-dev). No MPC or keyboard needed.
cd "$(dirname "$0")" || exit 1
out="$(mktemp -d)"
trap 'rm -r "$out"' EXIT
flags="-Wall -Wextra -Wno-unused-function -fsanitize=address,undefined"
folders="-DEFFECTS_FOLDER=\"fx\" -DEFFECTS_ROOT=\"root\""
(gcc -O2 $flags -o "$out/screens" test_screens.c -lm && "$out/screens") &
(gcc -O1 $flags -o "$out/helper" test_helper.c effects.c instruments.c notes.c library.c -ldl -lm -lasound -lpthread && "$out/helper" 2>/dev/null) || code=1
wait $! || code=1
(gcc -O2 $flags -o "$out/levels" test_levels.c sequences.c -lm -lpthread && "$out/levels") &
levels=$!
(gcc -O1 $flags $folders -o "$out/effects" test_effects.c instruments.c notes.c -ldl -lpthread && "$out/effects") &
effects=$!
(gcc -O1 $flags $folders -o "$out/instruments" test_instruments.c -ldl && "$out/instruments") &
instruments=$!
gcc -O2 $flags -o "$out/sequences" test_sequences.c && "$out/sequences" || code=1
gcc -O2 $flags -o "$out/meters" test_meters.c meters.c -lm && "$out/meters" || code=1
wait $levels || code=1
wait $effects || code=1
wait $instruments || code=1
exit ${code:-0}
