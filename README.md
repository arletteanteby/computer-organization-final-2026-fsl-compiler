# FSL Compiler

Computer Organization (COMP 2113) final project — Arlette Anteby.

## Project overview

Finite State Language (FSL) describes a machine using bounded integer and
Boolean registers, input handlers, regular-expression match registers, and an
optional input run. `fslc` compiles an FSL program to a deterministic finite
state machine compatible with Professor Shamash's unmodified [FSM simulator](https://github.com/ashamash/fsm).

The compiler is written in portable C11. It scans and parses source into an
abstract syntax tree, validates names and types, compiles match patterns to
DFAs, and explores reachable configurations in breadth-first order. It follows
the supplied run through the generated machine, checks assertions and verification statements, and
writes four output files.

## Building and running

Prerequisites are a C11 compiler, `make`, and a POSIX shell. The test suite uses
standard shell utilities and a separately built simulator. Graphviz `dot` is
optional for rendering diagrams. From the compiler repository root, the default
layout is:

```text
parent/
├── computer-organization-final-2026-fsl-compiler/
└── fsm/                               # separate simulator repository
```

If the sibling simulator is not already present, clone it and build both
programs from the compiler repository root:

```sh
git clone https://github.com/ashamash/fsm.git ../fsm
make -C ../fsm
make
```

To keep generated files out of the source tree, compile a temporary copy of an
example:

```sh
example_dir=$(mktemp -d)
cp examples/shofar.fsl "$example_dir/"
./fslc "$example_dir/shofar.fsl"
../fsm/fsm "$example_dir/shofar.fsm" "$example_dir/shofar.inputs"
cat "$example_dir/shofar.map"
```

The simulator reports its final state number. Find that number in the `.map`
file to see the final register values. To render the graph, if Graphviz is
installed, run `dot -Tsvg "$example_dir/shofar.dot" -o "$example_dir/shofar.svg"`.
For a grouped, styled diagram, run `./fslc --pretty "$example_dir/shofar.fsl"`
and render it with `dot -Tsvg "$example_dir/shofar.pretty.dot" -o "$example_dir/shofar-pretty.svg"`.
Combine options in either order:
`./fslc --minimize --pretty "$example_dir/shofar.fsl"` or
`./fslc --pretty --minimize "$example_dir/shofar.fsl"`. Use `--` before a
source filename beginning with `-`.

To view the examples' independent verification results and shortest witnesses,
compile a copied example with `--trace`, for example:

```sh
./fslc --trace "$example_dir/shofar.fsl"
```

To render all ten example diagrams, install Graphviz and run:

```sh
make diagrams
```

The SVGs are written under `build/diagrams/{desert,shofar,maasrot}/`; Shofar
also has a minimized diagram. Use `make DOT=/path/to/dot diagrams` to select a
Graphviz executable. `make diagram-check` runs the optional diagram workflow
tests, and `make clean` removes the generated files. Compilation and ordinary
checks do not require Graphviz.

## Generated output files

Files are written beside the source, using the declared `machine` name as the
base. For example, `machine shofar` produces:

| File | Contents and use |
|---|---|
| `shofar.fsm` | One transition per line, `from:letter>to`; read by the simulator. |
| `shofar.inputs` | The expanded run, one lowercase input letter per line; read by the simulator. |
| `shofar.map` | Each generated state number followed by visible register values; interpret the simulator's final state here. |
| `shofar.dot` | A Graphviz directed graph with state/value labels and one edge per FSM transition. |
| `shofar.pretty.dot` | Optional `--pretty` visualization: transitions with the same source and destination share an alphabetically sorted label. |
| `shofar.highlight.dot` | Optional `--highlight` visualization of the complete FSM with the actual run and per-transition frequencies. |

`--pretty` adds a fifth file; the four required files are byte-for-byte the
same as without `--pretty` under the same other options. It changes only the
visualization, not the FSM, its state numbers, or the simulator input.

Match registers appear as Boolean values in the map. Distinct states can
display identical visible register values when their hidden matcher progress
differs.

## Supported FSL functionality

The required language includes nonnegative bounded integer and Boolean
registers, arithmetic `+` and `-`, comparisons, Boolean operators `&&`, `||`
and `!`, and assignments. Integer assignments wrap into their register's
inclusive range. Handlers `on a { ... }` run their statements sequentially
when their input letter arrives; `if` supports an optional `else`.

A `run` contains strings of lowercase input letters and can use nested
`repeat N { ... }` blocks, and can span multiple lines. An `assert` or
`verify` following the final run item starts on a new line. `assert final expression` checks the final
configuration. A read-only `match name /pattern/` is true when the whole
input received so far matches the pattern; it updates before each handler.
Patterns support lowercase letters, `.`, `|`, `*`, `+`, `?` and parentheses.
The compiler also generates the Graphviz description described above.

