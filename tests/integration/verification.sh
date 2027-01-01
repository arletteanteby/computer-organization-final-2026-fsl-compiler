#!/bin/sh
set -eu
: "${FSLC_BIN:=./fslc}"
: "${FSM_BIN:=../fsm/fsm}"
: "${FSLC_FAULT_BIN:=./build/test/fslc_fault}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/fsl-verification.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
mkdir "$tmp/plain" "$tmp/checked"
# Multiple equal-length paths to x=2; alphabetical BFS must choose ac.
cat > "$tmp/plain/test.fsl" <<'FSL'
machine verification
reg x : 0..2 = 0
on a { if x == 0 { x = 1 } }
on b { if x == 0 { x = 1 } }
on c { if x == 1 { x = 2 } }
run "a"
assert final x == 1
FSL
cp "$tmp/plain/test.fsl" "$tmp/checked/test.fsl"
printf 'verify reachable x == 2\nverify always x <= 2\n' >> "$tmp/checked/test.fsl"
"$FSLC_BIN" --pretty --highlight --trace "$tmp/plain/test.fsl" 2> "$tmp/plain.trace"
"$FSLC_BIN" --pretty --highlight --trace "$tmp/checked/test.fsl" 2> "$tmp/checked.trace"
for ext in fsm inputs map dot pretty.dot highlight.dot; do cmp "$tmp/plain/verification.$ext" "$tmp/checked/verification.$ext"; done
grep -F 'REACHABLE: PASS' "$tmp/checked.trace" >/dev/null
grep -F '  Witness: "ac"' "$tmp/checked.trace" >/dev/null
grep -F '  State: 2' "$tmp/checked.trace" >/dev/null
grep -F '  Configurations verified: 3' "$tmp/checked.trace" >/dev/null
grep -F 'Assertions passed: 1' "$tmp/checked.trace" >/dev/null
grep -F 'Verifications passed: 2' "$tmp/checked.trace" >/dev/null
test "$(grep -c '^Step ' "$tmp/checked.trace")" -eq 1
# Witness allocation failure during successful detailed reporting aborts
# publication and keeps the prior six outputs unchanged.
if FSL_TEST_FAIL_WITNESS_ALLOC=1 "$FSLC_FAULT_BIN" --pretty --highlight --trace "$tmp/checked/test.fsl" 2> "$tmp/error"; then echo 'witness allocation failure accepted' >&2; exit 1; fi
grep -F ':8:1: memory allocation failure: out of memory while building verification witness' "$tmp/error" >/dev/null
sed 's/^verify reachable/  verify reachable/' "$tmp/checked/test.fsl" > "$tmp/checked/indented.fsl"
if FSL_TEST_FAIL_WITNESS_ALLOC=1 "$FSLC_FAULT_BIN" --trace "$tmp/checked/indented.fsl" 2> "$tmp/error"; then echo 'indented witness allocation failure accepted' >&2; exit 1; fi
grep -F ':8:3: memory allocation failure: out of memory while building verification witness' "$tmp/error" >/dev/null
for ext in fsm inputs map dot pretty.dot highlight.dot; do cmp "$tmp/plain/verification.$ext" "$tmp/checked/verification.$ext"; done
# Replay the witness with the simulator, then independently show every shorter
# word over the three-letter alphabet does not reach its reported state.
printf 'a\nc\n' > "$tmp/witness.inputs"
"$FSM_BIN" "$tmp/checked/verification.fsm" "$tmp/witness.inputs" > "$tmp/sim"
grep -F 'finished successfully at state 2' "$tmp/sim" >/dev/null
for word in '' a b c; do
    printf '%s' "$word" | fold -w1 > "$tmp/short.inputs"
    "$FSM_BIN" "$tmp/checked/verification.fsm" "$tmp/short.inputs" > "$tmp/sim"
    if grep -F 'finished successfully at state 2' "$tmp/sim" >/dev/null; then echo 'witness was not shortest' >&2; exit 1; fi
