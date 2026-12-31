#!/bin/sh
set -eu
: "${FSLC_BIN:=./fslc}"
: "${FSLC_FAULT_BIN:=./build/test/fslc_fault}"
: "${FSM_DIR:=../fsm}"
: "${FSM_BIN:=$FSM_DIR/fsm}"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
fail() { echo "source trace: $*" >&2; exit 1; }
cat > "$tmp/source.fsl" <<'FSL'
machine steps
# @input a Advance
reg x : 0..2 = 0
reg flag : bool = false
reg color : {RED, BLUE} = RED
match seen /ab/
on a { x++; x += 2; x *= 1; flag = true; color = BLUE; x = x }
on b { if seen { if false && 1 / x > 0 { x = 1 / x } else { x-- } } }
run "a" repeat 1 { "b" }
assert final flag
verify reachable seen
verify always x >= 0
FSL
"$FSLC_BIN" "$tmp/source.fsl"
for ext in fsm inputs map dot; do cp "$tmp/steps.$ext" "$tmp/baseline.$ext"; done
"$FSLC_BIN" --trace-source "$tmp/source.fsl" 2> "$tmp/source.trace"
for ext in fsm inputs map dot; do cmp "$tmp/steps.$ext" "$tmp/baseline.$ext"; done
grep -F "Step 1 | 'a' (Advance)" "$tmp/source.trace" >/dev/null
grep -F 'Line 7 | x++' "$tmp/source.trace" >/dev/null
grep -F 'Line 7 | x += 2' "$tmp/source.trace" >/dev/null
grep -F 'Line 7 | x *= 1' "$tmp/source.trace" >/dev/null
grep -F 'Wrapped within range 0..2' "$tmp/source.trace" >/dev/null
grep -F 'flag: false -> true' "$tmp/source.trace" >/dev/null
grep -F 'color: RED -> BLUE' "$tmp/source.trace" >/dev/null
grep -F 'x: 0 -> 0' "$tmp/source.trace" >/dev/null
grep -F 'seen: false -> true (matcher progress changed)' "$tmp/source.trace" >/dev/null
grep -F 'Line 8 | if seen' "$tmp/source.trace" >/dev/null
grep -F 'Line 8 | if false && 1 / x > 0' "$tmp/source.trace" >/dev/null
grep -F 'Branch: else' "$tmp/source.trace" >/dev/null
grep -F 'Line 8 | x--' "$tmp/source.trace" >/dev/null
if grep -F 'Line 8 | x = 1 / x' "$tmp/source.trace" >/dev/null; then fail 'skipped assignment traced'; fi
grep -F 'Assertion line 10 | assert final flag' "$tmp/source.trace" >/dev/null
grep -F 'REACHABLE: PASS' "$tmp/source.trace" >/dev/null
grep -F 'ALWAYS: PASS' "$tmp/source.trace" >/dev/null
test "$(grep -c '^Step ' "$tmp/source.trace")" = 2 || fail 'extra replay steps'
"$FSLC_BIN" --trace --trace-source "$tmp/source.fsl" 2> "$tmp/both.trace"
cmp "$tmp/source.trace" "$tmp/both.trace"
"$FSLC_BIN" --trace "$tmp/source.fsl" 2> "$tmp/trace-only"
if grep -F 'Line 7 | x++' "$tmp/trace-only" >/dev/null; then fail 'ordinary trace changed'; fi
# Each subset of the optional switches preserves the four required files.
for mask in 0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do
    set --
    test $((mask & 1)) -eq 0 || set -- "$@" --trace
    test $((mask & 2)) -eq 0 || set -- "$@" --pretty
    test $((mask & 4)) -eq 0 || set -- "$@" --highlight
    test $((mask & 8)) -eq 0 || set -- "$@" --minimize
    "$FSLC_BIN" "$@" "$tmp/source.fsl" 2> "$tmp/base.trace"
    for ext in fsm inputs map dot; do cp "$tmp/steps.$ext" "$tmp/base.$ext"; done
    if test $((mask & 2)) -ne 0; then cp "$tmp/steps.pretty.dot" "$tmp/base.pretty.dot"; fi
    if test $((mask & 4)) -ne 0; then cp "$tmp/steps.highlight.dot" "$tmp/base.highlight.dot"; fi
    "$FSLC_BIN" "$@" --trace-source "$tmp/source.fsl" 2> "$tmp/flags.trace"
    for ext in fsm inputs map dot; do cmp "$tmp/steps.$ext" "$tmp/base.$ext"; done
    if test $((mask & 2)) -ne 0; then cmp "$tmp/steps.pretty.dot" "$tmp/base.pretty.dot"; fi
    if test $((mask & 4)) -ne 0; then cmp "$tmp/steps.highlight.dot" "$tmp/base.highlight.dot"; fi
    "$FSLC_BIN" --trace-source "$@" "$tmp/source.fsl" 2> "$tmp/order.trace"
    cmp "$tmp/flags.trace" "$tmp/order.trace"