## Custom extensions

The following are additions to the required FSL language:

| Extension | Example | Purpose |
|---|---|---|
| Named constants | `const STEP = 2` | Name an integer or Boolean value resolved at compile time without adding a state variable. |
| Update shorthand | `count += STEP` or `count++` | Write common integer register updates concisely; `-=`, `*=`, `/=`, `%=` and standalone `--` are also supported. |
| Additional arithmetic | `count = (count * 2) / 3 % 4` | Multiply, divide and take remainders with checked intermediates. |
| Regex DFA minimization | `./fslc --minimize input.fsl` | Optionally merge equivalent states in each regex DFA. |

Update shorthand is normalized to ordinary assignments after type checking,
so it follows the same overflow and assignment-wrapping rules. `--minimize`
uses Moore partition refinement on each regex DFA before combined FSM
generation. Equivalent matcher progress states can merge while preserving
match behavior; this can reduce the combined machine, though it need not.
Minimization is off by default and may change generated state numbers when
selected. It does not minimize the final combined FSM or raise the simulator's
100-transition limit. `--pretty` can be used independently or with `--minimize`;
it groups visual edges without minimizing the machine.

Regex compilation uses an open-addressed hash table to reuse previously found
NFA subsets. It still compares each candidate subset exactly and assigns DFA
IDs in discovery order. Hashing reduces expected lookup work but does not remove the possible
exponential growth of the DFA. The combined FSM state store remains linear.

### Enumerated registers

An enum register has its own domain of symbolic values:

```fsl
reg light : {RED, YELLOW, GREEN} = RED
on a { if GREEN != light { light = GREEN } }
```

Members are case-sensitive; lists may span lines and have a trailing comma.
Initialization and assignments use a member of the target domain. Equality and
inequality work in either operand order; arithmetic, ordering and update
shorthand do not. Separate register declarations define distinct types, even
if their members match. A member name may be reused in different domains but
may not collide with any register or constant. An unqualified member needs a
register or assignment target to provide its domain; `RED == GREEN` alone is
invalid. The compiler stores ordinals internally and prints symbolic values in
`.map`, `.dot` and `.pretty.dot`; `.fsm` and `.inputs` remain unchanged.

### Reachability and invariant verification

In addition to `assert final`, FSL supports:

```fsl
verify reachable condition == FORGIVEN
verify always count <= 10
```

`reachable` succeeds if at least one reachable configuration satisfies the
Boolean expression; `always` succeeds if every reachable configuration does.
They do not require a run. `assert final` instead checks only the final state of
an actual run and requires one, as specified by the assignment. The separate
`verify` construct preserves that rule. Assertions and verification statements
may be interleaved and are checked in source order. `verify`, `reachable` and
`always` remain available as ordinary identifiers in other contexts.

Each verification evaluates all reachable configurations, including
state 0 and states with distinct hidden matcher progress. If any evaluation
fails, such as division by zero, compilation fails even if an earlier state
already settled the property. Boolean short-circuiting still applies within each
expression. A false `always` reports a shortest counterexample; an unreachable
property reports that no state satisfies it. With `--trace`, successful
`reachable` verifications show a shortest witness and successful `always`
verifications show the number of checked states. An empty witness is written as
`""`. Witnesses are not part of the run, generated inputs or highlighting.

During a run, transitions are found directly in the existing BFS-ordered
array using a state row and the input letter's alphabet rank. The compiler
checks the selected record and preserves its transition index for tracing and
highlighting. This reduces transition lookup to constant time per input.

### Execution tracing

Use `./fslc --trace examples/desert.fsl` to stream the actual expanded run to
standard error. `--trace` combines with the other options in either order, for
example `./fslc --minimize --pretty --trace examples/shofar.fsl`. The generated
files are unchanged. A Desert excerpt is:

```text
Step 1 | 'h' (Hunger) | State 0 -> 2
  condition: FAITHFUL -> COMPLAINING

Step 3 | 'm' (Manna) | State 0 -> 0
  Self-loop; no net register changes
```

The trace includes initial and final visible values, net changes per input,
input descriptions, matcher progress and evaluated assertion results. It
follows the actual run, not BFS discovery. A state change with unchanged
visible values may indicate hidden regex progress; it is not a self-loop.
In that case, “no net visible register changes” also describes only the
starting and ending values.
Ordinary tracing does not show intermediate assignments inside a handler; a
self-loop can still execute statements that restore the original values. A missing run
is reported explicitly. A false assertion and an assertion evaluation error
are labeled separately; either retains the preceding trace and prevents output
publication. An observer output failure also stops compilation.

### Source-level execution tracing

