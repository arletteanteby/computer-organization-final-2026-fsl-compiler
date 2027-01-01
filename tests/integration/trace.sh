#!/bin/sh
set -eu
: "${FSLC_BIN:=./fslc}"
: "${FSM_BIN:=../fsm/fsm}"
case "$FSLC_BIN" in /*) ;; *) FSLC_BIN="$(pwd)/${FSLC_BIN#./}" ;; esac
tmp=$(mktemp -d "${TMPDIR:-/tmp}/fsl-trace.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cp examples/desert.fsl examples/shofar.fsl examples/maasrot.fsl "$tmp/"

# Compare every observed transition with the independent simulator, then
# check each net register change against the source/destination map entries.
verify_path() {
    name=$1 expected_steps=$2
    "$FSM_BIN" "$tmp/$name.fsm" "$tmp/$name.inputs" > "$tmp/simulator"
    sed -n "s/^Step [0-9][0-9]* | '\([a-z]\)'.* | State \([0-9][0-9]*\) -> \([0-9][0-9]*\)$/\2:\1>\3/p" "$tmp/$name.trace" > "$tmp/traced"
    sed -n 's/.*input \([a-z]\) transitions FSM from state \([0-9][0-9]*\) to state \([0-9][0-9]*\).*/\2:\1>\3/p' "$tmp/simulator" > "$tmp/simulated"
    cmp "$tmp/traced" "$tmp/simulated"
    test "$(wc -l < "$tmp/traced")" -eq "$expected_steps"
    awk '
      FILENAME==ARGV[1] { for (i=2;i<=NF;i++) { split($i,a,"="); name[i]=a[1]; val[$1,i]=a[2] } n=NF; next }
      /^Step [0-9]+ / {
        if (step && found != need) exit 1;
        step++; if ($2 != step) exit 1; from=$(NF-2); to=$NF; need=found=0;
        for (i=2;i<=n;i++) if (val[from,i] != val[to,i]) need++;
        next
      }
      /^Final state: / { if (step && found != need) exit 1; step=0; next }
      /^  [A-Za-z_][A-Za-z_0-9]*: / && step {
        reg=$1; sub(/:$/, "", reg); indexreg=0;
        for (i=2;i<=n;i++) if (name[i]==reg) indexreg=i;
        if (!indexreg || $2!=val[from,indexreg] || $3!="->" || $4!=val[to,indexreg] || seen[step,indexreg]++) exit 1;
        found++
      }
      END { if (step && found != need) exit 1 }
    ' "$tmp/$name.map" "$tmp/$name.trace"
}

for name in desert shofar maasrot; do
    "$FSLC_BIN" --pretty "$tmp/$name.fsl" 2> "$tmp/default.err"
    test ! -s "$tmp/default.err"
    for ext in fsm inputs map dot pretty.dot; do cp "$tmp/$name.$ext" "$tmp/$name.before.$ext"; done
    "$FSLC_BIN" --pretty --trace "$tmp/$name.fsl" 2> "$tmp/$name.trace"
    for ext in fsm inputs map dot pretty.dot; do cmp "$tmp/$name.before.$ext" "$tmp/$name.$ext"; done
    case "$name" in desert) steps=12;; shofar) steps=30;; maasrot) steps=24;; esac
    verify_path "$name" "$steps"
done
grep -F "Step 1 | 'h' (Hunger) | State 0 -> 2" "$tmp/desert.trace" >/dev/null
grep -F 'Self-loop; no net register changes' "$tmp/desert.trace" >/dev/null
grep -F 'condition: FORGIVEN -> PUNISHED' "$tmp/desert.trace" >/dev/null
grep -F '  condition = PUNISHED' "$tmp/desert.trace" >/dev/null
grep -Fx 'Final state: 4' "$tmp/desert.trace" >/dev/null
grep -F 'Assertions passed: 1' "$tmp/desert.trace" >/dev/null
grep -F 'Hidden matcher progress changed: complete' "$tmp/shofar.trace" >/dev/null
grep -F 'No net visible register changes' "$tmp/shofar.trace" >/dev/null
grep -F 'complete: false -> true' "$tmp/shofar.trace" >/dev/null
awk '/^  complete: false -> true$/ { if (getline > 0 && $0 == "  Hidden matcher progress changed: complete") found=1 } END { if (!found) exit 1 }' "$tmp/shofar.trace"
grep -F '  step = FINISHED' "$tmp/maasrot.trace" >/dev/null
grep -Fx 'Final state: 24' "$tmp/maasrot.trace" >/dev/null
grep -F '  year = 6' "$tmp/maasrot.trace" >/dev/null
grep -F '  grain = 3969' "$tmp/maasrot.trace" >/dev/null
grep -F '  kohen = 149' "$tmp/maasrot.trace" >/dev/null
grep -F '  levi = 441' "$tmp/maasrot.trace" >/dev/null
grep -F '  sheni = 1764' "$tmp/maasrot.trace" >/dev/null
grep -F '  ani = 882' "$tmp/maasrot.trace" >/dev/null
grep -F 'Assertions passed: 3' "$tmp/maasrot.trace" >/dev/null
# Capture default matcher behavior at every input, then compare minimized mode.
cp "$tmp/shofar.map" "$tmp/shofar.original.map"
cp "$tmp/shofar.trace" "$tmp/shofar.original.trace"
"$FSLC_BIN" --minimize --trace "$tmp/shofar.fsl" 2> "$tmp/shofar.trace"
verify_path shofar 30
for mode in original minimized; do
    if [ "$mode" = original ]; then map="$tmp/shofar.original.map"; trace="$tmp/shofar.original.trace"; else map="$tmp/shofar.map"; trace="$tmp/shofar.trace"; fi
    awk 'FILENAME==ARGV[1] {v[$1]=$2;next} /^Step [0-9]+ / {print $2,v[$NF]}' "$map" "$trace" > "$tmp/$mode.values"