done
# A no-handler transition and an executing self-loop are distinct.
cat > "$tmp/loops.fsl" <<'FSL'
machine loops
reg x : 0..1 = 0
on a { if false { x = 1 }; x = 1; x = 0 }
run "ba"
FSL
"$FSLC_BIN" --trace-source "$tmp/loops.fsl" 2> "$tmp/loops.trace"
grep -F "No handler for 'b'" "$tmp/loops.trace" >/dev/null
grep -F 'Branch: none' "$tmp/loops.trace" >/dev/null
grep -F 'Line 3 | x = 1' "$tmp/loops.trace" >/dev/null
grep -F 'Line 3 | x = 0' "$tmp/loops.trace" >/dev/null
grep -F '(self-loop)' "$tmp/loops.trace" >/dev/null
# Compensating assignments are visible only in the statement-level trace.
cat > "$tmp/cycle.fsl" <<'FSL'
machine cycle
reg x : 0..1 = 0
on a { x++; x-- }
run "a"
assert final x == 0
FSL
"$FSLC_BIN" --trace "$tmp/cycle.fsl" 2> "$tmp/cycle.ordinary"
"$FSLC_BIN" --trace-source "$tmp/cycle.fsl" 2> "$tmp/cycle.source"
grep -Fx '  Self-loop; no net register changes' "$tmp/cycle.ordinary" >/dev/null
grep -F 'Line 3 | x++' "$tmp/cycle.source" >/dev/null
grep -Fx '      x: 0 -> 1' "$tmp/cycle.source" >/dev/null
grep -F 'Line 3 | x--' "$tmp/cycle.source" >/dev/null
grep -Fx '      x: 1 -> 0' "$tmp/cycle.source" >/dev/null
sed -n '/^Final state:/,/^  x = /p' "$tmp/cycle.ordinary" > "$tmp/cycle.ordinary.final"
sed -n '/^Final state:/,/^  x = /p' "$tmp/cycle.source" > "$tmp/cycle.source.final"
printf 'Final state: 0\n  x = 0\n' > "$tmp/cycle.expected"
cmp "$tmp/cycle.expected" "$tmp/cycle.ordinary.final"
cmp "$tmp/cycle.ordinary.final" "$tmp/cycle.source.final"

# Hidden matcher progress can change the state while compensating assignments
# leave visible values unchanged; ordinary output still describes net values.
cat > "$tmp/hidden-cycle.fsl" <<'FSL'
machine hidden_cycle
reg x : 0..1 = 0
match seen /ab/
on a { x++; x-- }
run "a"
FSL
"$FSLC_BIN" --trace "$tmp/hidden-cycle.fsl" 2> "$tmp/hidden-cycle.ordinary"
"$FSLC_BIN" --trace-source "$tmp/hidden-cycle.fsl" 2> "$tmp/hidden-cycle.source"
grep -Fx '  No net visible register changes' "$tmp/hidden-cycle.ordinary" >/dev/null
grep -Fx '  Hidden matcher progress changed: seen' "$tmp/hidden-cycle.ordinary" >/dev/null
grep -F 'seen: false -> false (matcher progress changed)' "$tmp/hidden-cycle.source" >/dev/null
grep -Fx '      x: 0 -> 1' "$tmp/hidden-cycle.source" >/dev/null
grep -Fx '      x: 1 -> 0' "$tmp/hidden-cycle.source" >/dev/null
sed -n '/^Final state:/,/^  seen = /p' "$tmp/hidden-cycle.ordinary" > "$tmp/hidden-cycle.ordinary.final"
sed -n '/^Final state:/,/^  seen = /p' "$tmp/hidden-cycle.source" > "$tmp/hidden-cycle.source.final"
cmp "$tmp/hidden-cycle.ordinary.final" "$tmp/hidden-cycle.source.final"

