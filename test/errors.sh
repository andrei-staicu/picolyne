#!/bin/sh
# What the compiler says about broken programs: each piece of errors.txt against errors.want.  errors.sh PC_ROOT RUN.sh
D=$(cd "$(dirname "$0")" && pwd); W="$1/root/errors"; mkdir -p "$W"; rm -f "$W"/e*.lyne
awk -v d="$W" 'BEGIN { f = sprintf("%s/e%02d.lyne", d, n) } /^---$/ { close(f); f = sprintf("%s/e%02d.lyne", d, ++n); next } { print > f }' "$D/errors.txt"
"$2" -c 'cd /root/errors; for i in e*.lyne; do timeout 3 picolyne $i 2>&1; done' > "$W/got"
[ "$3" = new ] && cp "$W/got" "$D/errors.want"; diff "$W/got" "$D/errors.want" && echo "error messages: all the same"
