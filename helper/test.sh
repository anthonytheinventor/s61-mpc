#!/bin/sh
# Test the helper on a PC (Linux or WSL with gcc, python3 and libasound2-dev). No MPC or keyboard needed.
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
gcc -O2 $flags -o "$out/sequences" test_sequences.c meters.c -lm && "$out/sequences" || code=1
gcc -O2 $flags -o "$out/meters" test_meters.c meters.c -lm && "$out/meters" || code=1
wait $levels || code=1
wait $effects || code=1
wait $instruments || code=1
# The USB access, with a simulated keyboard on Linux's virtual USB port. Needs root for that port.
if [ "$(id -u)" = 0 ] && modprobe vhci_hcd 2>/dev/null && modprobe usbhid 2>/dev/null; then
    gcc -O1 $flags $folders -o "$out/usb" test_usb.c usb.c display.c screens.c levels.c meters.c window.c wave.c sequences.c scale.c effects.c instruments.c notes.c library.c \
        -pthread -lasound -lm -ldl && python3 -I test_usb.py "$out/usb" || code=1
else
    echo "USB test skipped: it needs root and the vhci_hcd and usbhid kernel modules"
fi
# The scripts and the helper carry the same version.
if [ -f ../kompleteKontrolS61Controls.lua ]; then
    [ "$(sed -n 's/^#define VERSION "\(.*\)"/\1/p' version.h)" = "$(sed -n 's/^setup.version = "\([^"]*\)".*/\1/p' ../kompleteKontrolS61Controls.lua)" ] ||
        { echo "FAIL  the scripts and version.h have different versions"; code=1; }
fi
exit ${code:-0}
