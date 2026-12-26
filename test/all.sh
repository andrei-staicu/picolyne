#!/bin/sh
# All tests that a computer can do: every program against its .out, what is typed (talk.txt), the error messages.
#   all.sh PC_ROOT RUN.sh        PC_ROOT and RUN.sh come from ../../test/pc.sh, with cc, picolyne and the library in it
D=$(cd "$(dirname "$0")" && pwd); W="$1/root/p"; mkdir -p "$W"; cp "$D"/*.lyne "$D/talk.txt" "$W/"; bad=0; good=0; ulimit -f 200000; T=$(mktemp)
check() { if cmp -s "$T" "$1"; then good=$((good + 1)); else bad=$((bad + 1)); echo "DIFFERENT: $1"; diff "$T" "$1" | head -${LINES_:-6}; fi; }
for f in "$D"/*.out; do n=$(basename "$f" .out); timeout 30 "$2" -c "cd /root/p; picolyne $n.lyne" > "$T" 2>&1; check "$f"; done
timeout 30 "$2" -c "cd /root/p; picolyne < talk.txt" > "$T" 2>&1; check "$D/talk.want"
"$D/errors.sh" "$1" "$2" || bad=$((bad + 1)); rm "$T"; echo "$good good, $bad bad"; [ $bad = 0 ]
