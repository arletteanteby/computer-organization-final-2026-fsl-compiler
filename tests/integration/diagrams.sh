#!/bin/sh
set -eu
: "${DOT:=dot}"
if ! command -v "$DOT" >/dev/null 2>&1; then
    printf 'SKIP: Graphviz executable not found: %s\n' "$DOT"
    exit 0
fi
# Work in an independent copy so clean and failure tests cannot affect user files.
tmp=$(mktemp -d "${TMPDIR:-/tmp}/fsl-diagram-test.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cp Makefile "$tmp/"
cp -R src include tools examples "$tmp/"
cd "$tmp"
mkdir originals
cp examples/*.fsl originals/
make DOT="$DOT" diagrams > first.log 2>&1
for name in desert shofar maasrot; do
    for suffix in '' -pretty -highlight; do
        test -s "build/diagrams/$name/$name$suffix.svg"
    done
    cmp "examples/$name.fsl" "originals/$name.fsl"
done
test -s build/diagrams/shofar/shofar-minimized.svg
test "$(find build/diagrams -name '*.svg' -type f | wc -l | tr -d ' ')" -eq 10
cp -R build/diagrams saved
make DOT="$DOT" diagrams > second.log 2>&1
for name in desert shofar maasrot; do
    for suffix in '' -pretty -highlight; do
        cmp "saved/$name/$name$suffix.svg" "build/diagrams/$name/$name$suffix.svg"
    done
done
cmp saved/shofar/shofar-minimized.svg build/diagrams/shofar/shofar-minimized.svg
if make DOT=fsl-nonexistent-graphviz-executable diagrams > missing.log 2>&1; then
    echo 'missing Graphviz was accepted' >&2; exit 1
fi
grep -F 'Graphviz executable not found: fsl-nonexistent-graphviz-executable' missing.log >/dev/null
test "$(find build/diagrams -name '*.svg' -type f | wc -l | tr -d ' ')" -eq 0
if make DOT=false diagrams > render.log 2>&1; then
    echo 'Graphviz rendering failure was accepted' >&2; exit 1
fi
test "$(find build/diagrams -name '*.svg' -type f | wc -l | tr -d ' ')" -eq 0
if make MAX_TRANSITIONS=1 DOT="$DOT" diagrams > compiler.log 2>&1; then
    echo 'compiler failure was accepted' >&2; exit 1
fi
test "$(find build/diagrams -name '*.svg' -type f | wc -l | tr -d ' ')" -eq 0
make clean >/dev/null
test ! -e build/diagrams
for name in desert shofar maasrot; do cmp "examples/$name.fsl" "originals/$name.fsl"; done
printf '%s\n' 'PASS: diagram generation, repetition, failures and cleanup'
