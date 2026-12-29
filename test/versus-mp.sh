#!/bin/sh
# The eleven jobs of versus.lyne in MicroPython, on the simulated board.  versus-mp.sh FIRMWARE.uf2 [native]   (see speed.sh)
D=$(cd "$(dirname "$0")" && pwd); E=$(cd "${RP2350JS:-$D/../../../src/rp2350js}" && pwd); T=$(mktemp -d); K=cat; [ "$2" != native ] || K='sed s/^def/@micropython.native\ndef/'
sed "s#@EMU@#$E/dist/cjs#" "$D/speed.ts" > "$T/speed_t.ts"
{ printf 'import time\nimport micropython\nmicros = time.ticks_us\n'
  sed 's/list(8192, 1)/[1] * 8192/; s/list(256, 0)/[0] * 256/; s/^def show.*/def show(name, us, r): print("%-8s %7d %s" % (name, us, r))/; s/^t = micros()$/t = micros()/; s/^f = /print("=== jobs")\nf = /' "$D/versus.lyne" | $K; } > "$T/s.py"
"$E/node_modules/.bin/esbuild" "$T/speed_t.ts" --format=cjs --platform=node --log-level=error --outdir="$T" --out-extension:.js=.cjs && node "$T/speed_t.cjs" "$1" "$T/s.py"; r=$?; rm "$T"/*; rmdir "$T"; exit $r
