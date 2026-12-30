#!/bin/sh
set -eu
: "${FSM_DIR:=../fsm}"
: "${FSM_BIN:=$FSM_DIR/fsm}"
: "${FSLC_BIN:=./fslc}"
: "${FSLC_FAULT_BIN:=./build/test/fslc_fault}"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

cat > "$tmp/input.fsl" <<'EOF'
machine turnstile
reg credit : 0..1 = 0
reg locked : bool = true
on c { if credit == 1 { locked = false; credit = 0 } else { credit = credit + 1 } }
on p { locked = true }
run "c" repeat 1 { "c" repeat 1 { "p" } }
assert final credit == 0 && locked == true
EOF
"$FSLC_BIN" "$tmp/input.fsl"
cmp "$FSM_DIR/tests/cases/turnstile.fsm" "$tmp/turnstile.fsm"
printf 'c\nc\np\n' > "$tmp/expected.inputs"
cmp "$tmp/expected.inputs" "$tmp/turnstile.inputs"
cat > "$tmp/expected.map" <<'EOF'
0 credit=0 locked=true
1 credit=1 locked=true
2 credit=0 locked=false
3 credit=1 locked=false
EOF
cmp "$tmp/expected.map" "$tmp/turnstile.map"
cat > "$tmp/expected.dot" <<'EOF'
digraph fsm {
  0 [label="0\ncredit=0\nlocked=true"];
  1 [label="1\ncredit=1\nlocked=true"];
  2 [label="2\ncredit=0\nlocked=false"];
  3 [label="3\ncredit=1\nlocked=false"];
  0 -> 1 [label="c"];
  0 -> 0 [label="p"];
  1 -> 2 [label="c"];
  1 -> 1 [label="p"];
  2 -> 3 [label="c"];
  2 -> 0 [label="p"];
  3 -> 2 [label="c"];
  3 -> 1 [label="p"];
}
EOF
cmp "$tmp/expected.dot" "$tmp/turnstile.dot"
"$FSM_BIN" "$tmp/turnstile.fsm" "$tmp/turnstile.inputs" > "$tmp/simulator"
grep -Fx 'after 3 steps, state machine finished successfully at state 0' "$tmp/simulator" >/dev/null
grep -Fx '0 credit=0 locked=true' "$tmp/turnstile.map" >/dev/null

# Match values advance before handlers and runs follow the generated machine.
cat > "$tmp/matcher.fsl" <<'EOF'
machine matcher
match seen /ab/
reg flag : bool = false
on b { if seen { flag = true } }
run "ab"
assert final seen && flag
EOF
"$FSLC_BIN" "$tmp/matcher.fsl"
"$FSM_BIN" "$tmp/matcher.fsm" "$tmp/matcher.inputs" > "$tmp/matcher.simulator"
matcher_state=$(sed -n 's/.*finished successfully at state \([0-9][0-9]*\).*/\1/p' "$tmp/matcher.simulator")
test -n "$matcher_state"
grep -Fx "$matcher_state seen=true flag=true" "$tmp/matcher.map" >/dev/null
# Two different matcher progress states have identical visible values.
test "$(grep -c 'seen=false flag=false$' "$tmp/matcher.map")" -ge 2

# Invalid patterns must not replace existing output files.
cp "$tmp/matcher.fsm" "$tmp/matcher.saved"
sed 's@/ab/@/a|/@' "$tmp/matcher.fsl" > "$tmp/matcher-invalid.fsl"
if "$FSLC_BIN" "$tmp/matcher-invalid.fsl" > "$tmp/out" 2> "$tmp/error"; then
    echo 'expected malformed pattern failure' >&2; exit 1
fi
grep -F 'expected pattern atom' "$tmp/error" >/dev/null
cmp "$tmp/matcher.saved" "$tmp/matcher.fsm"

