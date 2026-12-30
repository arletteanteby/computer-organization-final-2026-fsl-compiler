#!/bin/sh
set -eu
FSLC_BIN=${FSLC_BIN:-./fslc}
FAULT_BIN=${FAULT_BIN:-./build/test/fslc_fault}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
fail() { echo "diagnostics: $*" >&2; exit 1; }
cat > "$tmp/m.fsl" <<'FSL'
machine m
reg x : 0..5 = 1
reg y : 0..10 = 1
reg flag : bool = true
reg color : {RED, BLUE} = BLUE
match seen /ab/
on a { x = 0 }
on b { if seen { y = 5 / x } }
run "b"
FSL
for ext in fsm map dot inputs; do printf 'unchanged\n' > "$tmp/m.$ext"; done
if "$FSLC_BIN" "$tmp/m.fsl" 2> "$tmp/err"; then fail 'failed transition accepted'; fi
grep -F ':8:24: evaluation error: division by zero' "$tmp/err" >/dev/null
grep -Fx '  Shortest failing input: "ab"' "$tmp/err" >/dev/null
grep -Fx '  Failing handler: b' "$tmp/err" >/dev/null
grep -Fx '  x = 0' "$tmp/err" >/dev/null
grep -Fx '  flag = true' "$tmp/err" >/dev/null
grep -Fx '  color = BLUE' "$tmp/err" >/dev/null
grep -Fx '  seen = true' "$tmp/err" >/dev/null
for ext in fsm map dot inputs; do test "$(cat "$tmp/m.$ext")" = unchanged || fail 'output changed'; done
cat > "$tmp/m.fsl" <<'FSL'
machine m
reg x : 0..5 = 1
reg y : 0..5 = 0
on a { x = 0; y = 5 / x }
FSL
if "$FSLC_BIN" "$tmp/m.fsl" 2> "$tmp/err"; then fail 'sequential failure accepted'; fi
grep -Fx '  Shortest failing input: "a"' "$tmp/err" >/dev/null
grep -Fx '  x = 0' "$tmp/err" >/dev/null
if FSL_TEST_FAIL_WITNESS_ALLOC=1 "$FAULT_BIN" "$tmp/m.fsl" 2> "$tmp/err"; then fail 'fault accepted'; fi
grep -F 'evaluation error: division by zero' "$tmp/err" >/dev/null
grep -Fx '  x = 0' "$tmp/err" >/dev/null
if grep -F 'Shortest failing input:' "$tmp/err" >/dev/null; then fail 'unexpected witness'; fi
cat > "$tmp/m.fsl" <<'FSL'
machine m
reg x : 0..1 = 0
on a { x = 1 }
verify reachable x == 0 || 1 / (x - 1) > 0
FSL
if "$FSLC_BIN" "$tmp/m.fsl" 2> "$tmp/err"; then fail 'verification evaluation accepted'; fi
grep -Fx '  Shortest path to failing configuration: "a"' "$tmp/err" >/dev/null
grep -Fx '  x = 1' "$tmp/err" >/dev/null
cat > "$tmp/m.fsl" <<'FSL'
machine m
reg x : 0..1 = 0
on a { x = 1 }
run "aa"
assert final false
FSL
if "$FSLC_BIN" "$tmp/m.fsl" 2> "$tmp/err"; then fail 'assertion accepted'; fi
grep -Fx '  Actual run: "aa"' "$tmp/err" >/dev/null
grep -F ':5:1: assertion failure: final assertion is false' "$tmp/err" >/dev/null
printf 'machine m\r\n\t@\r\n' > "$tmp/m.fsl"
if "$FSLC_BIN" "$tmp/m.fsl" 2> "$tmp/err"; then fail 'lexical error accepted'; fi
grep -F ':2:2: lexical error: unexpected character' "$tmp/err" >/dev/null
grep -Fx '  2 |         @' "$tmp/err" >/dev/null
grep -Fx '    |         ^' "$tmp/err" >/dev/null
printf 'machine m\non a {' > "$tmp/m.fsl"
if "$FSLC_BIN" "$tmp/m.fsl" 2> "$tmp/err"; then fail 'EOF error accepted'; fi
grep -F ':2:7: syntax error:' "$tmp/err" >/dev/null
# Equal-length alternatives use alphabetical BFS discovery order.
cat > "$tmp/m.fsl" <<'FSL'
machine m
reg x : 0..1 = 0
on a { x = 1 }
on b { x = 1 }
on c { if x == 1 { x = 1 / (x - 1) } }
FSL
if "$FSLC_BIN" "$tmp/m.fsl" 2> "$tmp/err"; then fail 'equal paths accepted'; fi
grep -Fx '  Shortest failing input: "ac"' "$tmp/err" >/dev/null
# Initial-state verification failures report the empty path, not the run.
cat > "$tmp/m.fsl" <<'FSL'
machine m
reg x : 0..1 = 0
verify always 1 / x > 0
FSL
if "$FSLC_BIN" "$tmp/m.fsl" 2> "$tmp/err"; then fail 'initial verification accepted'; fi
grep -Fx '  Shortest path to failing configuration: ""' "$tmp/err" >/dev/null
grep -F 'evaluation error: division by zero' "$tmp/err" >/dev/null
# No spurious errors from short-circuited expressions.
cat > "$tmp/m.fsl" <<'FSL'
machine m
reg x : 0..1 = 0
on a { if false && 1 / x > 0 { x = 1 } }
verify always true || 1 / x > 0
FSL
"$FSLC_BIN" "$tmp/m.fsl" 2> "$tmp/err" || fail 'short circuit failed'
for op in '%' '+'; do
    if test "$op" = '%'; then expression='5 % x'; message='remainder by zero'; initial=0
    else expression='9223372036854775807 + x'; message='integer overflow in addition'; initial=1; fi
    printf 'machine m\nreg x : 0..1 = %s\non a { x = %s }\n' "$initial" "$expression" > "$tmp/m.fsl"
    if "$FSLC_BIN" "$tmp/m.fsl" 2> "$tmp/err"; then fail 'arithmetic error accepted'; fi
    grep -F "evaluation error: $message" "$tmp/err" >/dev/null
    grep -Fx '  Shortest failing input: "a"' "$tmp/err" >/dev/null
