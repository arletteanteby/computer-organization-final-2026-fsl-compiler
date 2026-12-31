#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
# Include default, debug, sanitized, unit, fault-test and support binaries.
set -- fslc build/debug/fslc build/sanitize/fslc build/test/test_regex build/test/test_lexer build/test/fslc_fault build/test/print_ast
make "$@" > "$tmp/build"
make -q "$@" || { echo 'unchanged targets are not up to date' >&2; exit 1; }
# GNU Make 3.81 can have one-second timestamp precision.
sleep 1
touch include/diagnostics.h
make -n "$@" > "$tmp/planned"
for target do
    grep -F -- "-o $target" "$tmp/planned" >/dev/null || { echo "missing rebuild for $target" >&2; exit 1; }
done
make "$@" > "$tmp/build"
make -q "$@" || { echo 'targets rebuilt unnecessarily' >&2; exit 1; }
printf '%s\n' 'PASS: shared indirect header dependencies and incremental builds'