done
# Initial success has an explicit empty witness, without requiring a run.
cat > "$tmp/initial.fsl" <<'FSL'
machine initial
const verify = true
reg reachable : bool = true
reg always : bool = true
verify reachable reachable && verify
verify always always
FSL
"$FSLC_BIN" --trace --highlight "$tmp/initial.fsl" 2> "$tmp/initial.trace"
grep -F 'No run provided.' "$tmp/initial.trace" >/dev/null
grep -F '  Witness: ""' "$tmp/initial.trace" >/dev/null
grep -F '  State: 0' "$tmp/initial.trace" >/dev/null
grep -F 'No run provided' "$tmp/initial.highlight.dot" >/dev/null
cat > "$tmp/names.fsl" <<'FSL'
machine names
reg verify : bool = true
const reachable = true
const always = true
verify reachable verify && reachable && always
verify always verify
FSL
"$FSLC_BIN" "$tmp/names.fsl"
# Keep an existing machine, then check failed verification cannot replace it.
cat > "$tmp/checked/fail.fsl" <<'FSL'
machine verification
reg x : 0..2 = 0
on a { if x == 0 { x = 1 } }
on b { if x == 0 { x = 1 } }
on c { if x == 1 { x = 2 } }
run "a"
verify always x < 2
FSL
if "$FSLC_BIN" --pretty --highlight "$tmp/checked/fail.fsl" 2> "$tmp/error"; then echo 'always failure accepted' >&2; exit 1; fi
grep -F 'verify always failed' "$tmp/error" >/dev/null
grep -F 'Counterexample input: "ac"' "$tmp/error" >/dev/null
grep -F '  State: 2' "$tmp/error" >/dev/null
grep -F '  x = 2' "$tmp/error" >/dev/null
for ext in fsm inputs map dot pretty.dot highlight.dot; do cmp "$tmp/plain/verification.$ext" "$tmp/checked/verification.$ext"; done
if FSL_TEST_FAIL_WITNESS_ALLOC=1 "$FSLC_FAULT_BIN" --pretty --highlight "$tmp/checked/fail.fsl" 2> "$tmp/error"; then echo 'failed verification accepted' >&2; exit 1; fi
grep -F 'verify always failed' "$tmp/error" >/dev/null
grep -F 'Counterexample unavailable: unable to construct witness' "$tmp/error" >/dev/null
for ext in fsm inputs map dot pretty.dot highlight.dot; do cmp "$tmp/plain/verification.$ext" "$tmp/checked/verification.$ext"; done
"$FSM_BIN" "$tmp/checked/verification.fsm" "$tmp/witness.inputs" > "$tmp/sim"
grep -F 'finished successfully at state 2' "$tmp/sim" >/dev/null
cat > "$tmp/emptyfail.fsl" <<'FSL'
machine emptyfail
verify always false
FSL
if "$FSLC_BIN" "$tmp/emptyfail.fsl" 2> "$tmp/error"; then exit 1; fi
grep -F 'Counterexample input: ""' "$tmp/error" >/dev/null
grep -F '  State: 0' "$tmp/error" >/dev/null
cat > "$tmp/unreachable.fsl" <<'FSL'
machine unreachable
reg x : 0..2 = 0
on a { x = 0 }
verify reachable x == 1
FSL
if "$FSLC_BIN" "$tmp/unreachable.fsl" 2> "$tmp/error"; then exit 1; fi
grep -F 'no reachable configuration satisfies the expression' "$tmp/error" >/dev/null
if grep -F 'Counterexample input' "$tmp/error" >/dev/null; then echo 'invented a witness' >&2; exit 1; fi
# Preserve source order across final assertions and verification statements.
cat > "$tmp/order.fsl" <<'FSL'
machine order
run ""
assert final false
verify reachable false
FSL
if "$FSLC_BIN" "$tmp/order.fsl" 2> "$tmp/error"; then exit 1; fi
grep -F 'final assertion is false' "$tmp/error" >/dev/null
cat > "$tmp/order.fsl" <<'FSL'
machine order
run ""
verify reachable false
assert final false
FSL
if "$FSLC_BIN" "$tmp/order.fsl" 2> "$tmp/error"; then exit 1; fi
grep -F 'verify reachable failed' "$tmp/error" >/dev/null
if grep -F 'final assertion is false' "$tmp/error" >/dev/null; then echo 'later assertion was evaluated' >&2; exit 1; fi
cat > "$tmp/order.fsl" <<'FSL'
machine order
run ""
verify reachable true
assert final false
FSL
if "$FSLC_BIN" --trace "$tmp/order.fsl" 2> "$tmp/error"; then exit 1; fi
grep -F 'Assertions passed before failure: 0' "$tmp/error" >/dev/null
cat > "$tmp/order.fsl" <<'FSL'
machine order
run ""
assert final true
verify always true
verify reachable false
assert final false
FSL
if "$FSLC_BIN" --trace "$tmp/order.fsl" 2> "$tmp/error"; then exit 1; fi
grep -F 'Verification failed at 5:1' "$tmp/error" >/dev/null
grep -F 'Verifications passed before failure: 1' "$tmp/error" >/dev/null
if grep -F 'final assertion is false' "$tmp/error" >/dev/null; then echo 'later assertion was evaluated' >&2; exit 1; fi
# Full scan catches errors even after an earlier true/false result.
for kind in reachable always; do
    case "$kind" in reachable) expr='x == 0 || 10 / (x - 1) > 0'; column=31;; always) expr='x != 0 && 10 / (x - 1) > 0'; column=28;; esac
    printf 'machine evaluation\nreg x : 0..1 = 0\non a { x = 1 }\nverify %s %s\n' "$kind" "$expr" > "$tmp/evaluation.fsl"
    if "$FSLC_BIN" "$tmp/evaluation.fsl" 2> "$tmp/error"; then echo 'state evaluation error ignored' >&2; exit 1; fi
    grep -F ":4:$column: evaluation error: division by zero" "$tmp/error" >/dev/null