done
printf 'machine m\nmatch m /a|/\n' > "$tmp/m.fsl"
if "$FSLC_BIN" "$tmp/m.fsl" 2> "$tmp/err"; then fail 'invalid regex accepted'; fi
grep -F 'regex error: expected pattern atom' "$tmp/err" >/dev/null
printf 'machine m\non a { unknown = 1 }\n' > "$tmp/m.fsl"
if "$FSLC_BIN" "$tmp/m.fsl" 2> "$tmp/err"; then fail 'unknown identifier accepted'; fi
grep -F ':2:8: semantic error: undeclared register' "$tmp/err" >/dev/null
printf 'machine m\nreg x : bool = true\non a { x = 1 }\n' > "$tmp/m.fsl"
if "$FSLC_BIN" "$tmp/m.fsl" 2> "$tmp/err"; then fail 'type mismatch accepted'; fi
grep -F 'semantic error: assignment has the wrong type' "$tmp/err" >/dev/null
# Compare complete diagnostics for actual LF and CRLF files at the beginning,
# middle and logical end of lines, including an empty line and EOF.
for case in begin middle end eof empty mixed; do
    case "$case" in
        begin) printf 'machine m\n@\n' > "$tmp/lf.fsl" ;;
        middle) printf 'machine m\non a { @ }\n' > "$tmp/lf.fsl" ;;
        end) printf 'machine m\nverify\n' > "$tmp/lf.fsl" ;;
        eof) printf 'machine m\nverify' > "$tmp/lf.fsl" ;;
        empty) printf 'machine m\n\nverify\n' > "$tmp/lf.fsl" ;;
        mixed) printf 'machine m\n\non a { x = }\n' > "$tmp/lf.fsl" ;;
    esac
    # Keep the filename identical so the complete error output can be compared.
    cp "$tmp/lf.fsl" "$tmp/line.fsl"
    if "$FSLC_BIN" "$tmp/line.fsl" 2> "$tmp/lf.err"; then fail "LF $case accepted"; fi
    awk '{printf "%s\r\n", $0}' "$tmp/lf.fsl" > "$tmp/line.fsl"
    if test "$case" = eof; then printf 'machine m\r\nverify' > "$tmp/line.fsl"; fi
    if test "$case" = mixed; then printf 'machine m\r\n\non a { x = }\r\n' > "$tmp/line.fsl"; fi
    if "$FSLC_BIN" "$tmp/line.fsl" 2> "$tmp/crlf.err"; then fail "CRLF $case accepted"; fi
    cmp "$tmp/lf.err" "$tmp/crlf.err" || fail "line endings differ for $case"
    grep -F '^' "$tmp/crlf.err" >/dev/null || fail "missing caret for $case"
    case "$case" in
        begin) location='2:1' ;; middle) location='2:8' ;;
        end|eof) location='2:7' ;; empty) location='3:7' ;; mixed) location='3:12' ;;
    esac
    grep -F ":$location: " "$tmp/crlf.err" >/dev/null || fail "wrong location for $case"