# Named constants must produce exactly the same files as literal expressions.
mkdir "$tmp/constants" "$tmp/literals"
cat > "$tmp/constants/input.fsl" <<'EOF'
machine equivalent
const ONE = 1
const STEP = ONE + ONE
const ENABLED = STEP == 2
reg count : 0..3 = STEP
reg flag : bool = ENABLED
on a { count = count + STEP; flag = ENABLED }
run "a"
assert final count == 0 && flag == ENABLED
EOF
cat > "$tmp/literals/input.fsl" <<'EOF'
machine equivalent
reg count : 0..3 = 2
reg flag : bool = true
on a { count = count + 2; flag = true }
run "a"
assert final count == 0 && flag == true
EOF
"$FSLC_BIN" "$tmp/constants/input.fsl"
"$FSLC_BIN" "$tmp/literals/input.fsl"
for ext in fsm inputs map dot; do cmp "$tmp/constants/equivalent.$ext" "$tmp/literals/equivalent.$ext"; done
"$FSM_BIN" "$tmp/constants/equivalent.fsm" "$tmp/constants/equivalent.inputs" > "$tmp/constants.simulator"
constant_state=$(sed -n 's/.*finished successfully at state \([0-9][0-9]*\).*/\1/p' "$tmp/constants.simulator")
test -n "$constant_state"
grep -Fx "$constant_state count=0 flag=true" "$tmp/constants/equivalent.map" >/dev/null
cp "$tmp/constants/equivalent.fsm" "$tmp/constants/saved.fsm"
sed 's/const STEP = ONE + ONE/const STEP = MISSING/' "$tmp/constants/input.fsl" > "$tmp/constants/invalid.fsl"
if "$FSLC_BIN" "$tmp/constants/invalid.fsl" > "$tmp/out" 2> "$tmp/error"; then
    echo 'expected constant validation failure' >&2; exit 1
fi
grep -F 'undeclared register' "$tmp/error" >/dev/null
cmp "$tmp/constants/saved.fsm" "$tmp/constants/equivalent.fsm"

# Existing programs may still use 'const' as an identifier.
cat > "$tmp/contextual.fsl" <<'EOF'
machine const
reg const : 0..1 = 0
on a { const = const + 1 }
run "a"
assert final const == 1
EOF
"$FSLC_BIN" "$tmp/contextual.fsl"

# Compound updates must generate the same files as explicit assignments.
mkdir "$tmp/compound" "$tmp/explicit"
cat > "$tmp/compound/input.fsl" <<'EOF'
machine updates
const STEP = 1
reg count : 2..4 = 4
on a { count += STEP }
on b { count -= STEP }
run "aba"
assert final count == 2
EOF
cat > "$tmp/explicit/input.fsl" <<'EOF'
machine updates
const STEP = 1
reg count : 2..4 = 4
on a { count = count + STEP }
on b { count = count - STEP }
run "aba"
assert final count == 2
EOF
"$FSLC_BIN" "$tmp/compound/input.fsl"
"$FSLC_BIN" "$tmp/explicit/input.fsl"
for ext in fsm inputs map dot; do cmp "$tmp/compound/updates.$ext" "$tmp/explicit/updates.$ext"; done
"$FSM_BIN" "$tmp/compound/updates.fsm" "$tmp/compound/updates.inputs" > "$tmp/updates.simulator"
update_state=$(sed -n 's/.*finished successfully at state \([0-9][0-9]*\).*/\1/p' "$tmp/updates.simulator")
test -n "$update_state"
grep -Fx "$update_state count=2" "$tmp/compound/updates.map" >/dev/null
for ext in fsm inputs map dot; do cp "$tmp/compound/updates.$ext" "$tmp/compound/saved.$ext"; done
sed 's/count += STEP/count += true/' "$tmp/compound/input.fsl" > "$tmp/compound/invalid.fsl"
if "$FSLC_BIN" "$tmp/compound/invalid.fsl" > "$tmp/out" 2> "$tmp/error"; then
    echo 'expected compound assignment type failure' >&2; exit 1
fi
grep -F 'compound assignment requires integer operands' "$tmp/error" >/dev/null
for ext in fsm inputs map dot; do cmp "$tmp/compound/saved.$ext" "$tmp/compound/updates.$ext"; done