Use `./fslc --trace-source examples/maasrot.fsl` for the ordinary execution
summary plus the actual handler's executed statements. The trace shows matcher
updates before each handler, condition results and selected branches, and each
assignment's original source text and before/after value. Integer assignments
that wrap identify the register's range. Missing handlers and self-loops are
explicit. Matchers whose visible value is unchanged can still report hidden
progress changes. `--trace-source` writes to stderr and can be combined with
`--trace`, `--pretty`, `--highlight` and `--minimize`; adding `--trace` does
not duplicate the detailed trace. No additional output files are created.

BFS generates the complete FSM first. During the actual run, detailed tracing
replays each handler using the same evaluator and matcher updates, then checks
all replayed values—including hidden matcher progress—against the stored FSM
destination. Verification witnesses are not replayed. Original statement
spans borrow the source buffer, so shorthand such as `grain -= kohen` remains
visible after normalization. Ordinary `--trace` still reports net transition
changes when used alone.

### Execution highlighting

`./fslc --highlight examples/desert.fsl` writes an additional
`desert.highlight.dot`. Render it with:

```sh
dot -Tsvg examples/desert.highlight.dot -o desert-highlight.svg
```

It does not require `--pretty` or `--trace`. All four options can be combined
in any order, for example:

```sh
./fslc --minimize --pretty --trace --highlight examples/shofar.fsl
```

The highlighted diagram retains every reachable state and transition. Orange
solid edges display an `xN` count for each executed input; gray dashed edges
show unexecuted inputs. A pair of states may have separate executed and
unexecuted edges. State labels and outlines show visited, unvisited and final
status while semantic fills and labels remain visible. Absorbing states use
hexagonal nodes in the highlighted diagram. The summary reports
state and transition coverage of this one execution, not source-code test
coverage. An explicit empty run visits and ends at state 0; an absent run is
identified without inventing a path. Other generated files are unchanged.
For the supplied runs, Desert visits 6/6 states and 11/78 transitions;
minimized Shofar visits 5/6 states and 7/18 transitions; Ma'asrot visits
25/25 states and 24/100 transitions.

### Input descriptions in pretty diagrams

Optional comments give input letters human-readable names:

```fsl
# @input h Hunger
# @input q Quail (Slav)
```

With `--pretty`, descriptions for letters in the actual alphabet appear in an
Input Legend below the graph, in declaration order. Unannotated and unused
letters are omitted. The first valid annotation for a letter wins; malformed
annotations and later duplicates remain ordinary comments and do not cause an
error. Descriptions can contain spaces and punctuation. A State Key explains
only the styles present in that machine. These comments do not alter the FSM
or any of the four required files.

## Original example machines

The three programs use a biblical or Jewish theme. Their rules are simplified
teaching models, not complete historical accounts or practical halachic
rulings. Counts below are for default compilation.

