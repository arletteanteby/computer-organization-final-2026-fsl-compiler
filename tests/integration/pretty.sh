#!/bin/sh
set -eu
: "${FSLC_BIN:=./fslc}"
: "${FSM_BIN:=../fsm/fsm}"
: "${FSLC_FAULT_BIN:=./build/test/fslc_fault}"
case "$FSLC_BIN" in /*) ;; *) FSLC_BIN="$(pwd)/$FSLC_BIN" ;; esac
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

# Expand grouped labels and compare every (source, letter, destination) with
# the simulator file. Also check all visible values, sorted letters and no
# duplicate/missing/extra edges or nodes.
check_graph() {
    awk '
      FILENAME == ARGV[1] {
        id=$1; label="State " id; for (i=2; i<=NF; i++) label=label "\\n" $i;
        nodes[id]=label; next
      }
      FILENAME == ARGV[2] {
        split($0,a,/[:>]/); key=a[1] SUBSEP a[2] SUBSEP a[3];
        if (key in required) exit 1; required[key]=1; expected++; next
      }
      /^  [0-9]+ \[label=/ {
        id=$1; if (!(id in nodes) || id in visited ||
          (index($0,"label=\"" nodes[id] "\"")==0 && index($0,"label=\"" nodes[id] "\\n[")==0)) exit 1;
        visited[id]=1; next
      }
      /^  [0-9]+ -> [0-9]+ \[label=/ {
        from=$1; to=$3;
        if (!(from in nodes) || !(to in nodes)) exit 1;
        pair=from SUBSEP to; if (pair in grouped) exit 1; grouped[pair]=1;
        label=$0; sub(/^.*\[label="/,"",label); sub(/"\];$/,"",label);
        count=split(label,letters,/, /); previous="";
        for(i=1; i<=count; i++) {
          letter=letters[i]; key=from SUBSEP letter SUBSEP to;
          if (letter !~ /^[a-z]$/ || (previous != "" && letter <= previous) ||
              !(key in required) || key in seen) exit 1;
          seen[key]=1; previous=letter; actual++;
        }
      }
      END {
        for (id in nodes) if (!(id in visited)) exit 1;
        for (key in required) if (!(key in seen)) exit 1;
        if (actual != expected) exit 1;
      }
    ' "$1.map" "$1.fsm" "$1.pretty.dot"
}

# Save default files, add pretty output, and compare each required file exactly.
check_case() {
    name=$1 flag=$2
    mkdir -p "$tmp/$name-$flag"
    dir="$tmp/$name-$flag"
    cp "examples/$name.fsl" "$dir/input.fsl"
    if [ "$flag" = minimized ]; then "$FSLC_BIN" --minimize "$dir/input.fsl" > "$tmp/out" 2> "$tmp/error"
    else "$FSLC_BIN" "$dir/input.fsl" > "$tmp/out" 2> "$tmp/error"; fi
    for ext in fsm inputs map dot; do cp "$dir/$name.$ext" "$dir/before.$ext"; done
    cp "$tmp/out" "$dir/before.stdout"; cp "$tmp/error" "$dir/before.stderr"
    test ! -e "$dir/$name.pretty.dot"
    if [ "$flag" = minimized ]; then "$FSLC_BIN" --minimize --pretty "$dir/input.fsl" > "$tmp/out" 2> "$tmp/error"
    else "$FSLC_BIN" --pretty "$dir/input.fsl" > "$tmp/out" 2> "$tmp/error"; fi
    for ext in fsm inputs map dot; do cmp "$dir/before.$ext" "$dir/$name.$ext"; done
    cmp "$dir/before.stdout" "$tmp/out"; cmp "$dir/before.stderr" "$tmp/error"
    check_graph "$dir/$name"
    cp "$dir/$name.pretty.dot" "$dir/first.pretty.dot"
    if [ "$flag" = minimized ]; then "$FSLC_BIN" --pretty --minimize "$dir/input.fsl" > "$tmp/out" 2> "$tmp/error"
    else "$FSLC_BIN" --pretty "$dir/input.fsl" > "$tmp/out" 2> "$tmp/error"; fi
    for ext in fsm inputs map dot; do cmp "$dir/before.$ext" "$dir/$name.$ext"; done
    cmp "$dir/first.pretty.dot" "$dir/$name.pretty.dot"
    # A later compilation without --pretty leaves an existing optional file alone.
    if [ "$flag" = minimized ]; then "$FSLC_BIN" --minimize "$dir/input.fsl" > "$tmp/out" 2> "$tmp/error"
    else "$FSLC_BIN" "$dir/input.fsl" > "$tmp/out" 2> "$tmp/error"; fi
    cmp "$dir/first.pretty.dot" "$dir/$name.pretty.dot"
    for ext in fsm inputs map dot; do cmp "$dir/before.$ext" "$dir/$name.$ext"; done
    "$FSM_BIN" "$dir/$name.fsm" "$dir/$name.inputs" > "$tmp/simulator"
    grep -F 'finished successfully at state ' "$tmp/simulator" >/dev/null
    if command -v dot >/dev/null 2>&1; then dot -Tsvg "$dir/$name.pretty.dot" -o "$dir/pretty.svg"; fi
}
check_case desert default
check_case shofar default
check_case shofar minimized
check_case maasrot default
# Regex acceptance is only meaningful for the single-match-register case.
grep -E '^  1 \[.*rejecting dead, absorbing' "$tmp/shofar-minimized/shofar.pretty.dot" >/dev/null
grep -E '^  5 \[.*regex accepting' "$tmp/shofar-minimized/shofar.pretty.dot" >/dev/null
grep -E '^  2 \[label="State 2\\ncomplete=false"\];$' "$tmp/shofar-minimized/shofar.pretty.dot" >/dev/null
grep -E '^  24 \[.*step=FINISHED.*\[absorbing\]' "$tmp/maasrot-default/maasrot.pretty.dot" >/dev/null
if grep -E 'rejecting dead|regex accepting' "$tmp/desert-default/desert.pretty.dot" "$tmp/maasrot-default/maasrot.pretty.dot" >/dev/null; then
    echo 'ordinary registers must not imply regex acceptance' >&2; exit 1
fi
grep -Fx '  start -> 0;' "$tmp/shofar-minimized/shofar.pretty.dot" >/dev/null
# Verify sorted grouped edges, including a self-loop and distinct destinations.
grep -Fx '  0 -> 0 [label="d, f, i, l, m, p, q, r"];' "$tmp/desert-default/desert.pretty.dot" >/dev/null
grep -Fx '  0 -> 1 [label="g, k, s"];' "$tmp/desert-default/desert.pretty.dot" >/dev/null
grep -Fx '  0 -> 2 [label="h, w"];' "$tmp/desert-default/desert.pretty.dot" >/dev/null

# A single state with no alphabet has one node and no edges.
cat > "$tmp/empty.fsl" <<'FSL'
machine empty
FSL
"$FSLC_BIN" --pretty "$tmp/empty.fsl"
check_graph "$tmp/empty"
test "$(grep -c '^  [0-9][0-9]* -> ' "$tmp/empty.pretty.dot" || true)" -eq 0
if grep -F 'absorbing' "$tmp/empty.pretty.dot" >/dev/null; then
    echo 'empty alphabet must not imply absorbing' >&2; exit 1
fi

# The initial regex state can simultaneously be accepting and absorbing.
cat > "$tmp/all.fsl" <<'FSL'
machine all
match seen /a*/
run ""
FSL
"$FSLC_BIN" --pretty --minimize "$tmp/all.fsl" > "$tmp/out" 2> "$tmp/error"
grep -E '^  0 \[.*regex accepting, absorbing' "$tmp/all.pretty.dot" >/dev/null
grep -Fx '  start -> 0;' "$tmp/all.pretty.dot" >/dev/null

