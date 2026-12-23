#!/bin/sh
set -eu
: "${FSM_DIR:=../fsm}"
: "${FSM_BIN:=$FSM_DIR/fsm}"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

./build/test/generate_turnstile > "$tmp/turnstile.fsm" 2> "$tmp/actual-state"
printf 'c\nc\np\n' > "$tmp/turnstile.inputs"
printf '0 0 1\n' > "$tmp/expected-state"
cmp "$tmp/expected-state" "$tmp/actual-state"
cmp "$FSM_DIR/tests/cases/turnstile.fsm" "$tmp/turnstile.fsm"
"$FSM_BIN" "$tmp/turnstile.fsm" "$tmp/turnstile.inputs" > "$tmp/simulator-output"
grep -Fx 'after 3 steps, state machine finished successfully at state 0' "$tmp/simulator-output" >/dev/null
printf '%s\n' 'PASS: generated turnstile matches simulator and expected final values.'
