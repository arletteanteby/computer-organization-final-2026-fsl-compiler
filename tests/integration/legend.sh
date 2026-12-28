#!/bin/sh
# Legends are optional source metadata and must never alter required outputs.
set -eu
: "${FSLC_BIN:=./fslc}"
: "${FSLC_FAULT_BIN:=./build/test/fslc_fault}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/fsl-legend.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
mkdir "$tmp/base" "$tmp/annotated"
cat > "$tmp/base/m.fsl" <<'FSL'
machine legendtest
reg light : {OFF, ON} = OFF
on a { light = ON }
on b { light = OFF }
run "ab"
assert final light == OFF
FSL
cat > "$tmp/annotated/m.fsl" <<'FSL'
machine legendtest
# @input b Bob's "bell" & <tag> \N (sound)
# @input a Alpha event
# @input b duplicate should be ignored
# @input z unused event
# @input c
# @input A malformed uppercase
# @input ab malformed name
# ordinary comment @input a does not count
reg light : {OFF, ON} = OFF
on a { light = ON }
on b { light = OFF }
run "ab"
assert final light == OFF
FSL
printf '# @input d   \n' >> "$tmp/annotated/m.fsl"
"$FSLC_BIN" --pretty "$tmp/base/m.fsl"
"$FSLC_BIN" --pretty "$tmp/annotated/m.fsl"
for ext in fsm inputs map dot; do cmp "$tmp/base/legendtest.$ext" "$tmp/annotated/legendtest.$ext"; done
if grep -F 'Input Legend' "$tmp/base/legendtest.pretty.dot" >/dev/null; then
    echo 'unannotated program unexpectedly has an input legend' >&2; exit 1
fi
grep -F 'State Key' "$tmp/base/legendtest.pretty.dot" >/dev/null
grep -F 'Input Legend' "$tmp/annotated/legendtest.pretty.dot" >/dev/null
grep -F 'Bob&#39;s &quot;bell&quot; &amp; &lt;tag&gt; &#92;&#92;N (sound)' "$tmp/annotated/legendtest.pretty.dot" >/dev/null
if grep -E 'duplicate should|unused event|malformed uppercase|malformed name' "$tmp/annotated/legendtest.pretty.dot" >/dev/null; then
    echo 'duplicate, unused or malformed annotation appeared in legend' >&2; exit 1
fi
# First-valid declaration order, even when it differs from alphabet order.
awk '/<TD ALIGN="LEFT"><B>b<\/B>/ { b=NR; bp=index($0,"<B>b</B>") } /<TD ALIGN="LEFT"><B>a<\/B>/ { a=NR; ap=index($0,"<B>a</B>") } END { if (!a || !b || b>a || (b==a && bp>=ap)) exit 1 }' "$tmp/annotated/legendtest.pretty.dot"
grep -F 'light=ON' "$tmp/annotated/legendtest.pretty.dot" >/dev/null
cp "$tmp/annotated/legendtest.pretty.dot" "$tmp/first.dot"
"$FSLC_BIN" --minimize --pretty "$tmp/annotated/m.fsl" 2> "$tmp/stats"
cmp "$tmp/first.dot" "$tmp/annotated/legendtest.pretty.dot"
if command -v dot >/dev/null 2>&1; then
    dot -Tsvg "$tmp/annotated/legendtest.pretty.dot" -o "$tmp/safe.svg"
    grep -F 'Bob&#39;s &quot;bell&quot; &amp; &lt;tag&gt; \N (sound)' "$tmp/safe.svg" >/dev/null
