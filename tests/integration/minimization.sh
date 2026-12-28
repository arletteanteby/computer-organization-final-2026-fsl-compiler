#!/bin/sh
set -eu
: "${FSM_DIR:=../fsm}"
: "${FSM_BIN:=$FSM_DIR/fsm}"
: "${FSLC_BIN:=./fslc}"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

cat > "$tmp/simple.fsl" <<'FSL'
machine simple
match hit /a|b/
run "a"
assert final hit
FSL
"$FSLC_BIN" "$tmp/simple.fsl" > "$tmp/out" 2> "$tmp/err"
test ! -s "$tmp/err"
cat > "$tmp/expected.fsm" <<'EXPECTED'
0:a>1
0:b>2
1:a>3
1:b>3
2:a>3
2:b>3
3:a>3
3:b>3
EXPECTED
cat > "$tmp/expected.map" <<'EXPECTED'
0 hit=false
1 hit=true
2 hit=true
3 hit=false
EXPECTED
cat > "$tmp/expected.dot" <<'EXPECTED'
digraph fsm {
  0 [label="0\nhit=false"];
  1 [label="1\nhit=true"];
  2 [label="2\nhit=true"];
  3 [label="3\nhit=false"];
  0 -> 1 [label="a"];
  0 -> 2 [label="b"];
  1 -> 3 [label="a"];
  1 -> 3 [label="b"];
  2 -> 3 [label="a"];
  2 -> 3 [label="b"];
  3 -> 3 [label="a"];
  3 -> 3 [label="b"];
}
EXPECTED
printf 'a\n' > "$tmp/expected.inputs"
for ext in fsm inputs map dot; do cmp "$tmp/expected.$ext" "$tmp/simple.$ext"; done
"$FSLC_BIN" --minimize "$tmp/simple.fsl" > "$tmp/out" 2> "$tmp/err"
grep -Fx 'regex DFA hit: 4 -> 3 states (25.0% reduction)' "$tmp/err" >/dev/null
grep -Fx 'combined FSM: 3 states, 6 transitions' "$tmp/err" >/dev/null
"$FSM_BIN" "$tmp/simple.fsm" "$tmp/simple.inputs" > "$tmp/simulator"
grep -F 'finished successfully at state 1' "$tmp/simulator" >/dev/null
grep -Fx '1 hit=true' "$tmp/simple.map" >/dev/null

cat > "$tmp/suffix.fsl" <<'FSL'
machine suffix
match hit /.*(a|b)/
run "cab"
assert final hit
FSL
if "$FSLC_BIN" "$tmp/suffix.fsl" > "$tmp/out" 2> "$tmp/err"; then echo 'expected default transition limit' >&2; exit 1; fi
grep -F 'more than 100 transitions' "$tmp/err" >/dev/null
for ext in fsm inputs map dot; do test ! -e "$tmp/suffix.$ext"; done
"$FSLC_BIN" --minimize "$tmp/suffix.fsl" > "$tmp/out" 2> "$tmp/err"
grep -Fx 'regex DFA hit: 4 -> 2 states (50.0% reduction)' "$tmp/err" >/dev/null
grep -Fx 'combined FSM: 2 states, 52 transitions' "$tmp/err" >/dev/null
"$FSM_BIN" "$tmp/suffix.fsm" "$tmp/suffix.inputs" > "$tmp/simulator"
state=$(sed -n 's/.*finished successfully at state \([0-9][0-9]*\).*/\1/p' "$tmp/simulator")
test -n "$state"
grep -Fx "$state hit=true" "$tmp/suffix.map" >/dev/null
for ext in fsm inputs map dot; do cp "$tmp/suffix.$ext" "$tmp/saved.$ext"; done
if "$FSLC_BIN" "$tmp/suffix.fsl" > "$tmp/out" 2> "$tmp/err"; then echo 'default must not auto-minimize' >&2; exit 1; fi
for ext in fsm inputs map dot; do cmp "$tmp/saved.$ext" "$tmp/suffix.$ext"; done