done
# Short-circuit guards, named constants and enum comparisons are supported.
cat > "$tmp/types.fsl" <<'FSL'
machine types
const MAX = 2
reg x : 0..2 = 0
reg light : {OFF, ON} = OFF
on a { x++; light = ON }
verify reachable light == ON && x == 1
verify always x <= MAX && (x == 0 || 10 / x > 0)
FSL
"$FSLC_BIN" "$tmp/types.fsl"
# Match-register observations give equivalent verification results with minimization.
cat > "$tmp/matcher.fsl" <<'FSL'
machine matcher
match seen /(a|b)+/
verify reachable seen
verify always seen || !seen
FSL
"$FSLC_BIN" --trace "$tmp/matcher.fsl" 2> "$tmp/default.trace"
"$FSLC_BIN" --minimize --trace "$tmp/matcher.fsl" 2> "$tmp/min.trace"
grep -F 'REACHABLE: PASS' "$tmp/default.trace" >/dev/null
grep -F 'ALWAYS: PASS' "$tmp/min.trace" >/dev/null
cat > "$tmp/initial-regex.fsl" <<'FSL'
machine initialregex
match seen /a*/
verify reachable seen
verify always seen
FSL
"$FSLC_BIN" --minimize --trace --highlight "$tmp/initial-regex.fsl" 2> "$tmp/initial-regex.trace"
grep -F '  Witness: ""' "$tmp/initial-regex.trace" >/dev/null
grep -F 'ALWAYS: PASS' "$tmp/initial-regex.trace" >/dev/null
# Hidden matcher progress can distinguish states with the same visible value.
cat > "$tmp/hidden.fsl" <<'FSL'
machine hidden
match seen /ab/
run ""
FSL
for mode in default minimized; do
    if [ "$mode" = default ]; then set --; else set -- --minimize; fi
    "$FSLC_BIN" "$@" "$tmp/hidden.fsl" 2> "$tmp/stats"
    test "$(grep -c 'seen=false' "$tmp/hidden.map")" -ge 2
    cp "$tmp/hidden.fsm" "$tmp/hidden.saved.fsm"
    cp "$tmp/hidden.fsl" "$tmp/hidden-fail.fsl"
    printf 'verify always !seen\n' >> "$tmp/hidden-fail.fsl"
    if "$FSLC_BIN" "$@" "$tmp/hidden-fail.fsl" 2> "$tmp/error"; then echo 'hidden matcher verification accepted' >&2; exit 1; fi
    grep -F 'Counterexample input: "ab"' "$tmp/error" >/dev/null
    state=$(sed -n 's/^  State: //p' "$tmp/error")
    printf 'a\nb\n' > "$tmp/hidden-witness.inputs"
    "$FSM_BIN" "$tmp/hidden.saved.fsm" "$tmp/hidden-witness.inputs" > "$tmp/sim"
    grep -F "finished successfully at state $state" "$tmp/sim" >/dev/null
    cmp "$tmp/hidden.saved.fsm" "$tmp/hidden.fsm"
done
# Compare the official checks against copies without verification statements.
mkdir "$tmp/example-base" "$tmp/example-checked"
for name in desert shofar maasrot; do
    awk '!/^verify (always|reachable) /' "examples/$name.fsl" > "$tmp/example-base/$name.fsl"
    cp "examples/$name.fsl" "$tmp/example-checked/$name.fsl"
    for mode in default minimized; do
        if [ "$mode" = default ]; then set --; else set -- --minimize; fi
        "$FSLC_BIN" "$@" --pretty --highlight "$tmp/example-base/$name.fsl" 2> "$tmp/example-base/$name.err"
        "$FSLC_BIN" "$@" --pretty --highlight --trace "$tmp/example-checked/$name.fsl" 2> "$tmp/example-checked/$name.err"
        case "$name" in
            desert)
                test "$(grep -c 'REACHABLE: PASS' "$tmp/example-checked/$name.err")" -eq 3
                for witness in gi gid gp; do
                    grep -Fx "  Witness: \"$witness\"" "$tmp/example-checked/$name.err" >/dev/null
                done ;;
            shofar)
                grep -Fx '  Witness: "trt"' "$tmp/example-checked/$name.err" >/dev/null ;;
            maasrot)
                test "$(grep -c 'ALWAYS: PASS' "$tmp/example-checked/$name.err")" -eq 2
                grep -Fx '  Witness: "trlmtrlmtrlmtrlmtrlmtrlm"' "$tmp/example-checked/$name.err" >/dev/null ;;
        esac
        for ext in fsm inputs map dot pretty.dot highlight.dot; do
            cmp "$tmp/example-base/$name.$ext" "$tmp/example-checked/$name.$ext"
        done
        case "$name" in desert) witnesses='gi gid gp';; shofar) witnesses=trt;; maasrot) witnesses=trlmtrlmtrlmtrlmtrlmtrlm;; esac
        for witness in $witnesses; do
            awk -v s="$witness" 'BEGIN { for (i = 1; i <= length(s); i++) print substr(s, i, 1) }' > "$tmp/example-witness.inputs"
            "$FSM_BIN" "$tmp/example-checked/$name.fsm" "$tmp/example-witness.inputs" > "$tmp/example-simulator"
            state=$(awk -v witness="$witness" '$0 == "  Witness: \"" witness "\"" { getline; print $2 }' "$tmp/example-checked/$name.err")
            grep -F "finished successfully at state $state" "$tmp/example-simulator" >/dev/null
        done
    done
