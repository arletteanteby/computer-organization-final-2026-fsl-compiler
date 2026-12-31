#!/bin/sh
# Compare explicitly supplied baseline and candidate executables; neither is built here.
set -eu
if test "$#" -ne 4; then echo 'usage: regex_baseline.sh baseline-fslc candidate-fslc baseline-dfa candidate-dfa' >&2; exit 2; fi
baseline=$1 candidate=$2 baseline_dfa=$3 candidate_dfa=$4
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
for pattern in 'a' 'a|b' 'a*' 'ab?' '(ab|c)+' '.*' '.*abc' 'a.b?' '((ab|c)*)+' '(a|b)*a(a|b)(a|b)(a|b)(a|b)(a|b)(a|b)(a|b)(a|b)'; do
    "$baseline_dfa" "$pattern" dump 1 > "$tmp/baseline.dfa"
    "$candidate_dfa" "$pattern" dump 1 > "$tmp/candidate.dfa"
    cmp "$tmp/baseline.dfa" "$tmp/candidate.dfa"
done
for pattern in '' '(' 'a|' 'a**' 'a b'; do
    if "$baseline_dfa" "$pattern" dump 1 > "$tmp/baseline.out" 2> "$tmp/baseline.err"; then exit 1; fi
    if "$candidate_dfa" "$pattern" dump 1 > "$tmp/candidate.out" 2> "$tmp/candidate.err"; then exit 1; fi
    cmp "$tmp/baseline.out" "$tmp/candidate.out"
    cmp "$tmp/baseline.err" "$tmp/candidate.err"
done
cat > "$tmp/source.fsl" <<'FSL'
machine comparison
# @input a Advance
match seen /(ab|a)*c?/
reg count : 0..2 = 0
on a { if seen { count++ } }
on b { count += 2 }
run "abc"
assert final count >= 0
verify reachable seen
verify always count <= 2
FSL
for mode in default minimized; do
    for trace in trace trace-source; do
        if test "$mode" = minimized; then set -- --minimize; else set --; fi
        "$baseline" "$@" --pretty --highlight "--$trace" "$tmp/source.fsl" > "$tmp/baseline.out" 2> "$tmp/baseline.err"
        for ext in fsm inputs map dot pretty.dot highlight.dot; do cp "$tmp/comparison.$ext" "$tmp/base.$ext"; done
        "$candidate" "$@" --pretty --highlight "--$trace" "$tmp/source.fsl" > "$tmp/candidate.out" 2> "$tmp/candidate.err"
        cmp "$tmp/baseline.out" "$tmp/candidate.out"
        cmp "$tmp/baseline.err" "$tmp/candidate.err"
        for ext in fsm inputs map dot pretty.dot highlight.dot; do cmp "$tmp/base.$ext" "$tmp/comparison.$ext"; done
    done
done
# The three existing examples exercise combined states, matchers and source traces.
for name in desert shofar maasrot; do
    mkdir "$tmp/$name"
    cp "examples/$name.fsl" "$tmp/$name/input.fsl"
    for mode in default minimized; do
        if test "$mode" = minimized; then set -- --minimize; else set --; fi
        "$baseline" "$@" --pretty --highlight --trace-source "$tmp/$name/input.fsl" > "$tmp/baseline.out" 2> "$tmp/baseline.err"
        for ext in fsm inputs map dot pretty.dot highlight.dot; do cp "$tmp/$name/$name.$ext" "$tmp/$name/base.$ext"; done
        "$candidate" "$@" --pretty --highlight --trace-source "$tmp/$name/input.fsl" > "$tmp/candidate.out" 2> "$tmp/candidate.err"
        cmp "$tmp/baseline.out" "$tmp/candidate.out"
        cmp "$tmp/baseline.err" "$tmp/candidate.err"
        for ext in fsm inputs map dot pretty.dot highlight.dot; do cmp "$tmp/$name/base.$ext" "$tmp/$name/$name.$ext"; done
    done
done

# Check failure diagnostics and shortest counterexamples using the same path.
cat > "$tmp/source.fsl" <<'FSL'
machine comparison
match seen /ab/
run "ab"
verify always !seen
FSL
for mode in default minimized; do
    if test "$mode" = minimized; then set -- --minimize; else set --; fi
    if "$baseline" "$@" --trace-source --pretty --highlight "$tmp/source.fsl" > "$tmp/baseline.out" 2> "$tmp/baseline.err"; then exit 1; fi
    if "$candidate" "$@" --trace-source --pretty --highlight "$tmp/source.fsl" > "$tmp/candidate.out" 2> "$tmp/candidate.err"; then exit 1; fi
    cmp "$tmp/baseline.out" "$tmp/candidate.out"
    cmp "$tmp/baseline.err" "$tmp/candidate.err"
    grep -F 'Counterexample input: "ab"' "$tmp/candidate.err" >/dev/null
    for ext in fsm inputs map dot pretty.dot highlight.dot; do cmp "$tmp/base.$ext" "$tmp/comparison.$ext"; done
done
printf '%s\n' 'PASS: exact DFA and compiler output comparison with baseline'
