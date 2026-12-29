#!/bin/sh
set -eu
: "${FSLC_BIN:=./fslc}"
: "${FSM_BIN:=../fsm/fsm}"
: "${FSLC_FAULT_BIN:=./build/test/fslc_fault}"
case "$FSLC_BIN" in /*) ;; *) FSLC_BIN="$(pwd)/${FSLC_BIN#./}" ;; esac
tmp=$(mktemp -d "${TMPDIR:-/tmp}/fsl-highlight.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cp examples/desert.fsl examples/shofar.fsl examples/maasrot.fsl "$tmp/"

# Expand every edge label and compare its exact count with the simulator's
# independently reported transitions; also verify every state and final ID.
verify_graph() {
    name=$1
    "$FSM_BIN" "$tmp/$name.fsm" "$tmp/$name.inputs" > "$tmp/simulator"
    sed -n 's/.*input \([a-z]\) transitions FSM from state \([0-9][0-9]*\) to state \([0-9][0-9]*\).*/\2:\1>\3/p' "$tmp/simulator" > "$tmp/sim-path"
    final=$(sed -n 's/.*finished successfully at state \([0-9][0-9]*\).*/\1/p' "$tmp/simulator")
    awk -v final="$final" '
      BEGIN { visited[0]=1 }
      FILENAME==ARGV[1] { expected[$0]=1; expected_count++; next }
      FILENAME==ARGV[2] { split($0,a,/[:>]/); observed[$0]++; visited[a[1]]=visited[a[3]]=1; steps++; next }
      FILENAME==ARGV[3] {
        if (index($0,"Inputs processed:")>0) summary=$0;
        if ($0 ~ /^  [0-9]+ \[label=/) {
          id=$1; if (id in nodes) exit 1; nodes[id]=1;
          if (id in visited) { if (index($0,"[visited") == 0) exit 1 }
          else if (index($0,"[unvisited]")==0) exit 1;
          if ((id==final) != (index($0,", final]")>0)) exit 1;
        }
        if ($0 ~ /^  [0-9]+ -> [0-9]+ \[label=/) {
          from=$1; to=$3; label=$0; sub(/^.*\[label="/,"",label); sub(/".*/,"",label);
          n=split(label,items,/, /); previous="";
          for(i=1;i<=n;i++) {
            split(items[i],v," "); key=from ":" v[1] ">" to;
            if (!(key in expected) || key in seen || (previous!="" && v[1]<=previous)) exit 1;
            count=0; if (v[2] != "") { if (v[2] !~ /^x[1-9][0-9]*$/) exit 1; count=substr(v[2],2)+0 }
            if (count != ((key in observed) ? observed[key] : 0)) exit 1;
            if (count && (!(from in visited) || !(to in visited))) exit 1;
            seen[key]=1; previous=v[1]; expanded++; sum+=count;
          }
        }
      }
      END {
        for(k in expected) if (!(k in seen)) exit 1;
        for(k in nodes) state_count++;
        for(k in visited) visited_count++;
        for(k in observed) distinct++;
        s=sprintf("Inputs processed: %d | States visited: %d / %d (%.1f%%) | Distinct transitions executed: %d / %d (%.1f%%) | Final state: %d", steps,visited_count,state_count,100*visited_count/state_count,distinct,expected_count,expected_count ? 100*distinct/expected_count : 0,final);
        if (expanded != expected_count || sum != steps || !(final in nodes) || !index(summary,s)) exit 1
      }
    ' "$tmp/$name.fsm" "$tmp/sim-path" "$tmp/$name.highlight.dot"
}

for name in desert shofar maasrot; do
    "$FSLC_BIN" --pretty --trace "$tmp/$name.fsl" 2> "$tmp/trace.before"
    for ext in fsm inputs map dot pretty.dot; do cp "$tmp/$name.$ext" "$tmp/before.$ext"; done
    test ! -e "$tmp/$name.highlight.dot"
    "$FSLC_BIN" --pretty --trace --highlight "$tmp/$name.fsl" 2> "$tmp/trace.after"
    cmp "$tmp/trace.before" "$tmp/trace.after"
    for ext in fsm inputs map dot pretty.dot; do cmp "$tmp/before.$ext" "$tmp/$name.$ext"; done
    verify_graph "$name"
    cp "$tmp/$name.highlight.dot" "$tmp/repeat.dot"
    "$FSLC_BIN" --highlight --pretty "$tmp/$name.fsl"
    cmp "$tmp/repeat.dot" "$tmp/$name.highlight.dot"
    "$FSLC_BIN" --highlight "$tmp/$name.fsl"
    cmp "$tmp/before.pretty.dot" "$tmp/$name.pretty.dot"
    if command -v dot >/dev/null 2>&1; then dot -Tsvg "$tmp/$name.highlight.dot" -o "$tmp/$name.svg"; fi
done
grep -F 'Inputs processed: 12 | States visited: 6 / 6 (100.0%) | Distinct transitions executed: 11 / 78 (14.1%) | Final state: 4' "$tmp/desert.highlight.dot" >/dev/null
grep -F 'condition=PUNISHED' "$tmp/desert.highlight.dot" >/dev/null
grep -F 'Input Legend' "$tmp/desert.highlight.dot" >/dev/null
grep -F 'step=FINISHED' "$tmp/maasrot.highlight.dot" >/dev/null
grep -F '[absorbing]' "$tmp/maasrot.highlight.dot" >/dev/null
grep -E '^  24 \[.*\[absorbing\].*\[visited, final\].*shape=hexagon.*color="#B45309"' "$tmp/maasrot.highlight.dot" >/dev/null
grep -F 'Absorbing: hexagonal shape' "$tmp/maasrot.highlight.dot" >/dev/null
"$FSLC_BIN" --minimize --pretty --highlight "$tmp/shofar.fsl" 2> "$tmp/stats"
verify_graph shofar
grep -F '[regex accepting]' "$tmp/shofar.highlight.dot" >/dev/null
grep -F '[rejecting dead, absorbing]' "$tmp/shofar.highlight.dot" >/dev/null
grep -E '^  1 \[.*rejecting dead, absorbing.*style="rounded,filled,dashed".*shape=hexagon' "$tmp/shofar.highlight.dot" >/dev/null
if grep -E '^  2 \[.*shape=hexagon' "$tmp/shofar.highlight.dot" >/dev/null; then echo 'ordinary visited state has absorbing shape' >&2; exit 1; fi
# A rejected run visits the dead state while the accepting state stays unvisited.
awk '/^run /{exit} {print}' examples/shofar.fsl > "$tmp/reject.fsl"
printf 'run "r"\nassert final !complete\n' >> "$tmp/reject.fsl"
"$FSLC_BIN" --minimize --highlight "$tmp/reject.fsl" 2> "$tmp/stats"
verify_graph shofar
grep -E '^  1 \[.*rejecting dead, absorbing.*visited, final' "$tmp/shofar.highlight.dot" >/dev/null
grep -E '^  5 \[.*regex accepting.*unvisited' "$tmp/shofar.highlight.dot" >/dev/null
# Trace and highlight remain independent of --pretty, including minimized mode.
"$FSLC_BIN" --trace "$tmp/shofar.fsl" 2> "$tmp/trace-alone"
"$FSLC_BIN" --trace --highlight "$tmp/shofar.fsl" 2> "$tmp/trace-both"
cmp "$tmp/trace-alone" "$tmp/trace-both"
"$FSLC_BIN" --minimize --highlight "$tmp/shofar.fsl" 2> "$tmp/stats"
verify_graph shofar
# Exercise every permutation of all flags.
for a in --minimize --pretty --trace --highlight; do
 for b in --minimize --pretty --trace --highlight; do
  for c in --minimize --pretty --trace --highlight; do
   for d in --minimize --pretty --trace --highlight; do
    if [ "$a" = "$b" ] || [ "$a" = "$c" ] || [ "$a" = "$d" ] || [ "$b" = "$c" ] || [ "$b" = "$d" ] || [ "$c" = "$d" ]; then continue; fi
    "$FSLC_BIN" "$a" "$b" "$c" "$d" "$tmp/shofar.fsl" 2> "$tmp/order.trace"
   done
  done
 done
done
for args in '--highlight --highlight' '--highlight --unknown'; do
    # Intentional word splitting supplies the known test flags.
    # shellcheck disable=SC2086
    if "$FSLC_BIN" $args "$tmp/shofar.fsl" 2> "$tmp/error"; then echo 'invalid flags accepted' >&2; exit 1; fi
    grep -F 'usage:' "$tmp/error" >/dev/null
done
# Each subset of existing flags preserves its files when highlighting is added.
for mini in 0 1; do for pretty in 0 1; do for trace in 0 1; do
    dir="$tmp/subset-$mini-$pretty-$trace"; mkdir "$dir"; cp examples/shofar.fsl "$dir/source.fsl"
    set --
    if [ "$mini" = 1 ]; then set -- "$@" --minimize; fi
    if [ "$pretty" = 1 ]; then set -- "$@" --pretty; fi
    if [ "$trace" = 1 ]; then set -- "$@" --trace; fi
    "$FSLC_BIN" "$@" "$dir/source.fsl" 2> "$dir/before.stderr"
    test ! -e "$dir/shofar.highlight.dot"
    for ext in fsm inputs map dot; do cp "$dir/shofar.$ext" "$dir/saved.$ext"; done
    if [ "$pretty" = 1 ]; then cp "$dir/shofar.pretty.dot" "$dir/saved.pretty.dot"; fi
    "$FSLC_BIN" "$@" --highlight "$dir/source.fsl" 2> "$dir/after.stderr"
    cmp "$dir/before.stderr" "$dir/after.stderr"
    for ext in fsm inputs map dot; do cmp "$dir/saved.$ext" "$dir/shofar.$ext"; done
    if [ "$pretty" = 1 ]; then cmp "$dir/saved.pretty.dot" "$dir/shofar.pretty.dot"; else test ! -e "$dir/shofar.pretty.dot"; fi
done; done; done
# Letters with the same endpoints keep separate frequencies and self-loops.
cat > "$tmp/groups.fsl" <<'FSL'
machine groups
reg x : 0..1 = 0
on a { x = 1 }
on b { x = 1 }
on c { x = 1 }
on d { x = 0 }
run repeat 2 { repeat 2 { "a" } "d" } "cd"
FSL
"$FSLC_BIN" --highlight "$tmp/groups.fsl"
test ! -e "$tmp/groups.pretty.dot"
verify_graph groups
grep -F '0 -> 1 [label="a x2, c x1"' "$tmp/groups.highlight.dot" >/dev/null
grep -F '0 -> 1 [label="b"' "$tmp/groups.highlight.dot" >/dev/null
grep -F '1 -> 1 [label="a x2"' "$tmp/groups.highlight.dot" >/dev/null
cat > "$tmp/long.fsl" <<'FSL'
machine long
run repeat 10000 { "a" }
FSL
"$FSLC_BIN" --highlight "$tmp/long.fsl"
grep -F '0 -> 0 [label="a x10000"' "$tmp/long.highlight.dot" >/dev/null
grep -F 'Inputs processed: 10000' "$tmp/long.highlight.dot" >/dev/null
verify_graph long
cat > "$tmp/empty.fsl" <<'FSL'
machine empty
run ""
FSL
"$FSLC_BIN" --highlight "$tmp/empty.fsl"
grep -F '[visited, final]' "$tmp/empty.highlight.dot" >/dev/null
grep -F 'Inputs processed: 0 | States visited: 1 / 1 (100.0%) | Distinct transitions executed: 0 / 0 (0.0%) | Final state: 0' "$tmp/empty.highlight.dot" >/dev/null
cat > "$tmp/accepting.fsl" <<'FSL'
machine accepting
match seen /a*/
run ""
FSL
"$FSLC_BIN" --minimize --highlight "$tmp/accepting.fsl" 2> "$tmp/stats"
grep -E '^  0 \[.*regex accepting, absorbing.*visited, final.*peripheries=2.*shape=hexagon.*color="#B45309"' "$tmp/accepting.highlight.dot" >/dev/null
cp "$tmp/empty.fsl" "$tmp/-empty.fsl"
(cd "$tmp" && "$FSLC_BIN" --highlight -- -empty.fsl)
printf 'machine norun\n' > "$tmp/norun.fsl"
"$FSLC_BIN" --highlight "$tmp/norun.fsl"
grep -F 'No run provided' "$tmp/norun.highlight.dot" >/dev/null
if grep -E '\[visited|\[unvisited|\[.*final\]' "$tmp/norun.highlight.dot" >/dev/null; then echo 'invented a run' >&2; exit 1; fi
# Preserve six existing files on highlighted staging and installation failure.
mkdir "$tmp/failure"
cp examples/desert.fsl "$tmp/failure/input.fsl"
"$FSLC_BIN" --pretty --highlight "$tmp/failure/input.fsl"
for ext in fsm inputs map dot pretty.dot highlight.dot; do cp "$tmp/failure/desert.$ext" "$tmp/failure/saved.$ext"; done
if FSL_TEST_FAIL_HIGHLIGHT_WRITE=1 "$FSLC_FAULT_BIN" --pretty --highlight "$tmp/failure/input.fsl" 2> "$tmp/error"; then echo 'expected highlight staging failure' >&2; exit 1; fi
for ext in fsm inputs map dot pretty.dot highlight.dot; do cmp "$tmp/failure/saved.$ext" "$tmp/failure/desert.$ext"; done
if FSL_TEST_FAIL_RENAME=12 "$FSLC_FAULT_BIN" --pretty --highlight "$tmp/failure/input.fsl" 2> "$tmp/error"; then echo 'expected sixth installation failure' >&2; exit 1; fi
for ext in fsm inputs map dot pretty.dot highlight.dot; do cmp "$tmp/failure/saved.$ext" "$tmp/failure/desert.$ext"; done
if find "$tmp/failure" \( -name '*.fslc-stage.*' -o -name '*.fslc-backup.*' \) | grep . >/dev/null; then echo 'unexpected temporary output' >&2; exit 1; fi
# Highlight without --pretty also rolls back its fifth output.
mkdir "$tmp/failure-five"
cp examples/desert.fsl "$tmp/failure-five/input.fsl"
"$FSLC_BIN" --highlight "$tmp/failure-five/input.fsl"
for ext in fsm inputs map dot highlight.dot; do cp "$tmp/failure-five/desert.$ext" "$tmp/failure-five/saved.$ext"; done
if FSL_TEST_FAIL_RENAME=10 "$FSLC_FAULT_BIN" --highlight "$tmp/failure-five/input.fsl" 2> "$tmp/error"; then echo 'expected fifth installation failure' >&2; exit 1; fi
for ext in fsm inputs map dot highlight.dot; do cmp "$tmp/failure-five/saved.$ext" "$tmp/failure-five/desert.$ext"; done
# The optional destination must not overwrite an input bearing the same name.
mkdir "$tmp/source-conflict"
printf 'machine guard\n' > "$tmp/source-conflict/guard.highlight.dot"
cp "$tmp/source-conflict/guard.highlight.dot" "$tmp/source-conflict/saved"
if "$FSLC_BIN" --highlight "$tmp/source-conflict/guard.highlight.dot" 2> "$tmp/error"; then echo 'highlight/source conflict accepted' >&2; exit 1; fi
cmp "$tmp/source-conflict/saved" "$tmp/source-conflict/guard.highlight.dot"
for ext in fsm inputs map dot; do test ! -e "$tmp/source-conflict/guard.$ext"; done
# Failed assertions must not replace any existing output.
printf '\nassert final false\n' >> "$tmp/failure/input.fsl"
if "$FSLC_BIN" --pretty --highlight "$tmp/failure/input.fsl" 2> "$tmp/error"; then echo 'false assertion accepted' >&2; exit 1; fi
for ext in fsm inputs map dot pretty.dot highlight.dot; do cmp "$tmp/failure/saved.$ext" "$tmp/failure/desert.$ext"; done
printf '%s\n' 'PASS: execution highlighting and simulator equivalence'