done
# Invalid syntax, non-Boolean properties and final-without-run remain errors.
for source in 'verify reachable' 'verify reachable 2' 'verify always 3' 'assert perhaps true' 'assert final true' 'assert reachable true' 'assert always true' 'verify final true' 'verify'; do
    printf 'machine bad\n%s\n' "$source" > "$tmp/bad.fsl"
    if "$FSLC_BIN" "$tmp/bad.fsl" 2> "$tmp/error"; then echo 'invalid statement accepted' >&2; exit 1; fi
done
printf 'machine bad\nassert final true\n' > "$tmp/bad.fsl"
if "$FSLC_BIN" "$tmp/bad.fsl" 2> "$tmp/error"; then echo 'final assertion without run accepted' >&2; exit 1; fi
grep -F ':2:1: semantic error: assert final requires a run' "$tmp/error" >/dev/null
printf 'machine bad\nverify always 3\n' > "$tmp/bad.fsl"
if "$FSLC_BIN" "$tmp/bad.fsl" 2> "$tmp/error"; then echo 'non-Boolean verification accepted' >&2; exit 1; fi
grep -F ':2:1: semantic error: verification must be Boolean' "$tmp/error" >/dev/null
# Diagnostics identify the unexpected token, including its column.
printf 'machine example\nverfy always true\n' > "$tmp/bad.fsl"
if "$FSLC_BIN" "$tmp/bad.fsl" 2> "$tmp/error"; then echo 'misspelled verification accepted' >&2; exit 1; fi
grep -F ':2:1: syntax error: expected register, constant, match, handler, run, assertion, or verification' "$tmp/error" >/dev/null
for item in 'assert reachable true|2:8|expected '"'"'final'"'"' after '"'"'assert'"'"'' 'assert always true|2:8|expected '"'"'final'"'"' after '"'"'assert'"'"'' 'verify final true|2:8|expected '"'"'reachable'"'"' or '"'"'always'"'"' after '"'"'verify'"'"'' 'verify|2:7|expected '"'"'reachable'"'"' or '"'"'always'"'"' after '"'"'verify'"'"'' 'verify reachable|2:17|expected expression'; do
    source=${item%%|*}; rest=${item#*|}; location=${rest%%|*}; message=${rest#*|}
    printf 'machine bad\n%s\n' "$source" > "$tmp/bad.fsl"
    if "$FSLC_BIN" "$tmp/bad.fsl" 2> "$tmp/error"; then echo "accepted $source" >&2; exit 1; fi
    grep -F ":$location: syntax error: $message" "$tmp/error" >/dev/null
done
# A top-level check after a run requires a newline, including with CRLF.
for statement in '"a"assert final true|8' '"a" verify always true|9'; do
    item=${statement%|*}; column=${statement##*|}
    printf 'machine boundary\r\nrun %s\r\n' "$item" > "$tmp/boundary.fsl"
    if "$FSLC_BIN" "$tmp/boundary.fsl" 2> "$tmp/error"; then echo 'same-line check accepted' >&2; exit 1; fi
    grep -F ":2:$column: syntax error: expected newline after run" "$tmp/error" >/dev/null
    test ! -e "$tmp/boundary.fsm"
done
printf 'machine boundary\r\nrun "" # empty\r\n repeat 0 { "a" repeat 2 { "b" } }\r\nverify always true' > "$tmp/boundary.fsl"
"$FSLC_BIN" "$tmp/boundary.fsl" 2> "$tmp/error"
printf '%s\n' 'PASS: reachability verification, witnesses and simulator replay'