# Increment/decrement match both explicit and compound updates.
mkdir "$tmp/inc" "$tmp/inc-explicit" "$tmp/inc-compound"
cat > "$tmp/inc/input.fsl" <<'EOF'
machine steps
reg count : 2..4 = 4
on a { count++ }
on b { count-- }
on c { count++; count++; count-- }
run "abc"
assert final count == 2
EOF
cat > "$tmp/inc-explicit/input.fsl" <<'EOF'
machine steps
reg count : 2..4 = 4
on a { count = count + 1 }
on b { count = count - 1 }
on c { count = count + 1; count = count + 1; count = count - 1 }
run "abc"
assert final count == 2
EOF
cat > "$tmp/inc-compound/input.fsl" <<'EOF'
machine steps
reg count : 2..4 = 4
on a { count += 1 }
on b { count -= 1 }
on c { count += 1; count += 1; count -= 1 }
run "abc"
assert final count == 2
EOF
for directory in inc inc-explicit inc-compound; do "$FSLC_BIN" "$tmp/$directory/input.fsl"; done
for ext in fsm inputs map dot; do
    cmp "$tmp/inc/steps.$ext" "$tmp/inc-explicit/steps.$ext"
    cmp "$tmp/inc/steps.$ext" "$tmp/inc-compound/steps.$ext"
done
"$FSM_BIN" "$tmp/inc/steps.fsm" "$tmp/inc/steps.inputs" > "$tmp/inc.simulator"
inc_state=$(sed -n 's/.*finished successfully at state \([0-9][0-9]*\).*/\1/p' "$tmp/inc.simulator")
test -n "$inc_state"
grep -Fx "$inc_state count=2" "$tmp/inc/steps.map" >/dev/null
for ext in fsm inputs map dot; do cp "$tmp/inc/steps.$ext" "$tmp/inc/saved.$ext"; done
sed 's/reg count : 2..4 = 4/reg count : bool = false/' "$tmp/inc/input.fsl" > "$tmp/inc/invalid.fsl"
if "$FSLC_BIN" "$tmp/inc/invalid.fsl" > "$tmp/out" 2> "$tmp/error"; then
    echo 'expected invalid increment target failure' >&2; exit 1
fi
grep -F 'compound assignment requires integer operands' "$tmp/error" >/dev/null
for ext in fsm inputs map dot; do cmp "$tmp/inc/saved.$ext" "$tmp/inc/steps.$ext"; done

# Additional arithmetic, constants, update shorthands, and regex work together.
mkdir "$tmp/arithmetic" "$tmp/arithmetic-explicit"
cat > "$tmp/arithmetic/input.fsl" <<'EOF'
machine arithmetic
const FACTOR = 1 + 1
match seen /a*/
reg x : 0..5 = 4
on a { x *= FACTOR; x /= 2; x %= 3; x++ }
on b { x = (x + 1) * 2 % 6 }
run "ab"
assert final x == 0 && !seen
EOF
cat > "$tmp/arithmetic-explicit/input.fsl" <<'EOF'
machine arithmetic
match seen /a*/
reg x : 0..5 = 4
on a { x = x * 2; x = x / 2; x = x % 3; x = x + 1 }
on b { x = (x + 1) * 2 % 6 }
run "ab"
assert final x == 0 && !seen
EOF
"$FSLC_BIN" "$tmp/arithmetic/input.fsl"
"$FSLC_BIN" "$tmp/arithmetic-explicit/input.fsl"
for ext in fsm inputs map dot; do cmp "$tmp/arithmetic/arithmetic.$ext" "$tmp/arithmetic-explicit/arithmetic.$ext"; done
"$FSM_BIN" "$tmp/arithmetic/arithmetic.fsm" "$tmp/arithmetic/arithmetic.inputs" > "$tmp/arithmetic.simulator"
arithmetic_state=$(sed -n 's/.*finished successfully at state \([0-9][0-9]*\).*/\1/p' "$tmp/arithmetic.simulator")
test -n "$arithmetic_state"
grep -Fx "$arithmetic_state seen=false x=0" "$tmp/arithmetic/arithmetic.map" >/dev/null
for ext in fsm inputs map dot; do cp "$tmp/arithmetic/arithmetic.$ext" "$tmp/arithmetic/saved.$ext"; done
sed 's/x \/= 2/x \/= 0/' "$tmp/arithmetic/input.fsl" > "$tmp/arithmetic/invalid.fsl"
if "$FSLC_BIN" "$tmp/arithmetic/invalid.fsl" > "$tmp/out" 2> "$tmp/error"; then
    echo 'expected division by zero failure' >&2; exit 1
fi
grep -F 'division by zero' "$tmp/error" >/dev/null
for ext in fsm inputs map dot; do cmp "$tmp/arithmetic/saved.$ext" "$tmp/arithmetic/arithmetic.$ext"; done