done
cmp "$tmp/original.values" "$tmp/minimized.values"
# Also compare files for trace-only and minimized-trace without --pretty.
for mode in plain minimized; do
    if [ "$mode" = plain ]; then
        "$FSLC_BIN" "$tmp/shofar.fsl" 2> "$tmp/stats"
    else
        "$FSLC_BIN" --minimize "$tmp/shofar.fsl" 2> "$tmp/stats"
    fi
    for ext in fsm inputs map dot; do cp "$tmp/shofar.$ext" "$tmp/no-pretty.$ext"; done
    if [ "$mode" = plain ]; then
        "$FSLC_BIN" --trace "$tmp/shofar.fsl" 2> "$tmp/no-pretty.trace"
    else
        "$FSLC_BIN" --trace --minimize "$tmp/shofar.fsl" 2> "$tmp/no-pretty.trace"
    fi
    for ext in fsm inputs map dot; do cmp "$tmp/no-pretty.$ext" "$tmp/shofar.$ext"; done
done
# Every ordering of three flags preserves the required and optional files.
"$FSLC_BIN" --minimize --pretty "$tmp/shofar.fsl" 2> "$tmp/stats"
for ext in fsm inputs map dot pretty.dot; do cp "$tmp/shofar.$ext" "$tmp/combined.$ext"; done
for flags in '--trace --pretty --minimize' '--trace --minimize --pretty' '--pretty --trace --minimize' '--pretty --minimize --trace' '--minimize --trace --pretty' '--minimize --pretty --trace'; do
    # Intentional word splitting supplies the individual known flags.
    # shellcheck disable=SC2086
    "$FSLC_BIN" $flags "$tmp/shofar.fsl" 2> "$tmp/order.trace"
    for ext in fsm inputs map dot pretty.dot; do cmp "$tmp/combined.$ext" "$tmp/shofar.$ext"; done
done
for flags in '--trace --trace' '--trace --unknown'; do
    # shellcheck disable=SC2086
    if "$FSLC_BIN" $flags "$tmp/shofar.fsl" > "$tmp/out" 2> "$tmp/error"; then echo 'invalid flags accepted' >&2; exit 1; fi
    grep -F 'usage:' "$tmp/error" >/dev/null