# A Boolean or a match register mixed with ordinary registers is not a
# global acceptance condition.
cat > "$tmp/mixed.fsl" <<'FSL'
machine mixed
reg flag : bool = true
match seen /a/
run "a"
FSL
"$FSLC_BIN" --pretty "$tmp/mixed.fsl"
if grep -E 'regex accepting|rejecting dead' "$tmp/mixed.pretty.dot" >/dev/null; then
    echo 'mixed registers must not imply global acceptance' >&2; exit 1
fi

auto_usage() {
    if "$FSLC_BIN" "$@" > "$tmp/out" 2> "$tmp/error"; then echo 'expected CLI error' >&2; exit 1; fi
    grep -F 'usage:' "$tmp/error" >/dev/null
}
auto_usage --pretty --pretty "$tmp/empty.fsl"
grep -F 'duplicate option: --pretty' "$tmp/error" >/dev/null
auto_usage --minimize --minimize "$tmp/empty.fsl"
grep -F 'duplicate option: --minimize' "$tmp/error" >/dev/null
auto_usage --unknown "$tmp/empty.fsl"
grep -F 'unknown option: --unknown' "$tmp/error" >/dev/null
auto_usage --pretty
auto_usage "$tmp/empty.fsl" "$tmp/empty.fsl"
# -- permits a source name beginning with a hyphen.
cp "$tmp/empty.fsl" "$tmp/-input.fsl"
(cd "$tmp" && "$FSLC_BIN" --pretty -- -input.fsl)