# A failed assertion must preserve all existing outputs.
for ext in fsm inputs map dot; do cp "$tmp/turnstile.$ext" "$tmp/saved.$ext"; done
sed 's/assert final credit == 0/assert final credit == 1/' "$tmp/input.fsl" > "$tmp/invalid.fsl"
if "$FSLC_BIN" "$tmp/invalid.fsl" > "$tmp/out" 2> "$tmp/error"; then echo 'expected assertion failure' >&2; exit 1; fi
grep -F 'final assertion is false' "$tmp/error" >/dev/null
for ext in fsm inputs map dot; do cmp "$tmp/saved.$ext" "$tmp/turnstile.$ext"; done
"$FSLC_BIN" "$tmp/input.fsl"
for ext in fsm inputs map dot; do cmp "$tmp/saved.$ext" "$tmp/turnstile.$ext"; done

# Fail the second installation after all four backups have been made.
if FSL_TEST_FAIL_RENAME=6 "$FSLC_FAULT_BIN" "$tmp/input.fsl" > "$tmp/out" 2> "$tmp/error"; then
    echo 'expected installation failure' >&2; exit 1
fi
grep -F 'cannot install output file' "$tmp/error" >/dev/null
for ext in fsm inputs map dot; do cmp "$tmp/saved.$ext" "$tmp/turnstile.$ext"; done
if find "$tmp" -name '*.fslc-stage.*' -o -name '*.fslc-backup.*' | grep . >/dev/null; then
    echo 'unexpected staging or backup file' >&2; exit 1
fi

# Temporary path allocation and file creation failures are classified
# independently, both during staging and after an earlier backup was made.
for role in stage backup; do
    for failure in alloc create; do
        if test "$failure" = alloc; then
            setting=FSL_TEST_TEMP_ALLOC; category='memory allocation failure';
            message="out of memory building output $role path"
            if test "$role" = stage; then message='out of memory building output staging path'; fi
        else
            setting=FSL_TEST_TEMP_CREATE; category='output error';
            if test "$role" = stage; then message='cannot create output staging file'
            else message='cannot create output backup'; fi
        fi
        if env "$setting=$role:2" "$FSLC_FAULT_BIN" "$tmp/input.fsl" > "$tmp/out" 2> "$tmp/error"; then
            echo "expected temporary $role $failure failure" >&2; exit 1
        fi
        grep -F "$category: $message" "$tmp/error" >/dev/null
        for ext in fsm inputs map dot; do cmp "$tmp/saved.$ext" "$tmp/turnstile.$ext"; done
        if find "$tmp" -name '*.fslc-stage.*' -o -name '*.fslc-backup.*' | grep . >/dev/null; then
            echo 'unexpected temporary after injected failure' >&2; exit 1
        fi
    done
done

# A secondary restore error must not replace the allocation failure.
mkdir "$tmp/alloc-recovery"
cp "$tmp/input.fsl" "$tmp/alloc-recovery/input.fsl"
"$FSLC_BIN" "$tmp/alloc-recovery/input.fsl"
cp "$tmp/alloc-recovery/turnstile.fsm" "$tmp/alloc-recovery/expected.fsm"
if FSL_TEST_TEMP_ALLOC=backup:2 FSL_TEST_FAIL_RENAME=2 "$FSLC_FAULT_BIN" "$tmp/alloc-recovery/input.fsl" > "$tmp/out" 2> "$tmp/error"; then
    echo 'expected allocation and rollback failure' >&2; exit 1
fi
grep -F 'memory allocation failure: out of memory building output backup path' "$tmp/error" >/dev/null
grep -F 'recovery incomplete' "$tmp/error" >/dev/null
cmp "$tmp/alloc-recovery/expected.fsm" "$tmp/alloc-recovery/turnstile.fsm.fslc-backup.0"
rm "$tmp/alloc-recovery/turnstile.fsm.fslc-backup.0"

# Failed restoration retains the original in a named recovery file.
mkdir "$tmp/recovery"
cp "$tmp/input.fsl" "$tmp/recovery/input.fsl"
for ext in fsm inputs map dot; do cp "$tmp/saved.$ext" "$tmp/recovery/turnstile.$ext"; done
if FSL_TEST_FAIL_RENAME=6,8 "$FSLC_FAULT_BIN" "$tmp/recovery/input.fsl" > "$tmp/out" 2> "$tmp/error"; then
    echo 'expected recovery failure' >&2; exit 1
