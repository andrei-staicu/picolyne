#!/bin/sh
# The jobs of speed.lyne in MicroPython, on the same simulated board.  speed.sh FIRMWARE.uf2 [native]
# FIRMWARE.uf2: MicroPython for RPI_PICO2, built from its sources (make -C ports/rp2 BOARD=RPI_PICO2).
# native: each function is compiled to machine code by MicroPython (@micropython.native).
D=$(cd "$(dirname "$0")" && pwd); E=$(cd "${RP2350JS:-$D/../../../src/rp2350js}" && pwd); T=$(mktemp -d)
sed "s#@EMU@#$E/dist/cjs#" "$D/speed.ts" > "$T/speed_t.ts"
{ printf 'import time\nimport micropython\nmicros = time.ticks_us\n'; if [ "$2" = native ]; then sed 's/^def /@micropython.native\ndef /' "$D/speed.lyne"; else cat "$D/speed.lyne"; fi; echo 'print("=== done")'; } | sed 's/print("=== done")//' > "$T/s.py"
"$E/node_modules/.bin/esbuild" "$T/speed_t.ts" --format=cjs --platform=node --log-level=error --outdir="$T" --out-extension:.js=.cjs && node "$T/speed_t.cjs" "$1" "$T/s.py"; r=$?; rm "$T"/*; rmdir "$T"; exit $r