fi
# Graphviz decodes HTML entities before interpreting its backslash escapes.
# Check the rendered SVG, including multiple consecutive source backslashes.
cat > "$tmp/backslashes.fsl" <<'FSL'
machine escapecheck
# @input a literal G \G
# @input b literal N \N
# @input c literal L \L
# @input d literal n \n
# @input e literal r \r
# @input f literal l \l
# @input g consecutive \\G
# @input h punctuation \& \< \> \" \( \)
run "abcdefgh"
FSL
"$FSLC_BIN" --pretty "$tmp/backslashes.fsl"
if command -v dot >/dev/null 2>&1; then
    dot -Tsvg "$tmp/escapecheck.pretty.dot" -o "$tmp/backslashes.svg"
    for expected in 'literal G \G' 'literal N \N' 'literal L \L' \
                    'literal n \n' 'literal r \r' 'literal l \l' \
                    'consecutive \\G' 'punctuation \&amp; \&lt; \&gt; \&quot; \( \)'; do
        if ! grep -F "$expected</text>" "$tmp/backslashes.svg" >/dev/null; then
            printf 'missing literal backslash text in SVG: %s\n' "$expected" >&2; exit 1
        fi
    done
fi
# A failure after the legend has begun staging preserves all existing files.
for ext in fsm inputs map dot pretty.dot; do cp "$tmp/annotated/legendtest.$ext" "$tmp/saved.$ext"; done
if FSL_TEST_FAIL_LEGEND_WRITE=1 "$FSLC_FAULT_BIN" --pretty "$tmp/annotated/m.fsl" > "$tmp/out" 2> "$tmp/error"; then
    echo 'expected legend staging failure' >&2; exit 1
fi
grep -F 'cannot write output staging file' "$tmp/error" >/dev/null
for ext in fsm inputs map dot pretty.dot; do cmp "$tmp/saved.$ext" "$tmp/annotated/legendtest.$ext"; done
if find "$tmp/annotated" \( -name '*.fslc-stage.*' -o -name '*.fslc-backup.*' \) | grep . >/dev/null; then exit 1; fi
# All 26 letters, long and hostile-looking text, and the full wildcard alphabet.
{
    printf 'machine alphabet\n'
    for letter in a b c d e f g h i j k l m n o p q r s t u v w x y z; do
        printf '# @input %s Input %s\n' "$letter" "$letter"
    done
    printf 'match seen /./\nrun "a"\n'
} > "$tmp/alphabet.fsl"
"$FSLC_BIN" --pretty "$tmp/alphabet.fsl"
test "$(grep -o '<B>[a-z]</B>' "$tmp/alphabet.pretty.dot" | wc -l)" -eq 26
test "$(wc -l < "$tmp/alphabet.fsm")" -le 100
cat > "$tmp/long.fsl" <<'FSL'
machine longtext
# @input a </TD></TR></TABLE><SCRIPT>evil</SCRIPT> \" ] ; x -> y; aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa
on a { }
run "a"
FSL
"$FSLC_BIN" --pretty "$tmp/long.fsl"
grep -F '&lt;/TD&gt;' "$tmp/longtext.pretty.dot" >/dev/null
grep -F '<BR ALIGN="LEFT"/>' "$tmp/longtext.pretty.dot" >/dev/null
if command -v dot >/dev/null 2>&1; then dot -Tsvg "$tmp/longtext.pretty.dot" -o "$tmp/long.svg"; fi
# An empty alphabet ignores annotations but still gets an initial-state key.
printf 'machine empty\n# @input a unused\n' > "$tmp/empty.fsl"
"$FSLC_BIN" --pretty "$tmp/empty.fsl"
if grep -F 'Input Legend' "$tmp/empty.pretty.dot" >/dev/null; then
    echo 'empty alphabet unexpectedly has an input legend' >&2; exit 1
fi
grep -F 'State Key' "$tmp/empty.pretty.dot" >/dev/null
if grep -E 'Regex accepting:|Rejecting dead:|Absorbing:' "$tmp/empty.pretty.dot" >/dev/null; then
    echo 'empty machine has an irrelevant state-key category' >&2; exit 1
fi
cp examples/shofar.fsl "$tmp/shofar.fsl"
"$FSLC_BIN" --pretty --minimize "$tmp/shofar.fsl" 2> "$tmp/stats"
grep -F 'Regex accepting: double border' "$tmp/shofar.pretty.dot" >/dev/null
grep -F 'Rejecting dead: dashed border' "$tmp/shofar.pretty.dot" >/dev/null
grep -F 'Absorbing: heavy border' "$tmp/shofar.pretty.dot" >/dev/null
printf '%s\n' 'PASS: input annotations, escaping and legend compatibility'
