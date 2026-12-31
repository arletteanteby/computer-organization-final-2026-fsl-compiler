#!/bin/sh
set -eu
: "${FSLC_BIN:=./fslc}"
: "${FSM_BIN:=../fsm/fsm}"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cat > "$tmp/input.fsl" <<'FSL'
machine sparse
reg x : 0..1 = 0
on a { x++ }
on c { x++ }
run repeat 2 { "ac" repeat 1 { "z" } }
assert final x == 0
verify reachable x == 1
FSL
"$FSLC_BIN" --trace --pretty --highlight "$tmp/input.fsl" 2> "$tmp/ordinary.trace"
for ext in fsm inputs map dot pretty.dot highlight.dot; do cp "$tmp/sparse.$ext" "$tmp/base.$ext"; done
"$FSM_BIN" "$tmp/sparse.fsm" "$tmp/sparse.inputs" > "$tmp/simulator"
sed -n "s/^Step [0-9][0-9]* | '\\([a-z]\\)'.* | State \\([0-9][0-9]*\\) -> \\([0-9][0-9]*\\)$/\\2:\\1>\\3/p" "$tmp/ordinary.trace" > "$tmp/traced"
sed -n 's/.*input \([a-z]\) transitions FSM from state \([0-9][0-9]*\) to state \([0-9][0-9]*\).*/\2:\1>\3/p' "$tmp/simulator" > "$tmp/simulated"
cmp "$tmp/traced" "$tmp/simulated"
test "$(wc -l < "$tmp/traced" | tr -d ' ')" -eq 6
grep -F 'a x2' "$tmp/sparse.highlight.dot" >/dev/null
grep -F 'c x2' "$tmp/sparse.highlight.dot" >/dev/null
grep -F 'z x2' "$tmp/sparse.highlight.dot" >/dev/null
"$FSLC_BIN" --trace-source --pretty --highlight "$tmp/input.fsl" 2> "$tmp/source.trace"
for ext in fsm inputs map dot pretty.dot highlight.dot; do cmp "$tmp/base.$ext" "$tmp/sparse.$ext"; done
grep -F "No handler for 'z'" "$tmp/source.trace" >/dev/null
grep -F 'REACHABLE: PASS' "$tmp/source.trace" >/dev/null
cat > "$tmp/full.fsl" <<'FSL'
machine full
match seen /.*/
run "az"
assert final seen
FSL
"$FSLC_BIN" --trace-source --highlight "$tmp/full.fsl" 2> "$tmp/full.trace"
grep -F "Step 1 | 'a'" "$tmp/full.trace" >/dev/null
grep -F "Step 2 | 'z'" "$tmp/full.trace" >/dev/null
grep -F "No handler for 'a'" "$tmp/full.trace" >/dev/null
printf '%s\n' 'PASS: direct transition lookup integration tests'
