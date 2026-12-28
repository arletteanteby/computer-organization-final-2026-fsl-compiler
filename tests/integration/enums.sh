#!/bin/sh
# Compare enum examples to their integer counterparts in isolated directories.
set -eu
compiler=${FSLC_BIN:-./fslc}
case "$compiler" in /*) ;; *) compiler="$(pwd)/${compiler#./}" ;; esac
simulator=${FSM_BIN:-../fsm/fsm}
case "$simulator" in /*) ;; *) simulator="$(pwd)/$simulator" ;; esac
tmp=$(mktemp -d "${TMPDIR:-/tmp}/fsl-enums.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
mkdir "$tmp/original" "$tmp/enum"
cp examples/desert.fsl examples/maasrot.fsl "$tmp/original/"
awk '
 /^const (FAITHFUL|COMPLAINING|SINNING|PUNISHED|REPENTING|FORGIVEN) = / { next }
 /^reg condition :/ { print "reg condition : {FAITHFUL, COMPLAINING, SINNING, PUNISHED, REPENTING, FORGIVEN} = FAITHFUL"; next }
 { print }
' examples/desert.fsl > "$tmp/enum/desert.fsl"
awk '
 /^const (BEFORE_TERUMAH|BEFORE_RISHON|BEFORE_LEVI_TERUMAH|BEFORE_SECOND_TITHE|FINISHED) = / { next }
 /^reg step :/ { print "reg step : {BEFORE_TERUMAH, BEFORE_RISHON, BEFORE_LEVI_TERUMAH, BEFORE_SECOND_TITHE, FINISHED} = BEFORE_TERUMAH"; next }
 /step\+\+/ { n++; if (n == 1) sub(/step\+\+/, "step = BEFORE_RISHON"); else if (n == 2) sub(/step\+\+/, "step = BEFORE_LEVI_TERUMAH"); else if (n == 3) sub(/step\+\+/, "step = BEFORE_SECOND_TITHE"); else sub(/step\+\+/, "step = FINISHED") }
 { print }
' examples/maasrot.fsl > "$tmp/enum/maasrot.fsl"
for machine in desert maasrot; do
    "$compiler" --pretty "$tmp/original/$machine.fsl"
    "$compiler" --pretty "$tmp/enum/$machine.fsl"
    cmp "$tmp/original/$machine.fsm" "$tmp/enum/$machine.fsm"
    cmp "$tmp/original/$machine.inputs" "$tmp/enum/$machine.inputs"
    "$simulator" "$tmp/enum/$machine.fsm" "$tmp/enum/$machine.inputs" > "$tmp/$machine.sim"
    if test "$machine" = desert; then
        grep -q 'after 12 steps, state machine finished successfully at state 4$' "$tmp/$machine.sim"
        test "$(wc -l < "$tmp/enum/$machine.fsm")" -eq 78
    else
        grep -q 'after 24 steps, state machine finished successfully at state 24$' "$tmp/$machine.sim"
        test "$(wc -l < "$tmp/enum/$machine.fsm")" -eq 100
    fi
    grep -q "$(test "$machine" = desert && printf 'condition=PUNISHED' || printf 'step=FINISHED')" "$tmp/enum/$machine.map"
    grep -q "$(test "$machine" = desert && printf 'condition=PUNISHED' || printf 'step=FINISHED')" "$tmp/enum/$machine.dot"
    grep -q "$(test "$machine" = desert && printf 'condition=PUNISHED' || printf 'step=FINISHED')" "$tmp/enum/$machine.pretty.dot"
    awk '
      { gsub(/condition=FAITHFUL/,"condition=0"); gsub(/condition=COMPLAINING/,"condition=1");
        gsub(/condition=SINNING/,"condition=2"); gsub(/condition=PUNISHED/,"condition=3");
        gsub(/condition=REPENTING/,"condition=4"); gsub(/condition=FORGIVEN/,"condition=5");
        gsub(/step=BEFORE_TERUMAH/,"step=0"); gsub(/step=BEFORE_RISHON/,"step=1");
        gsub(/step=BEFORE_LEVI_TERUMAH/,"step=2"); gsub(/step=BEFORE_SECOND_TITHE/,"step=3");
        gsub(/step=FINISHED/,"step=4"); print }
    ' "$tmp/enum/$machine.map" > "$tmp/$machine.map"
    cmp "$tmp/original/$machine.map" "$tmp/$machine.map"
    "$compiler" --minimize --pretty "$tmp/enum/$machine.fsl" > /dev/null 2>&1
    cmp "$tmp/original/$machine.fsm" "$tmp/enum/$machine.fsm"
done
cat > "$tmp/enum/mixed.fsl" <<'FSL'
machine mixed
reg engine : {OFF, ON} = OFF
reg alarm : {OFF, ON} = OFF
match seen /a+/
on a { engine = ON }
on b { if ON == engine && alarm != ON && seen == false { alarm = ON } }
run "ab"
assert final alarm == ON
FSL
"$compiler" --pretty --minimize "$tmp/enum/mixed.fsl" > /dev/null 2>&1
cp "$tmp/enum/mixed.pretty.dot" "$tmp/before.dot"
"$compiler" --minimize --pretty "$tmp/enum/mixed.fsl" > /dev/null 2>&1
cmp "$tmp/before.dot" "$tmp/enum/mixed.pretty.dot"
grep -q 'engine=ON' "$tmp/enum/mixed.map"
cp "$tmp/enum/mixed.map" "$tmp/before.map"
sed 's/engine = ON/engine = 1/' "$tmp/enum/mixed.fsl" > "$tmp/invalid.fsl"
cp "$tmp/invalid.fsl" "$tmp/enum/mixed.fsl"
if "$compiler" "$tmp/enum/mixed.fsl" > /dev/null 2>&1; then exit 1; fi
cmp "$tmp/before.map" "$tmp/enum/mixed.map"
cat > "$tmp/enum/limit.fsl" <<'FSL'
machine limit
reg x : {A, B, C, D} = A
match any /./
on a { if x == A { x = B } else { if x == B { x = C } else { x = D } } }
run "aaa"
FSL
if "$compiler" "$tmp/enum/limit.fsl" > "$tmp/limit.out" 2>&1; then exit 1; fi
grep -q '100 transitions' "$tmp/limit.out"
printf '%s\n' 'PASS: enum examples, symbolic output, flags and simulator'