fi
grep -F 'recovery copy retained at' "$tmp/error" >/dev/null
cmp "$tmp/saved.inputs" "$tmp/recovery/turnstile.inputs.fslc-backup.0"
for ext in fsm map dot; do cmp "$tmp/saved.$ext" "$tmp/recovery/turnstile.$ext"; done

# Empty run, no run, zero repeats, and oversized repeat counts.
cat > "$tmp/empty.fsl" <<'EOF'
machine empty
run repeat 1000000000 { "" } ""
assert final true
EOF
"$FSLC_BIN" "$tmp/empty.fsl"
test ! -s "$tmp/empty.inputs"
cat > "$tmp/norun.fsl" <<'EOF'
machine norun
EOF
"$FSLC_BIN" "$tmp/norun.fsl"
test ! -s "$tmp/norun.inputs"
cat > "$tmp/too_big.fsl" <<'EOF'
machine too_big
run repeat 999999999999999999999999999999999 { "a" }
EOF
if "$FSLC_BIN" "$tmp/too_big.fsl" > "$tmp/out" 2> "$tmp/error"; then echo 'expected oversized repeat failure' >&2; exit 1; fi
grep -F 'repeat count is too large' "$tmp/error" >/dev/null
test ! -e "$tmp/too_big.fsm"

# Compile-time errors do not publish any files in a fresh directory.
mkdir "$tmp/errors"
cat > "$tmp/errors/bad.fsl" <<'EOF'
machine bad
reg flag : bool = 1
EOF
if "$FSLC_BIN" "$tmp/errors/bad.fsl" > "$tmp/out" 2> "$tmp/error"; then echo 'expected type failure' >&2; exit 1; fi
grep -F 'initial value has the wrong type' "$tmp/error" >/dev/null
for ext in fsm inputs map dot; do test ! -e "$tmp/errors/bad.$ext"; done

cat > "$tmp/errors/overflow.fsl" <<'EOF'
machine overflow
reg x : 0..100 = 0
on a { x = x + 1 }
EOF
if "$FSLC_BIN" "$tmp/errors/overflow.fsl" > "$tmp/out" 2> "$tmp/error"; then echo 'expected transition limit failure' >&2; exit 1; fi
grep -F 'more than 100 transitions' "$tmp/error" >/dev/null
for ext in fsm inputs map dot; do test ! -e "$tmp/errors/overflow.$ext"; done

# A source file whose name conflicts with an output must remain unchanged.
cat > "$tmp/source.fsm" <<'EOF'
machine source
EOF
cp "$tmp/source.fsm" "$tmp/source.saved"
if "$FSLC_BIN" "$tmp/source.fsm" > "$tmp/out" 2> "$tmp/error"; then echo 'expected source path conflict' >&2; exit 1; fi
grep -F 'output path would overwrite the source file' "$tmp/error" >/dev/null
cmp "$tmp/source.saved" "$tmp/source.fsm"

# A source symlink pointing to an output must not lose the source contents.
cat > "$tmp/alias.fsm" <<'EOF'
machine alias
EOF
ln -s alias.fsm "$tmp/alias.fsl"
cp "$tmp/alias.fsm" "$tmp/alias.saved"
if "$FSLC_BIN" "$tmp/alias.fsl" > "$tmp/out" 2> "$tmp/error"; then echo 'expected source alias conflict' >&2; exit 1; fi
grep -F 'refusing possible source alias' "$tmp/error" >/dev/null
cmp "$tmp/alias.saved" "$tmp/alias.fsm"

# Existing directories are not moved or replaced by output publication.
mkdir "$tmp/directory.dot"
cat > "$tmp/directory.fsl" <<'EOF'
machine directory
EOF
if "$FSLC_BIN" "$tmp/directory.fsl" > "$tmp/out" 2> "$tmp/error"; then echo 'expected directory output failure' >&2; exit 1; fi
test -d "$tmp/directory.dot"
test ! -e "$tmp/directory.fsm"
test ! -e "$tmp/directory.inputs"
test ! -e "$tmp/directory.map"
printf '%s\n' 'PASS: compiler output, assertions, simulator, and rollback integration tests'
