#!/bin/sh
set -eu
: "${DOT:=dot}"
: "${FSLC_BIN:=./fslc}"
output=build/diagrams

for name in desert shofar maasrot; do
    mkdir -p "$output/$name"
    rm -f "$output/$name/$name.svg" "$output/$name/$name-pretty.svg" "$output/$name/$name-highlight.svg"
done
rm -f "$output/shofar/shofar-minimized.svg"
if ! command -v "$DOT" >/dev/null 2>&1; then
    printf 'Graphviz executable not found: %s\n' "$DOT" >&2
    exit 1
fi
work=$(mktemp -d "${TMPDIR:-/tmp}/fsl-diagrams.XXXXXXXX")
trap 'rm -rf "$work"' EXIT HUP INT TERM
mkdir -p "$work/default" "$work/minimized"
for name in desert shofar maasrot; do
    cp "examples/$name.fsl" "$work/default/$name.fsl"
    "$FSLC_BIN" --pretty --highlight "$work/default/$name.fsl"
    "$DOT" -Tsvg "$work/default/$name.dot" -o "$work/$name.svg"
    "$DOT" -Tsvg "$work/default/$name.pretty.dot" -o "$work/$name-pretty.svg"
    "$DOT" -Tsvg "$work/default/$name.highlight.dot" -o "$work/$name-highlight.svg"
done
cp examples/shofar.fsl "$work/minimized/shofar.fsl"
"$FSLC_BIN" --minimize --pretty "$work/minimized/shofar.fsl"
"$DOT" -Tsvg "$work/minimized/shofar.pretty.dot" -o "$work/shofar-minimized.svg"
for name in desert shofar maasrot; do
    for suffix in '' -pretty -highlight; do
        mv "$work/$name$suffix.svg" "$output/$name/$name$suffix.svg"
    done
done
mv "$work/shofar-minimized.svg" "$output/shofar/shofar-minimized.svg"
printf 'Diagrams written to %s\n' "$output"