# Original multiline text and CRLF survive semantic normalization.
printf 'machine multi\r\nreg x : 0..3 = 0\r\non a { x += (1 +\r\n  2); x-- }\r\nrun "a"\r\n' > "$tmp/multi.fsl"
"$FSLC_BIN" --trace-source "$tmp/multi.fsl" 2> "$tmp/multi.trace"
grep -F 'Line 3 | x += (1 +' "$tmp/multi.trace" >/dev/null
grep -F '2)' "$tmp/multi.trace" >/dev/null
grep -F 'Line 4 | x--' "$tmp/multi.trace" >/dev/null
printf 'machine empty\nrun ""\nassert final true\n' > "$tmp/empty.fsl"
"$FSLC_BIN" --trace-source "$tmp/empty.fsl" 2> "$tmp/empty.trace"
grep -Fx 'Inputs: 0' "$tmp/empty.trace" >/dev/null
printf 'machine empty\n' > "$tmp/empty.fsl"
"$FSLC_BIN" --trace-source "$tmp/empty.fsl" 2> "$tmp/empty.trace"
grep -Fx 'No run provided.' "$tmp/empty.trace" >/dev/null
# Each failure must preserve all six existing outputs and create none in a
# clean directory. Sentinel bytes differ for every extension and scenario.
for scenario in allocation stream assertion verification; do
    for mode in existing clean; do
        dir="$tmp/failure-$scenario-$mode"
        mkdir "$dir" "$dir/saved"
        case "$scenario" in
            assertion) check='assert final false' ;;
            verification) check='verify always false' ;;
            *) check='assert final true' ;;
        esac
        printf 'machine preserve\nreg x : 0..1 = 0\non a { x++ }\nrun "a"\n%s\n' "$check" > "$dir/source.fsl"
        if test "$mode" = existing; then
            for ext in fsm inputs map dot pretty.dot highlight.dot; do
                printf 'sentinel %s %s %s\n' "$scenario" "$mode" "$ext" > "$dir/preserve.$ext"
                cp "$dir/preserve.$ext" "$dir/saved/$ext"
            done
        fi
        case "$scenario" in
            allocation)
                if FSL_TEST_FAIL_SOURCE_TRACE_ALLOC=1 "$FSLC_FAULT_BIN" --trace-source --pretty --highlight "$dir/source.fsl" > "$dir/stdout" 2> "$dir/error"; then fail 'allocation failure ignored'; fi
                grep -F 'memory allocation failure: out of memory preparing source trace' "$dir/error" >/dev/null ;;
            stream)
                if "$FSLC_BIN" --trace-source --pretty --highlight "$dir/source.fsl" > "$dir/stdout" 2>&-; then fail 'closed trace stream accepted'; fi ;;
            assertion)
                if "$FSLC_BIN" --trace-source --pretty --highlight "$dir/source.fsl" > "$dir/stdout" 2> "$dir/error"; then fail 'assertion accepted'; fi
                grep -F 'assertion failure: final assertion is false' "$dir/error" >/dev/null ;;
            verification)
                if "$FSLC_BIN" --trace-source --pretty --highlight "$dir/source.fsl" > "$dir/stdout" 2> "$dir/error"; then fail 'verification accepted'; fi
                grep -F 'verification failure: verify always failed' "$dir/error" >/dev/null ;;
        esac
        for ext in fsm inputs map dot pretty.dot highlight.dot; do
            if test "$mode" = existing; then
                cmp "$dir/saved/$ext" "$dir/preserve.$ext" || fail "$scenario changed $ext"
            else
                test ! -e "$dir/preserve.$ext" || fail "$scenario created $ext"
            fi
        done
        if find "$dir" \( -name '*.fslc-stage.*' -o -name '*.fslc-backup.*' \) -print | grep . >/dev/null; then
            fail "$scenario left a temporary output"
        fi
    done
done

# Duplicate flag is rejected; -- ends option parsing.
if "$FSLC_BIN" --trace-source --trace-source "$tmp/source.fsl" 2> "$tmp/error"; then fail 'duplicate accepted'; fi
grep -F 'duplicate option: --trace-source' "$tmp/error" >/dev/null
cp "$tmp/empty.fsl" "$tmp/-dash.fsl"
case "$FSLC_BIN" in /*) binary="$FSLC_BIN" ;; *) binary="$(pwd)/$FSLC_BIN" ;; esac
(cd "$tmp" && "$binary" --trace-source -- -dash.fsl 2> dash.trace) || fail 'double dash rejected'

# Trace all official examples on copies and verify simulator results.
for name in desert shofar maasrot; do
    mkdir "$tmp/$name"; cp "examples/$name.fsl" "$tmp/$name/"
    "$FSLC_BIN" "$tmp/$name/$name.fsl"
    for ext in fsm inputs map dot; do cp "$tmp/$name/$name.$ext" "$tmp/$name/base.$ext"; done
    "$FSM_BIN" "$tmp/$name/$name.fsm" "$tmp/$name/$name.inputs" > "$tmp/$name/before.sim"
    "$FSLC_BIN" --trace-source "$tmp/$name/$name.fsl" 2> "$tmp/$name/source.trace"
    for ext in fsm inputs map dot; do cmp "$tmp/$name/$name.$ext" "$tmp/$name/base.$ext"; done
    "$FSM_BIN" "$tmp/$name/$name.fsm" "$tmp/$name/$name.inputs" > "$tmp/$name/after.sim"
    cmp "$tmp/$name/before.sim" "$tmp/$name/after.sim"
    grep -F 'Step 1 |' "$tmp/$name/source.trace" >/dev/null
done
"$FSLC_BIN" --minimize --trace-source "$tmp/shofar/shofar.fsl" 2> "$tmp/shofar/min.trace"
grep -F 'matcher progress changed' "$tmp/shofar/min.trace" >/dev/null
grep -F 'matcher progress changed' "$tmp/shofar/source.trace" >/dev/null
printf '%s\n' 'PASS: source-level trace integration tests'