# Fail the fifth installation after backing up five existing files.
mkdir "$tmp/rollback"
cp examples/desert.fsl "$tmp/rollback/input.fsl"
"$FSLC_BIN" --pretty "$tmp/rollback/input.fsl"
for ext in fsm inputs map dot pretty.dot; do cp "$tmp/rollback/desert.$ext" "$tmp/rollback/saved.$ext"; done
if FSL_TEST_FAIL_RENAME=10 "$FSLC_FAULT_BIN" --pretty "$tmp/rollback/input.fsl" > "$tmp/out" 2> "$tmp/error"; then
    echo 'expected fifth installation failure' >&2; exit 1
fi
grep -F 'cannot install output file' "$tmp/error" >/dev/null
for ext in fsm inputs map dot pretty.dot; do cmp "$tmp/rollback/saved.$ext" "$tmp/rollback/desert.$ext"; done
if find "$tmp/rollback" \( -name '*.fslc-stage.*' -o -name '*.fslc-backup.*' \) | grep . >/dev/null; then
    echo 'unexpected staging or backup file' >&2; exit 1
fi
# A partial pretty staging write also preserves all five existing files.
if FSL_TEST_FAIL_PRETTY_WRITE=1 "$FSLC_FAULT_BIN" --pretty "$tmp/rollback/input.fsl" > "$tmp/out" 2> "$tmp/error"; then
    echo 'expected optional staging failure' >&2; exit 1
fi
grep -F 'cannot write output staging file' "$tmp/error" >/dev/null
for ext in fsm inputs map dot pretty.dot; do cmp "$tmp/rollback/saved.$ext" "$tmp/rollback/desert.$ext"; done
if find "$tmp/rollback" \( -name '*.fslc-stage.*' -o -name '*.fslc-backup.*' \) | grep . >/dev/null; then
    echo 'unexpected staging or backup file' >&2; exit 1
fi
# Allocation failures for either Graphviz scratch array preserve every output.
mkdir "$tmp/graph-memory"
cp examples/desert.fsl "$tmp/graph-memory/input.fsl"
"$FSLC_BIN" --pretty --highlight "$tmp/graph-memory/input.fsl"
for ext in fsm inputs map dot pretty.dot highlight.dot; do
    cp "$tmp/graph-memory/desert.$ext" "$tmp/graph-memory/saved.$ext"