cat > "$tmp/abc.fsl" <<'FSL'
machine abc
match hit /.*abc/
run "abc"
assert final hit
FSL
if "$FSLC_BIN" --minimize "$tmp/abc.fsl" > "$tmp/out" 2> "$tmp/err"; then echo 'expected minimized transition limit' >&2; exit 1; fi
grep -Fx 'regex DFA hit: 5 -> 4 states (20.0% reduction)' "$tmp/err" >/dev/null
grep -F 'more than 100 transitions' "$tmp/err" >/dev/null
if grep -F 'combined FSM:' "$tmp/err" >/dev/null; then echo 'unexpected partial FSM statistics' >&2; exit 1; fi
for ext in fsm inputs map dot; do test ! -e "$tmp/abc.$ext"; done

# Matchers influence handlers; compare the visible final configuration reached
# by the simulator in both modes for several input sequences, including empty.
for input in '' a b aa ab aba bbb aab; do
    for mode in default minimized; do
        mkdir -p "$tmp/$mode"
        cat > "$tmp/$mode/input.fsl" <<FSL
machine multi
match first /a|b/
match second /a*/
reg count : 0..2 = 0
on a { if first { count++ }; if second { count++ } }
on b { if first { count-- } }
run "$input"
assert final count >= 0
FSL
        if [ "$mode" = default ]; then "$FSLC_BIN" "$tmp/$mode/input.fsl" > "$tmp/out" 2> "$tmp/err"
        else "$FSLC_BIN" --minimize "$tmp/$mode/input.fsl" > "$tmp/out" 2> "$tmp/err"; fi
        "$FSM_BIN" "$tmp/$mode/multi.fsm" "$tmp/$mode/multi.inputs" > "$tmp/$mode/simulator"
        state=$(sed -n 's/.*finished successfully at state \([0-9][0-9]*\).*/\1/p' "$tmp/$mode/simulator")
        test -n "$state"
        sed -n "s/^$state //p" "$tmp/$mode/multi.map" > "$tmp/$mode/visible"
        test -s "$tmp/$mode/visible"
    done
    cmp "$tmp/default/visible" "$tmp/minimized/visible"
done
# Both modes reject the same false assertion.
sed 's/assert final count >= 0/assert final false/' "$tmp/default/input.fsl" > "$tmp/badassert.fsl"
for mode in default minimized; do
    if [ "$mode" = default ]; then
        if "$FSLC_BIN" "$tmp/badassert.fsl" > "$tmp/out" 2> "$tmp/err"; then exit 1; fi
    else
        if "$FSLC_BIN" --minimize "$tmp/badassert.fsl" > "$tmp/out" 2> "$tmp/err"; then exit 1; fi
    fi
    grep -F 'final assertion is false' "$tmp/err" >/dev/null
done

cat > "$tmp/plain.fsl" <<'FSL'
machine plain
reg x : 0..1 = 0
on a { x++ }
run "a"
assert final x == 1
FSL
"$FSLC_BIN" "$tmp/plain.fsl"
for ext in fsm inputs map dot; do cp "$tmp/plain.$ext" "$tmp/plain-before.$ext"; done
"$FSLC_BIN" --minimize "$tmp/plain.fsl" > "$tmp/out" 2> "$tmp/err"
for ext in fsm inputs map dot; do cmp "$tmp/plain-before.$ext" "$tmp/plain.$ext"; done
grep -Fx 'combined FSM: 2 states, 2 transitions' "$tmp/err" >/dev/null
if grep -F 'regex DFA ' "$tmp/err" >/dev/null; then exit 1; fi
for args in '' '--minimize' '--bad extra' '--minimize --bad'; do
    # Intentional splitting exercises invalid command-line argument counts.
    if "$FSLC_BIN" $args > "$tmp/out" 2> "$tmp/err"; then echo 'expected usage failure' >&2; exit 1; fi
    grep -F 'usage:' "$tmp/err" >/dev/null
done
printf '%s\n' 'PASS: optional DFA minimization integration tests'
