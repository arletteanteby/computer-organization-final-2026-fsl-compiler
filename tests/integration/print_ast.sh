#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

cat > "$tmp/input.fsl" <<'EOF'
machine light
reg on : bool = true
EOF
cat > "$tmp/expected" <<'EOF'
program
  name: light
  register: bool
    name: on
    boolean: true
EOF
# `on` is reserved, so use a valid identifier in the fixture.
sed 's/reg on /reg lit /' "$tmp/input.fsl" > "$tmp/valid.fsl"
sed 's/name: on/name: lit/' "$tmp/expected" > "$tmp/valid.expected"
./build/test/print_ast "$tmp/valid.fsl" > "$tmp/actual"
cmp "$tmp/valid.expected" "$tmp/actual"

if ./build/test/print_ast "$tmp/input.fsl" > "$tmp/out" 2> "$tmp/error"; then
    echo 'FAIL: invalid register name was accepted' >&2
    exit 1
fi
test ! -s "$tmp/out"
grep -F ':2:5: expected register name' "$tmp/error" >/dev/null
printf '%s\n' 'PASS: AST printer integration tests'