done
grep -F ':3:12: syntax error: expected expression' "$tmp/crlf.err" >/dev/null
# A standalone CR remains one horizontal whitespace byte, including at EOF.
printf 'machine m\nverify\r' > "$tmp/line.fsl"
if "$FSLC_BIN" "$tmp/line.fsl" 2> "$tmp/cr.err"; then fail 'standalone CR accepted'; fi
grep -F ':2:8: syntax error:' "$tmp/cr.err" >/dev/null
grep -Fx '  2 | verify?' "$tmp/cr.err" >/dev/null
grep -Fx '    |        ^' "$tmp/cr.err" >/dev/null

# Only the actual-run diagnostic is bounded; compare exact boundary output.
for count in 0 3 64 65; do
    printf 'machine m\nrun repeat %s { "a" }\nassert final false\n' "$count" > "$tmp/run.fsl"
    if "$FSLC_BIN" "$tmp/run.fsl" 2> "$tmp/run.err"; then fail "assertion accepted ($count)"; fi
    letters=$(printf '%*s' "$count" '' | tr ' ' a)
    if test "$count" -le 64; then
        grep -Fx "  Actual run: \"$letters\"" "$tmp/run.err" >/dev/null
        if grep -F 'Total inputs:' "$tmp/run.err" >/dev/null; then fail 'short run truncated'; fi
    else
        half=$(printf '%*s' 32 '' | tr ' ' a)
        grep -Fx "  Actual run: \"$half...$half\"" "$tmp/run.err" >/dev/null
        grep -Fx '  Total inputs: 65' "$tmp/run.err" >/dev/null
    fi
done
printf 'machine m\nrun repeat 100000 { "a" }\nassert final false\n' > "$tmp/run.fsl"
if "$FSLC_BIN" "$tmp/run.fsl" 2> "$tmp/run.err"; then fail 'large assertion accepted'; fi
grep -Fx '  Total inputs: 100000' "$tmp/run.err" >/dev/null
test "$(wc -c < "$tmp/run.err")" -lt 1000 || fail 'large assertion diagnostic too large'
cat > "$tmp/run.fsl" <<'FSL'
machine m
reg x : 0..1 = 0
run "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb" repeat 10000 { repeat 10 { "a" } } "cccccccccccccccccccccccccccccccc"
assert final 1 / x == 1
FSL
if "$FSLC_BIN" "$tmp/run.fsl" 2> "$tmp/run.err"; then fail 'evaluation accepted'; fi
grep -Fx '  Actual run: "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb...cccccccccccccccccccccccccccccccc"' "$tmp/run.err" >/dev/null
grep -Fx '  Total inputs: 100064' "$tmp/run.err" >/dev/null
grep -F 'evaluation error: division by zero' "$tmp/run.err" >/dev/null
test "$(wc -c < "$tmp/run.err")" -lt 1000 || fail 'diagnostic too large'
# A successful long run is still completely published.
printf 'machine longrun\nrun repeat 65 { "a" }\nassert final true\n' > "$tmp/run.fsl"
"$FSLC_BIN" "$tmp/run.fsl" 2> "$tmp/run.err" || fail 'successful run rejected'
printf '%s\n' a | awk '{for (i=0;i<65;i++) print}' > "$tmp/expected.inputs"
cmp "$tmp/expected.inputs" "$tmp/longrun.inputs" || fail 'published inputs truncated'

printf '%s\n' 'PASS: enhanced diagnostics integration tests'
