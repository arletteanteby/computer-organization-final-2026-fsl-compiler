#!/bin/sh
# Check the unmodified simulator against its supplied turnstile fixture.
set -eu

: "${FSM_DIR:=../fsm}"
: "${FSM_BIN:=$FSM_DIR/fsm}"

if [ ! -x "$FSM_BIN" ]; then
    printf 'Simulator is not executable: %s\n' "$FSM_BIN" >&2
    exit 1
fi

machine=$FSM_DIR/tests/cases/turnstile.fsm
inputs=$FSM_DIR/tests/cases/turnstile.inputs
if [ ! -r "$machine" ] || [ ! -r "$inputs" ]; then
    printf 'Simulator turnstile fixtures not found under: %s\n' "$FSM_DIR" >&2
    exit 1
fi

if ! output=$("$FSM_BIN" "$machine" "$inputs"); then
    printf '%s\n' 'Simulator turnstile run failed.' >&2
    exit 1
fi

if ! printf '%s\n' "$output" | grep -Fx 'after 3 steps, state machine finished successfully at state 0' >/dev/null; then
    printf '%s\n' 'Simulator turnstile ended unexpectedly:' "$output" >&2
    exit 1
fi
printf '%s\n' 'PASS: simulator turnstile ends in state 0 after 3 steps.'