done
cat > "$tmp/nested.fsl" <<'FSL'
machine nested
run repeat 2 { repeat 3 { "a" } "b" }
assert final true
assert final true
FSL
cp "$tmp/nested.fsl" "$tmp/-nested.fsl"
(cd "$tmp" && "$FSLC_BIN" --trace -- -nested.fsl 2> "$tmp/dash.trace")
grep -F 'Inputs: 8' "$tmp/dash.trace" >/dev/null
"$FSLC_BIN" --trace "$tmp/nested.fsl" 2> "$tmp/nested.trace"
verify_path nested 8
test "$(grep -c '^  Self-loop; no net register changes$' "$tmp/nested.trace")" -eq 8
grep -F 'Assertions passed: 2' "$tmp/nested.trace" >/dev/null
cat > "$tmp/empty.fsl" <<'FSL'
machine empty
run ""
assert final true
FSL
"$FSLC_BIN" --trace "$tmp/empty.fsl" 2> "$tmp/empty.trace"
grep -F 'Inputs: 0' "$tmp/empty.trace" >/dev/null
grep -F 'Final state: 0' "$tmp/empty.trace" >/dev/null
printf 'machine norun\n' > "$tmp/norun.fsl"
"$FSLC_BIN" --trace "$tmp/norun.fsl" 2> "$tmp/norun.trace"
grep -F 'No run provided.' "$tmp/norun.trace" >/dev/null
cat > "$tmp/fail.fsl" <<'FSL'
machine failed
run "a"
assert final true
assert final true
assert final false
assert final true
FSL
if "$FSLC_BIN" --trace "$tmp/fail.fsl" 2> "$tmp/fail.trace"; then echo 'failed assertion accepted' >&2; exit 1; fi
grep -F 'Assertion failed at 5:1' "$tmp/fail.trace" >/dev/null
grep -F 'Assertions passed before failure: 2' "$tmp/fail.trace" >/dev/null
grep -F 'final assertion is false' "$tmp/fail.trace" >/dev/null
if grep -F 'Assertion evaluation error' "$tmp/fail.trace" >/dev/null; then echo 'false assertion misclassified' >&2; exit 1; fi
if grep -E '^Assertions passed: |^Assertion failed at 6:' "$tmp/fail.trace" >/dev/null; then echo 'later assertion was reported after failure' >&2; exit 1; fi
for ext in fsm inputs map dot; do test ! -e "$tmp/failed.$ext"; done
printf 'machine failed\nrun "a"\nassert final true\n' > "$tmp/valid.fsl"
"$FSLC_BIN" --pretty --minimize "$tmp/valid.fsl" 2> "$tmp/valid.stats"
for ext in fsm inputs map dot pretty.dot; do cp "$tmp/failed.$ext" "$tmp/saved.$ext"; done
if "$FSLC_BIN" --pretty --minimize --trace "$tmp/fail.fsl" 2> "$tmp/fail.trace"; then exit 1; fi
for ext in fsm inputs map dot pretty.dot; do cmp "$tmp/saved.$ext" "$tmp/failed.$ext"; done
# Evaluation errors retain the operator location, earlier assertion count and
# original outputs; later assertions must not be evaluated.
for operation in division remainder overflow; do
    case "$operation" in
        division) expr='10 / count == 2'; initial=0; diagnostic='division by zero'; column=17 ;;
        remainder) expr='10 % count == 2'; initial=0; diagnostic='remainder by zero'; column=17 ;;
        overflow) expr='9223372036854775807 + count == 0'; initial=1; diagnostic='integer overflow in addition'; column=34 ;;
    esac
    printf 'machine failed\nreg count : 0..5 = %s\nrun "a"\nassert final true\nassert final true\nassert final %s\nassert final false\n' "$initial" "$expr" > "$tmp/evaluation.fsl"
    if "$FSLC_BIN" --pretty --minimize --trace "$tmp/evaluation.fsl" 2> "$tmp/evaluation.trace"; then echo "$operation unexpectedly succeeded" >&2; exit 1; fi
    grep -F 'Assertion evaluation error' "$tmp/evaluation.trace" >/dev/null
    grep -F 'Assertions passed before failure: 2' "$tmp/evaluation.trace" >/dev/null
    grep -F ":6:$column: evaluation error: $diagnostic" "$tmp/evaluation.trace" >/dev/null
    if grep -E '^Assertion failed at|^Assertions passed: ' "$tmp/evaluation.trace" >/dev/null; then echo 'evaluation error misclassified or later assertions executed' >&2; exit 1; fi
    for ext in fsm inputs map dot pretty.dot; do cmp "$tmp/saved.$ext" "$tmp/failed.$ext"; done
done
cat > "$tmp/multi.fsl" <<'FSL'
machine multi
match first /a*/
match second /b*/
run "ab"
FSL
"$FSLC_BIN" --trace "$tmp/multi.fsl" 2> "$tmp/multi.trace"
grep -F 'Hidden matcher progress changed: first, second' "$tmp/multi.trace" >/dev/null
# Control bytes in descriptions are escaped, never written to the terminal.
printf 'machine safe\n# @input a Bell\033[31m\non a { }\nrun "a"\n' > "$tmp/safe.fsl"
"$FSLC_BIN" --trace "$tmp/safe.fsl" 2> "$tmp/safe.trace"
grep -F 'Bell\x1B[31m' "$tmp/safe.trace" >/dev/null
# A failed trace stream stops before publishing any outputs.
printf 'machine streamfail\nrun "a"\n' > "$tmp/streamfail.fsl"
if "$FSLC_BIN" --trace "$tmp/streamfail.fsl" 2>&-; then echo 'closed trace stream unexpectedly succeeded' >&2; exit 1; fi
test ! -e "$tmp/streamfail.fsm"
# A large repeat emits each step, without allocating per-step records.
cat > "$tmp/long.fsl" <<'FSL'
machine long
run repeat 10000 { "a" }
FSL
"$FSLC_BIN" --trace "$tmp/long.fsl" 2> "$tmp/long.trace"
test "$(grep -c '^Step ' "$tmp/long.trace")" -eq 10000
printf '%s\n' 'PASS: execution tracing and simulator equivalence'
