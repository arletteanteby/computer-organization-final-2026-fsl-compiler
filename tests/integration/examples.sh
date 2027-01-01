#!/bin/sh
# Test copies so generated outputs never enter the source examples directory.
set -eu
: "${FSM_DIR:=../fsm}"
: "${FSM_BIN:=$FSM_DIR/fsm}"
: "${FSLC_BIN:=./fslc}"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

# Check all output files, dimensions, graph shape, simulator result and map.
verify() {
    name=$1 states=$2 transitions=$3 expected=$4
    for ext in fsm inputs map dot; do test -f "$tmp/$name.$ext"; done
    test "$(wc -l < "$tmp/$name.map")" -eq "$states"
    test "$(wc -l < "$tmp/$name.fsm")" -eq "$transitions"
    test "$(awk '/^  [0-9]+ \[label=/{n++} END {print n+0}' "$tmp/$name.dot")" -eq "$states"
    test "$(awk '/ -> /{n++} END {print n+0}' "$tmp/$name.dot")" -eq "$transitions"
    # Every map state and transition must have its exact corresponding DOT line.
    awk '
        FILENAME == ARGV[1] {
            states[$1]=1; line="  " $1 " [label=\"" $1;
            for (i=2; i<=NF; i++) line=line "\\n" $i;
            line=line "\"];"; nodes[line]=1; next
        }
        FILENAME == ARGV[2] {
            split($0,a,/[:>]/); if (!(a[1] in states) || !(a[3] in states)) exit 1;
            line="  " a[1] " -> " a[3] " [label=\"" a[2] "\"];";
            edges[line]=1; next
        }
        $0 in nodes { delete nodes[$0]; next }
        $0 in edges { delete edges[$0]; next }
        END { for (line in nodes) exit 1; for (line in edges) exit 1 }
    ' "$tmp/$name.map" "$tmp/$name.fsm" "$tmp/$name.dot"
    "$FSM_BIN" "$tmp/$name.fsm" "$tmp/$name.inputs" > "$tmp/simulator"
    state=$(sed -n 's/.*finished successfully at state \([0-9][0-9]*\).*/\1/p' "$tmp/simulator")
    test -n "$state"
    grep -Fx "$state $expected" "$tmp/$name.map" >/dev/null
    if command -v dot >/dev/null 2>&1; then dot -Tsvg "$tmp/$name.dot" -o "$tmp/$name.svg"; test -s "$tmp/$name.svg"; fi
}

# Replace only the demonstration run/assertions in a temporary source copy.
variant() {
    name=$1 run=$2 assertion=$3
    awk '/^run /{exit} {print}' "examples/$name.fsl" > "$tmp/$name-variant.fsl"
    printf 'run %s\nassert final %s\n' "$run" "$assertion" >> "$tmp/$name-variant.fsl"
    "$FSLC_BIN" "$tmp/$name-variant.fsl" > "$tmp/out" 2> "$tmp/error"
}

cp examples/desert.fsl examples/shofar.fsl examples/maasrot.fsl "$tmp/"
"$FSLC_BIN" "$tmp/desert.fsl"
verify desert 6 78 'condition=PUNISHED'
grep -Fx 'after 12 steps, state machine finished successfully at state 4' "$tmp/simulator" >/dev/null
grep -Fx '4 condition=PUNISHED' "$tmp/desert.map" >/dev/null
test "$(tr -d '\n' < "$tmp/desert.inputs")" = 'hqmgprdlsidp'
# Check all 78 transitions against the approved event table. Columns are
# the resulting conditions from states 0 (faithful) through 5 (forgiven).
cat > "$tmp/desert-table" <<'TABLE'
h 1 1 2 3 4 1
w 1 1 2 3 4 1
m 0 0 2 3 4 0
q 0 0 2 3 4 0
g 2 2 2 3 2 2
s 2 2 2 3 2 2
k 2 2 2 3 2 2
p 0 1 3 3 4 3
r 0 4 4 4 4 5
i 0 1 4 4 4 5
d 0 1 2 3 5 5
l 0 1 2 3 4 0
f 0 0 2 3 0 0
TABLE
awk '
    BEGIN { ordinal["FAITHFUL"]=0; ordinal["COMPLAINING"]=1; ordinal["SINNING"]=2; ordinal["PUNISHED"]=3; ordinal["REPENTING"]=4; ordinal["FORGIVEN"]=5 }
    FILENAME == ARGV[1] { split($2, a, "="); if (!(a[2] in ordinal)) exit 1; condition[$1]=ordinal[a[2]]; next }
    FILENAME == ARGV[2] { for (i=0; i<6; i++) expected[$1,i]=$(i+2); next }
    { split($0, a, /[:>]/); key=a[2] SUBSEP condition[a[1]];
      if (!(key in expected) || condition[a[3]] != expected[key]) exit 1; count++ }
    END { if (count != 78) exit 1 }