| Example and inspiration | Alphabet | Registers and demonstration | Features and size |
|---|---|---|---|
| [Desert](examples/desert.fsl): Bnei Yisrael's wilderness journey | `h` hunger, `w` thirst, `m` manna, `q` quail, `g` Golden Calf, `s` spies, `k` Korach, `p` punishment, `r` repentance, `i` intercession, `d` forgiveness, `l` second Luchot, `f` renewed faith | `condition` represents six recurring behavioral conditions. The run follows provision, the Golden Calf, and the spies; after forgiveness, the final punishment leads to `PUNISHED`. | Enum conditions, cycles and self-loops. **6 states, 78 transitions**. |
| [Shofar](examples/shofar.fsl): shofar combinations | `t` tekiah, `s` shevarim, `r` teruah | `complete` matches one or more `tsrt`, `tst`, or `trt` combinations. The run contains 30 individual sounds. | Regex alternation and repetition, hidden matcher states and optional minimization. **9 states, 27 transitions**. |
| [Ma'asrot](examples/maasrot.fsl): six harvest years before Shemitah | `t` terumah, `r` ma'aser rishon, `l` the Levi's terumah, `m` second tithe | `year` and `step` track progress; `grain`, `kohen` and `levi` track current-year values; `sheni` and `ani` accumulate second tithes. The run processes six 5,000-unit harvests. | Enum steps, the `HARVEST` constant, arithmetic, update shorthand and ordered assignments. **25 reachable states, 100 transitions**. |

For shofar, `--minimize` reduces the internal matcher from 9 states to 6. Its
DFA table covers all 26 lowercase letters, so it has 234 entries by default and
156 when minimized. The combined FSM also falls from 9 states to 6, with its
emitted transitions for the three-letter alphabet reduced from 27 to 18
(33.3%). Ma'asrot demonstrates that BFS
explores reachable configurations, not every combination allowed by register
bounds. Its sequential assignments calculate the Kohen's 149 units, Levi's
441, second tithe's 441 and remaining 3,969 each year.

With Graphviz 16.1.2, `--pretty` grouped displayed edges as follows. These
counts describe the diagram, not a reduction in underlying FSM transitions.

| Example | States | Original edges | Grouped edges | Reduction | Pretty SVG (pt) |
|---|---:|---:|---:|---:|---:|
| Desert | 6 | 78 | 21 | 73.1% | 1293 × 795 |
| Shofar | 9 | 27 | 19 | 29.6% | 1305 × 760 |
| Shofar with `--minimize` | 6 | 18 | 13 | 27.8% | 1278 × 595 |
| Ma'asrot | 25 | 100 | 49 | 51.0% | 6575 × 384 |

Dimensions depend on Graphviz, fonts and layout. Grouping makes repeated loops
and labels easier to distinguish, though dense graphs can still contain crossing
edges. The left-to-right layout makes Ma'asrot's long chain wide; zoom or scroll
to inspect it. Grouping and DFA minimization are separate operations.

A start arrow identifies state 0. States with a nonempty alphabet whose
transitions all return to themselves are labeled **absorbing**. For a machine
with exactly one match register, double-bordered purple nodes mark regex
acceptance; dashed red nodes marked **rejecting dead** cannot reach acceptance.
A dead state may be part of a cycle and need not be absorbing. These labels are
not final-assertion results. No regex acceptance is inferred for machines with
other registers; Ma'asrot's absorbing `FINISHED` state is not a failure.

## Testing

| Command | What it runs |
|---|---|
| `make test` | C unit tests and the AST-printer integration test. |
| `make simulator-check` | Simulator compatibility and compiler integration tests, including the examples. |
| `make check` | Both of the above and the compiler build. |
| `make test-sanitize` | C unit tests built with AddressSanitizer and UndefinedBehaviorSanitizer, where supported. |

The defaults are `FSM_DIR=../fsm` and `FSM_BIN=$(FSM_DIR)/fsm`; override them
with, for example, `make simulator-check FSM_DIR=/path/to/fsm FSM_BIN=/path/to/fsm/fsm`.
See [testing strategy and results](docs/TESTING.md) for coverage and verification status.

## Project structure

```text
src/       scanner, parser, semantics, evaluator, regex, FSM, run and output modules
include/   shared C interfaces
examples/  three original FSL programs
tests/     unit and shell integration tests
tools/     AST printer
build/     generated build products
```

See [architecture](docs/ARCHITECTURE.md) for the pipeline, algorithms and
ownership rules.

## Limitations and design decisions

The supplied unmodified simulator accepts at most 100 transitions. The compiler
defaults to the same limit, including with `--minimize`. The professor has
authorized higher limits: use `make MAX_TRANSITIONS=1000` to build with another
integer from 1 through 4,096. Machines above 100 transitions require a
correspondingly configured simulator; the supplied simulator is unchanged.
Running plain `make` restores the 100-transition build. Changing the setting
invalidates generated compiler and test binaries; shared-header changes also
trigger their rebuild. Limit diagnostics report the alphabet size, discovered
reachable states and their minimum required transitions, not a claimed total
number of reachable states. A pattern containing `.` adds all 26 letters to the
machine alphabet; patterns, handlers and run strings otherwise contribute their
literal letters. Regex DFA construction is eager and may grow rapidly for some
patterns. Expanded runs are held in memory. Register bounds are nonnegative
integer literals, and arithmetic intermediates are checked signed 64-bit values;
unary minus and regex escaping are not supported. General constant folding is not implemented. Output replacement uses four separate
file operations, or up to six with both optional diagrams, so rollback is best effort if a later
operation fails.

## Future development

See [roadmap](docs/ROADMAP.md) for submission work, open questions, and optional
language and performance ideas.

## Diagnostics

Fatal errors are reported on standard error with a category, source location
and, when available, a source line and caret. For example:

```text
example.fsl:4:14: evaluation error: division by zero

  4 | on b { x = 5 / x }
    |              ^
  Shortest failing input: "ab"
  Failing handler: b
  x = 0
```

Columns count source bytes, with CRLF treated as one logical newline; a standalone
carriage return remains horizontal whitespace. Tabs in excerpts expand to
eight-column stops.
Long lines are clipped around the error. Invalid locations omit the excerpt.
A handler failure reports a shortest input discovered by BFS, including the
letter that triggered the error, and visible values at the failure point.
Earlier assignments and match updates are already reflected in those values.
Verification evaluation errors instead show a shortest path to the failing
configuration; final assertion errors identify the actual run. Runs of at most
64 inputs are shown in full; longer runs show the first and last 32 inputs
and the exact total. This only limits diagnostic display. Allocation failures
while preparing temporary output paths are classified separately from output
filesystem errors. Diagnostic context is best effort: allocation failure cannot replace the primary error.
Compilation stops at the first fatal error before publishing outputs.
