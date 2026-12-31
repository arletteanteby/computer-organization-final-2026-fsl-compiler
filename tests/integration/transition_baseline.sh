#!/bin/sh
# Compare explicitly supplied baseline and candidate compiler binaries.
set -eu
if test "$#" -ne 2; then echo 'usage: transition_baseline.sh baseline-fslc candidate-fslc' >&2; exit 2; fi
baseline=$1 candidate=$2
: "${FSM_BIN:=../fsm/fsm}"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
for name in desert shofar maasrot; do
    mkdir "$tmp/$name"; cp "examples/$name.fsl" "$tmp/$name/input.fsl"
    for mode in default minimized; do
        if test "$mode" = minimized; then set -- --minimize; else set --; fi
        for trace in trace trace-source; do
            "$baseline" "$@" --pretty --highlight "--$trace" "$tmp/$name/input.fsl" > "$tmp/base.out" 2> "$tmp/base.err"
            for ext in fsm inputs map dot pretty.dot highlight.dot; do cp "$tmp/$name/$name.$ext" "$tmp/$name/base.$ext"; done
            "$FSM_BIN" "$tmp/$name/$name.fsm" "$tmp/$name/$name.inputs" > "$tmp/base.sim"
            "$candidate" "$@" --pretty --highlight "--$trace" "$tmp/$name/input.fsl" > "$tmp/new.out" 2> "$tmp/new.err"
            cmp "$tmp/base.out" "$tmp/new.out"; cmp "$tmp/base.err" "$tmp/new.err"
            for ext in fsm inputs map dot pretty.dot highlight.dot; do cmp "$tmp/$name/base.$ext" "$tmp/$name/$name.$ext"; done
            "$FSM_BIN" "$tmp/$name/$name.fsm" "$tmp/$name/$name.inputs" > "$tmp/new.sim"
            cmp "$tmp/base.sim" "$tmp/new.sim"
        done
    done
done
cat > "$tmp/verify.fsl" <<'FSL'
machine compare
reg x : 0..3 = 0
match hit /ac/
on a { x++ }
on c { x += 2 }
run repeat 2 { "acz" }
verify reachable hit
verify always x <= 3
FSL
for trace in trace trace-source; do
    "$baseline" --pretty --highlight "--$trace" "$tmp/verify.fsl" > "$tmp/base.out" 2> "$tmp/base.err"
    for ext in fsm inputs map dot pretty.dot highlight.dot; do cp "$tmp/compare.$ext" "$tmp/base.$ext"; done
    "$candidate" --pretty --highlight "--$trace" "$tmp/verify.fsl" > "$tmp/new.out" 2> "$tmp/new.err"
    cmp "$tmp/base.out" "$tmp/new.out"; cmp "$tmp/base.err" "$tmp/new.err"
    for ext in fsm inputs map dot pretty.dot highlight.dot; do cmp "$tmp/base.$ext" "$tmp/compare.$ext"; done
done
cat >> "$tmp/verify.fsl" <<'FSL'
verify always !hit
FSL
if "$baseline" --trace-source --pretty --highlight "$tmp/verify.fsl" > "$tmp/base.out" 2> "$tmp/base.err"; then exit 1; fi
if "$candidate" --trace-source --pretty --highlight "$tmp/verify.fsl" > "$tmp/new.out" 2> "$tmp/new.err"; then exit 1; fi
cmp "$tmp/base.out" "$tmp/new.out"; cmp "$tmp/base.err" "$tmp/new.err"
grep -F 'Counterexample input: "ac"' "$tmp/new.err" >/dev/null
for ext in fsm inputs map dot pretty.dot highlight.dot; do cmp "$tmp/base.$ext" "$tmp/compare.$ext"; done
printf '%s\n' 'PASS: transition lookup baseline and simulator comparison'