' "$tmp/desert.map" "$tmp/desert-table" "$tmp/desert.fsm"
variant desert '"hgprdh"' 'condition == COMPLAINING'
verify desert 6 78 'condition=COMPLAINING'
variant desert '"grdg"' 'condition == SINNING'
verify desert 6 78 'condition=SINNING'
variant desert '"mmqq"' 'condition == FAITHFUL'
verify desert 6 78 'condition=FAITHFUL'
# Forgiveness can precede consequences: first reach FORGIVEN, then PUNISHED.
variant desert '"grd"' 'condition == FORGIVEN'
verify desert 6 78 'condition=FORGIVEN'
variant desert '"grdp"' 'condition == PUNISHED'
verify desert 6 78 'condition=PUNISHED'

"$FSLC_BIN" "$tmp/shofar.fsl"
verify shofar 9 27 'complete=true'
grep -Fx 'after 30 steps, state machine finished successfully at state 5' "$tmp/simulator" >/dev/null
test "$(tr -d '\n' < "$tmp/shofar.inputs")" = 'tsrttsrttsrttsttsttsttrttrttrt'
for ext in fsm inputs map dot; do cp "$tmp/shofar.$ext" "$tmp/shofar-default.$ext"; done
"$FSLC_BIN" --minimize "$tmp/shofar.fsl" 2> "$tmp/shofar-stats"
grep -Fx 'regex DFA complete: 9 -> 6 states (33.3% reduction)' "$tmp/shofar-stats" >/dev/null
grep -Fx 'combined FSM: 6 states, 18 transitions' "$tmp/shofar-stats" >/dev/null
verify shofar 6 18 'complete=true'
# Verify the quotient mapping over every transition and acceptance flag:
# default 3 and 6 merge; default 5, 7 and 8 merge.
awk '
    function minimized(s) { if (s == 6) return 3; if (s == 7 || s == 8) return 5; return s }
    FILENAME == ARGV[1] { split($0, a, /[:>]/); original[a[1],a[2]]=a[3]; next }
    { split($0, a, /[:>]/); reduced[a[1],a[2]]=a[3] }
    END {
        split("r s t", letters, " ");
        for (s=0; s<9; s++) for (i=1; i<=3; i++) {
            letter=letters[i]; target=original[s,letter];
            if (!((s SUBSEP letter) in original) ||
                !((minimized(s) SUBSEP letter) in reduced) ||
                minimized(target) != reduced[minimized(s),letter]) exit 1;
        }
    }
' "$tmp/shofar-default.fsm" "$tmp/shofar.fsm"
awk '
    function minimized(s) { if (s == 6) return 3; if (s == 7 || s == 8) return 5; return s }
    FILENAME == ARGV[1] { original[$1]=$2; next }
    { reduced[$1]=$2 }
    END { for (s=0; s<9; s++) if (original[s] != reduced[minimized(s)]) exit 1 }
' "$tmp/shofar-default.map" "$tmp/shofar.map"
# Check behavior for valid, incomplete, empty, and dead-state inputs in both modes.
for sequence in tsrt tst trt tsrttst; do
    variant shofar "\"$sequence\"" 'complete'
    verify shofar 9 27 'complete=true'
    "$FSLC_BIN" --minimize "$tmp/shofar-variant.fsl" 2> "$tmp/shofar-stats"
    verify shofar 6 18 'complete=true'