done
for flag in --pretty --highlight; do
    for allocation in states groups; do
        if FSL_TEST_FAIL_GRAPH_ALLOC="$allocation" "$FSLC_FAULT_BIN" "$flag" "$tmp/graph-memory/input.fsl" > "$tmp/out" 2> "$tmp/error"; then
            echo "expected Graphviz $allocation allocation failure" >&2; exit 1
        fi
        grep -F 'memory allocation failure: out of memory preparing Graphviz output' "$tmp/error" >/dev/null
        for ext in fsm inputs map dot pretty.dot highlight.dot; do
            cmp "$tmp/graph-memory/saved.$ext" "$tmp/graph-memory/desert.$ext"
        done
        if find "$tmp/graph-memory" \( -name '*.fslc-stage.*' -o -name '*.fslc-backup.*' \) | grep . >/dev/null; then
            echo 'unexpected staging or backup file after allocation failure' >&2; exit 1
        fi
    done
done

# If restoration itself fails, retain the affected original as a recovery copy.
mkdir "$tmp/recovery"
cp examples/desert.fsl "$tmp/recovery/input.fsl"
for ext in fsm inputs map dot pretty.dot; do cp "$tmp/rollback/saved.$ext" "$tmp/recovery/desert.$ext"; done
if FSL_TEST_FAIL_RENAME=10,12 "$FSLC_FAULT_BIN" --pretty "$tmp/recovery/input.fsl" > "$tmp/out" 2> "$tmp/error"; then
    echo 'expected optional output recovery failure' >&2; exit 1
fi
grep -F 'recovery copy retained at' "$tmp/error" >/dev/null
cmp "$tmp/rollback/saved.inputs" "$tmp/recovery/desert.inputs.fslc-backup.0"
for ext in fsm map dot pretty.dot; do cmp "$tmp/rollback/saved.$ext" "$tmp/recovery/desert.$ext"; done

# A directory at the optional destination must preserve the original four.
mkdir "$tmp/directory"
cp examples/desert.fsl "$tmp/directory/input.fsl"
"$FSLC_BIN" "$tmp/directory/input.fsl"
for ext in fsm inputs map dot; do cp "$tmp/directory/desert.$ext" "$tmp/directory/saved.$ext"; done
mkdir "$tmp/directory/desert.pretty.dot"
if "$FSLC_BIN" --pretty "$tmp/directory/input.fsl" > "$tmp/out" 2> "$tmp/error"; then
    echo 'expected optional destination failure' >&2; exit 1
fi
for ext in fsm inputs map dot; do cmp "$tmp/directory/saved.$ext" "$tmp/directory/desert.$ext"; done
test -d "$tmp/directory/desert.pretty.dot"
if find "$tmp/directory" \( -name '*.fslc-stage.*' -o -name '*.fslc-backup.*' \) | grep . >/dev/null; then
    echo 'unexpected staging or backup file' >&2; exit 1
fi
# The optional output must never overwrite a source bearing that filename.
mkdir "$tmp/source-conflict"
cat > "$tmp/source-conflict/desert.pretty.dot" <<'FSL'
machine desert
FSL
cp "$tmp/source-conflict/desert.pretty.dot" "$tmp/source-conflict/source.saved"
if "$FSLC_BIN" --pretty "$tmp/source-conflict/desert.pretty.dot" > "$tmp/out" 2> "$tmp/error"; then
    echo 'expected optional output/source conflict' >&2; exit 1
fi
grep -F 'output path would overwrite the source file' "$tmp/error" >/dev/null
cmp "$tmp/source-conflict/source.saved" "$tmp/source-conflict/desert.pretty.dot"
for ext in fsm inputs map dot; do test ! -e "$tmp/source-conflict/desert.$ext"; done
if find "$tmp/source-conflict" -name '*.fslc-stage.*' | grep . >/dev/null; then
    echo 'unexpected staging file' >&2; exit 1
fi
printf '%s\n' 'PASS: pretty Graphviz integration tests'
