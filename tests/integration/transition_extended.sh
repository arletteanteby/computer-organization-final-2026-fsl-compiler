#!/bin/sh
# Compare extended builds without using the 100-transition simulator.
set -eu
if test "$#" -ne 2; then echo 'usage: transition_extended.sh baseline-fslc candidate-fslc' >&2; exit 2; fi
baseline=$1 candidate=$2
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cat > "$tmp/source.fsl" <<'FSL'
machine extended
reg x : 0..199 = 0
on a { x++ }
run repeat 2 { "acz" }
assert final x == 2
verify reachable x == 199
verify always x < 200
FSL
"$baseline" --pretty --highlight --trace-source "$tmp/source.fsl" > "$tmp/base.out" 2> "$tmp/base.err"
for ext in fsm inputs map dot pretty.dot highlight.dot; do cp "$tmp/extended.$ext" "$tmp/base.$ext"; done
"$candidate" --pretty --highlight --trace-source "$tmp/source.fsl" > "$tmp/new.out" 2> "$tmp/new.err"
cmp "$tmp/base.out" "$tmp/new.out"; cmp "$tmp/base.err" "$tmp/new.err"
for ext in fsm inputs map dot pretty.dot highlight.dot; do cmp "$tmp/base.$ext" "$tmp/extended.$ext"; done
awk -F '[:>]' 'BEGIN {a="acz"} {if ($1 != int((NR-1)/3) || $2 != substr(a,(NR-1)%3+1,1)) exit 1} END {if (NR != 600) exit 1}' "$tmp/extended.fsm"
grep -Fx '  x = 2' "$tmp/new.err" >/dev/null
grep -F 'REACHABLE: PASS' "$tmp/new.err" >/dev/null
printf '%s\n' 'PASS: extended transition lookup output and trace comparison'
