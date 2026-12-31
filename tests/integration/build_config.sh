#!/bin/sh
# Configuration switches invalidate generated binaries, so run this suite
# separately from make check and restore the default before returning.
set -eu
repo=$(pwd)
tmp=$(mktemp -d)
cleanup() { make -s >/dev/null || :; rm -rf "$tmp"; }
trap cleanup EXIT HUP INT TERM
fail() { echo "build configuration: $*" >&2; exit 1; }
for invalid in '' 0 -1 4097 abc 1.5 999999999999999999999999999999; do
    if make "MAX_TRANSITIONS=$invalid" -n > "$tmp/out" 2> "$tmp/error"; then fail "accepted '$invalid'"; fi
    grep -F 'MAX_TRANSITIONS must be an integer from 1 through 4096' "$tmp/error" >/dev/null
done
# The lower bound is supported, including leading-zero decimal spellings.
make MAX_TRANSITIONS=0001 > "$tmp/build"
make MAX_TRANSITIONS=1 build/test/test_parser > "$tmp/build"
grep -F -- '-DFSM_MAX_TRANSITIONS=1' "$tmp/build" >/dev/null
printf 'machine one\non a {}\non b {}\n' > "$tmp/one.fsl"
if ./fslc "$tmp/one.fsl" 2> "$tmp/error"; then fail 'limit 1 was not applied'; fi
grep -F 'machine needs more than 1 transitions' "$tmp/error" >/dev/null
grep -Fx '  Configured transition limit: 1' "$tmp/error" >/dev/null
# 26 wildcard letters lead to 130 transitions; do not use the 100-limit simulator.
cat > "$tmp/wild.fsl" <<'FSL'
machine wildcard
match seen /.*abc/
run "abc"
verify reachable seen
FSL
make MAX_TRANSITIONS=1000 > "$tmp/build"
grep -F -- '-DFSM_MAX_TRANSITIONS=1000' "$tmp/build" >/dev/null
test ! -e build/test/test_parser || fail 'old test binary survived configuration switch'
make MAX_TRANSITIONS=1000 build/test/test_parser > "$tmp/build"
grep -F -- '-DFSM_MAX_TRANSITIONS=1000' "$tmp/build" >/dev/null
./build/test/test_parser >/dev/null
./fslc --pretty --highlight --trace-source "$tmp/wild.fsl" 2> "$tmp/trace"
test "$(wc -l < "$tmp/wildcard.fsm" | tr -d ' ')" -eq 130
awk -F '[:>]' 'BEGIN {a="abcdefghijklmnopqrstuvwxyz"} {if ($1 != int((NR-1)/26) || $2 != substr(a,(NR-1)%26+1,1)) exit 1} END {if (NR != 130) exit 1}' "$tmp/wildcard.fsm" || fail 'wildcard order or alphabet changed'
cp "$tmp/wildcard.fsm" "$tmp/wild.saved"
./fslc "$tmp/wild.fsl"
cmp "$tmp/wild.saved" "$tmp/wildcard.fsm"
make -q MAX_TRANSITIONS=1000 || fail 'unchanged configuration triggered rebuild'
make > "$tmp/build"
grep -F -- '-DFSM_MAX_TRANSITIONS=100' "$tmp/build" >/dev/null
test ! -e build/test/test_parser || fail 'extended test binary survived default switch'
make build/test/test_parser > "$tmp/build"
grep -F -- '-DFSM_MAX_TRANSITIONS=100' "$tmp/build" >/dev/null
./build/test/test_parser >/dev/null
if ./fslc "$tmp/wild.fsl" 2> "$tmp/error"; then fail 'default did not restore 100'; fi
grep -F 'machine needs more than 100 transitions' "$tmp/error" >/dev/null
grep -Fx '  Alphabet size: 26' "$tmp/error" >/dev/null
grep -Fx '  Reachable states discovered: 5' "$tmp/error" >/dev/null
grep -Fx '  Minimum transitions for discovered states: 130' "$tmp/error" >/dev/null
grep -Fx '  Configured transition limit: 100' "$tmp/error" >/dev/null
cmp "$tmp/wild.saved" "$tmp/wildcard.fsm"
make -q || fail 'default configuration is not up to date'
# Exercise the approved maximum with ASan/UBSan and all output scratch arrays.
make MAX_TRANSITIONS=4096 sanitize > "$tmp/build"
grep -F -- '-DFSM_MAX_TRANSITIONS=4096' "$tmp/build" >/dev/null
cat > "$tmp/max.fsl" <<'FSL'
machine maximum
reg x : 0..4095 = 0
on a { x++ }
run "a"
assert final x == 1
FSL
"$repo/build/sanitize/fslc" --pretty --highlight --trace-source "$tmp/max.fsl" 2> "$tmp/max.trace"
test "$(wc -l < "$tmp/maximum.fsm" | tr -d ' ')" -eq 4096
awk -F '[:>]' '{if ($1 != NR-1 || $2 != "a" || $3 != NR%4096) exit 1} END {if (NR != 4096) exit 1}' "$tmp/maximum.fsm" || fail 'maximum transition order changed'
grep -Fx '4095 x=4095' "$tmp/maximum.map" >/dev/null
# One more state exceeds the maximum and preserves the previously emitted files.
cat > "$tmp/too-many.fsl" <<'FSL'
machine maximum
reg x : 0..4096 = 0
on a { x++ }
run "a"
FSL
cp "$tmp/maximum.fsm" "$tmp/max.saved"
if "$repo/build/sanitize/fslc" "$tmp/too-many.fsl" 2> "$tmp/error"; then fail '4097 transitions accepted'; fi
grep -Fx '  Minimum transitions for discovered states: 4097' "$tmp/error" >/dev/null
grep -Fx '  Configured transition limit: 4096' "$tmp/error" >/dev/null
cmp "$tmp/max.saved" "$tmp/maximum.fsm"
make > "$tmp/build"
grep -F -- '-DFSM_MAX_TRANSITIONS=100' "$tmp/build" >/dev/null
make -q || fail 'restored default is not up to date'
printf '%s\n' 'PASS: transition configuration switching and sanitized maximum'