done
for sequence in '' t ts tsr tt ttst; do
    variant shofar "\"$sequence\"" '!complete'
    verify shofar 9 27 'complete=false'
    "$FSLC_BIN" --minimize "$tmp/shofar-variant.fsl" 2> "$tmp/shofar-stats"
    verify shofar 6 18 'complete=false'
done
# The original positive assertion must reject an incomplete combination.
awk '/^run /{exit} {print}' examples/shofar.fsl > "$tmp/shofar-invalid.fsl"
printf 'run "tsr"\nassert final complete\n' >> "$tmp/shofar-invalid.fsl"
if "$FSLC_BIN" "$tmp/shofar-invalid.fsl" > "$tmp/out" 2> "$tmp/error"; then
    echo 'incomplete shofar run unexpectedly accepted' >&2; exit 1
fi
grep -F 'final assertion is false' "$tmp/error" >/dev/null

"$FSLC_BIN" "$tmp/maasrot.fsl"
verify maasrot 25 100 'year=6 step=FINISHED grain=3969 kohen=149 levi=441 sheni=1764 ani=882'
grep -Fx 'after 24 steps, state machine finished successfully at state 24' "$tmp/simulator" >/dev/null
grep -Fx '24 year=6 step=FINISHED grain=3969 kohen=149 levi=441 sheni=1764 ani=882' "$tmp/maasrot.map" >/dev/null
test "$(tr -d '\n' < "$tmp/maasrot.inputs")" = 'trlmtrlmtrlmtrlmtrlmtrlm'
# At every reachable state, all inputs other than the next required action
# must be self-loops, including every input after the sixth year is finished.
awk '
    FILENAME == ARGV[1] { split($3,a,"="); step[$1]=a[2]; next }
    { split($0,a,/[:>]/); expected=(step[a[1]]=="BEFORE_TERUMAH" ? "t" : step[a[1]]=="BEFORE_RISHON" ? "r" : step[a[1]]=="BEFORE_LEVI_TERUMAH" ? "l" : step[a[1]]=="BEFORE_SECOND_TITHE" ? "m" : "");
      if (a[2] != expected && a[1] != a[3]) exit 1;
      if (a[2] == expected && a[1] == a[3]) exit 1; count++ }
    END { if (count != 100) exit 1 }
' "$tmp/maasrot.map" "$tmp/maasrot.fsm"
variant maasrot '"rml"' 'year == 1 && step == BEFORE_TERUMAH && grain == HARVEST'
verify maasrot 25 100 'year=1 step=BEFORE_TERUMAH grain=5000 kohen=0 levi=0 sheni=0 ani=0'
variant maasrot '"trl"' 'step == BEFORE_SECOND_TITHE && grain == 4410 && kohen == 149 && levi == 441'
verify maasrot 25 100 'year=1 step=BEFORE_SECOND_TITHE grain=4410 kohen=149 levi=441 sheni=0 ani=0'
variant maasrot 'repeat 3 { "trlm" }' 'year == 4 && ani == 441 && sheni == 882'
verify maasrot 25 100 'year=4 step=BEFORE_TERUMAH grain=5000 kohen=0 levi=0 sheni=882 ani=441'
variant maasrot 'repeat 7 { "trlm" }' 'step == FINISHED && grain == 3969 && ani == 882 && sheni == 1764'
verify maasrot 25 100 'year=6 step=FINISHED grain=3969 kohen=149 levi=441 sheni=1764 ani=882'

# Programs without matchers remain byte-identical in optimized mode.
for name in desert maasrot; do
    "$FSLC_BIN" "$tmp/$name.fsl"
    for ext in fsm inputs map dot; do cp "$tmp/$name.$ext" "$tmp/$name-default.$ext"; done
    "$FSLC_BIN" --minimize "$tmp/$name.fsl" 2> "$tmp/$name-stats"
    for ext in fsm inputs map dot; do cmp "$tmp/$name-default.$ext" "$tmp/$name.$ext"; done
done
printf '%s\n' 'PASS: original example machines and simulator'
