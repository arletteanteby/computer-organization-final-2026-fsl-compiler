# Testing and verification

Tests use C unit programs and POSIX shell integration scripts. They run from
the compiler repository root; compiler integration uses temporary directories
and the separately built professor simulator. See [architecture](ARCHITECTURE.md)
for the algorithms and [roadmap](ROADMAP.md) for outstanding work.

## Build and test commands

```sh
make                         # build ./fslc
make -C ../fsm               # build the separate simulator
make test                    # C unit tests and AST-printer integration
make simulator-check         # simulator and compiler integration tests
make check                   # both test groups
make test-sanitize           # C unit tests with ASan and UBSan, if supported
make -C ../fsm test          # simulator's own tests
```

`make debug` and `make sanitize` build separate debug and sanitized compilers.
Sanitized unit binaries live in `build/sanitize/`; `make test-sanitize` runs
unit tests, not the shell integration suite. `make clean` removes `build/`,
`fslc`, and `fslc.dSYM`.

`FSM_DIR ?= ../fsm` selects the simulator repository and its fixture paths;
`FSM_BIN ?= $(FSM_DIR)/fsm` selects the executable. For another location:

```sh
make simulator-check FSM_DIR=/path/to/fsm FSM_BIN=/path/to/fsm/fsm
```

The simulator must be the supplied, unmodified version for compatibility
checks. No simulator source or fixture is copied into this repository.

## Existing unit coverage

| Test | Coverage |
|---|---|
| `tests/unit/test_lexer.c` | Tokens, locations, keywords and operators; invalid characters, strings, patterns and punctuation. |
| `tests/unit/test_parser.c` | Declarations, nested blocks, expression precedence, AST printing, malformed grammar/run items and top-level run boundaries. |
| `tests/unit/test_semantic.c` | Name resolution, duplicate and undeclared names, types, constants, read-only targets, handler errors, shorthand normalization, sequential evaluation, wrapping and checked arithmetic. Tests include overflow, zero divisors, signed division/remainder and short-circuiting. |
| `tests/unit/test_regex_subsets.c` | Forced collisions, wraparound, zero/empty subsets, resize stability and table-allocation failure cleanup. |
| `tests/unit/test_regex.c` | Matching and malformed patterns; minimization on constructed and compiled DFAs; start acceptance, dead and unreachable states, single/all-accepting/all-rejecting cases; injected minimizer allocation failures. |
| `tests/unit/test_transition_lookup.c` | Direct lookup versus an independent linear search, observer indices, sparse/full alphabets, invalid requests and malformed tables. |
| `tests/unit/test_fsm.c` | State-store equality and growth, BFS reachability, exact turnstile numbering, sorted alphabets, empty alphabets, hidden matcher progress, matcher-before-handler ordering, multiple matchers, wildcard alphabet and transition limits. |
| `tests/unit/test_run.c` | Run expansion, nested and zero repeats, empty input, false assertions and oversized counts. |

The minimization equivalence test performs BFS over pairs of original and
minimized DFA states, comparing acceptance and following all 26 letters from
each reachable pair. Other tests compare shorthand and named-constant programs
with equivalent explicit/literal programs. This is coverage of selected cases,
not an exhaustive proof of all FSL programs.

## Existing integration and end-to-end coverage

`tests/run_tests.sh` runs unit binaries and `tests/integration/print_ast.sh`.
`make simulator-check` runs the following scripts:

- `simulator.sh` checks the unmodified simulator against its supplied
  turnstile fixture; `generated_fsm.sh` checks a generated turnstile machine.
- `compiler.sh` compares all four turnstile outputs with reviewed expected
  files/text, runs the simulator, checks extensions and invalid programs, and
  exercises output staging, injected installation failures, rollback and a
  retained recovery copy. It also checks source/output conflicts and a possible
  source symlink alias.
- `minimization.sh` checks exact default fixtures, optimized statistics,
  `/a|b/`, wildcard transition-limit examples, multiple matchers and handlers,
  no-matcher programs, CLI errors and assertions. It compares visible final
  values across modes because state IDs may differ.
- `pretty.sh` expands grouped labels and compares every source/input/destination
  triple with the original `.fsm`, checks state labels, flag combinations,
  determinism and byte-for-byte equality of the four required outputs. It tests
  empty alphabets, the 100-transition example, source conflicts, and injected
  fifth-file staging, installation and restoration failures.
- `examples.sh` compiles temporary copies of the three examples, checks output
  counts and DOT/map/transition consistency, exercises alternative inputs,
  compares default and minimized behavior, and runs the simulator. It checks
  the desert transition table, shofar quotient mapping and ma'asrot's 100
  transitions and out-of-order self-loops. If `dot` is available, it renders
  temporary SVG files.

Expected values come from reviewed fixtures, explicit equivalent FSL programs,
state/transition properties and the original examples' assertions. Scripts
read the simulator's reported final state ID and look up the corresponding
`.map` entry. Exact 100-transition acceptance and rejection above 100 are
covered. Failure tests check that existing output files are preserved where
rollback succeeds; four to six replacements cannot be atomic,
and a failed restoration can retain a named backup.

## Verification status

- **Executed locally:** `make check`, `make test-sanitize`, and
  `make -C ../fsm test` passed on macOS during the documentation cleanup; the
  simulator suite reported 23 passed. The examples' default counts were also
  checked: desert 6/78, shofar 9/27, and ma'asrot 25/100 states/transitions;
  shofar minimized to 6/18.
- **Outstanding:** build and run the tests and simulator on Ada Linux. Portable
  C11 and sanitizer success on macOS do not establish Ada compatibility.
- **Executed locally:** Graphviz 16.1.2 rendered the default and pretty desert,
  shofar, minimized shofar and ma'asrot diagrams to SVG for visual inspection.
  The example and pretty integration tests also render when `dot` is available.
- **Executed locally:** `make sanitize` and
  `FSLC_BIN="$(pwd)/build/sanitize/fslc" sh tests/integration/pretty.sh`
  exercised pretty output with ASan/UBSan; fault injection used the separately
  built test binary. Explicit LeakSanitizer `detect_leaks=1` is unsupported on
  this macOS environment.
- **User-reported leak checks:** on macOS 26.1, Arlette ran `leaks -atExit`
  with `--pretty` for desert and ma'asrot, and with `--pretty --minimize` for
  shofar. Each report showed 0 leaks. The reports also state the processes were
  not debuggable and memory inspection was restricted, so these results cover
  the reported runs and are not a guarantee for every input or failure path.
- **Before submission:** rerun the relevant checks on the final commit and
  record any environment-specific failures. The [roadmap](ROADMAP.md#future-testing-improvements)
  retains optional broader testing proposals.

## Enumerated registers

Parser and semantic unit tests cover enum lists, source locations, contextual
resolution, distinct domains, collisions, incompatible types and evaluation.
`tests/integration/enums.sh` compares the official enum-based Desert and
Ma'asrot examples against independent integer fixtures in
`tests/fixtures/integer-examples/`. It compares simulator inputs and transitions
byte for byte, translates symbolic maps to ordinals, and checks DOT labels,
flags, simulator results and output preservation on failure.

`tests/unit/test_visual.c` checks reverse reachability on a synthetic graph with
a multistate rejecting cycle, accepting and rejecting absorbing states, partial
self-loops, and an empty alphabet. `tests/integration/pretty.sh` verifies visible
classifications on Shofar, Ma'asrot, mixed-register and accepting-initial
machines, and continues to expand grouped labels against all FSM transitions.
Locally, `make check`, `make test-sanitize` and `make -C ../fsm test` passed;
the last reported 23 passing simulator tests. The examples, enum comparison and
pretty integration scripts also passed with the ASan/UBSan compiler build.
Graphviz 16.1.2 rendered before-and-after SVGs for all three examples and
minimized Shofar. Ma'asrot's long chain remains very wide in the pretty layout.

## Input legends

`tests/unit/test_lexer.c` checks source-slice locations, annotation order,
duplicates, malformed comments and text inside a regex token.
`tests/integration/legend.sh` compares all four required outputs for annotated
and unannotated programs; checks partial, unused, malformed and duplicate
annotations, ordering, all 26 letters, empty alphabets and relevant style keys;
renders punctuation and markup-like descriptions when Graphviz is available;
and injects a legend-staging failure to verify rollback. Existing pretty tests
still expand grouped edges and compare every actual transition.

## Execution tracing

`tests/unit/test_run.c` exercises observer events, failed assertions and an
observer failure at every event stage, typed errors, and primary-error priority.
`tests/integration/trace.sh` compares each traced transition
with the unmodified simulator and checks net register changes against the map.
It covers flag permutations, output identity, enums and input descriptions,
self-loops, hidden and multiple matchers, repeated inputs, empty and absent runs,
false assertions, division/remainder by zero, checked overflow, a closed trace
stream and a 10,000-step run. It checks source locations, earlier assertion
counts and preservation of existing files after failures. Default and
minimized Shofar traces are compared after every input.

## Execution highlighting

`tests/unit/test_highlight.c` covers collection, empty and absent runs, repeated
counts and overflow. `tests/integration/highlight.sh` expands every highlighted
edge against the generated FSM and independently checks counts, visited states,
final state and coverage summary against the professor's simulator. It covers
option permutations, trace compatibility, grouped letters with different counts,
self-loops, nested repeats, 10,000 steps, semantic-state overlaps, empty and
absent runs, failed assertions and six-file staging/rollback failures.
Locally, `make check`, `make test-sanitize`, the sanitized highlighting
integration suite and `make -C ../fsm test` passed; the simulator reported
23 passing tests. Graphviz rendered all three examples and minimized Shofar.
The fault-injection cases use the separate non-sanitized fault-test compiler.

## Reachability and invariant verification

`tests/unit/test_verification.c` checks BFS-ordered witnesses, initial-state
paths, full-state evaluation, short-circuiting and injected witness-allocation
failure. `tests/integration/verification.sh` tests contextual identifiers,
Boolean validation, mixed source order, empty and absent runs, enum and constant
expressions, hidden matcher progress and default/minimized machines. It replays
witnesses with the unmodified simulator, checks shorter fixture inputs, compares
all generated files with and without verification, and checks failure rollback.
It also checks contextual names, the required run for `assert final`, rejected
legacy syntax, parser locations, and the verification statement location when
witness allocation fails. Tracing counts verification and final assertions
separately.
The integration script also runs with a sanitized compiler build.

## Enhanced diagnostics

`test_diagnostics` checks exact source and caret output, tab expansion, CRLF,
EOF, absent locations and missing final newlines. `diagnostics.sh` checks BFS
tie ordering, alternative and first-transition failures, partial assignments,
match/enum/Boolean values, verification paths, actual runs, short circuiting,
regex and arithmetic errors, output preservation and witness-allocation
failure. Existing exact diagnostic checks retain their locations and messages
with the added categories. Run the integration suite with a sanitized compiler
using `FSLC_BIN="$(pwd)/build/sanitize/fslc" sh tests/integration/diagnostics.sh`;
fault injection uses the separately built test compiler.

The diagnostics integration suite compares complete LF and CRLF diagnostics
for beginning, middle and end-of-line errors, EOF, empty and mixed lines, and
checks standalone CR behavior. It checks actual-run display at 0, 3, 64 and 65
inputs, a 100,064-input nested run with distinct ends, assertion evaluation
errors and unchanged successful `.inputs` output. Lexer unit tests also check
that original byte offsets survive CRLF. Compiler integration injects separate
staging and backup path-allocation and creation failures, tests preservation
and temporary cleanup, and checks primary-error priority on failed rollback.
For sanitized fault injection, build `build/sanitize/fslc_fault` and set
`FSLC_FAULT_BIN` to that binary when running `tests/integration/compiler.sh`.

## Source-level tracing

`test_source_trace` checks observer events, source configuration immutability,
observer failure and detection of visible and hidden-state replay mismatches.
`source_trace.sh` checks original normalized statements, wraparound, sequential
and unchanged assignments, nested branches and short circuiting, match ordering,
missing handlers, self-loops, source spans, error cleanup and all flag subsets.
It compares all applicable generated files and simulator output with tracing
disabled, and checks all three official examples and minimized Shofar. A
compensating-assignment self-loop checks ordinary net-change wording and
individual source events, including a state change with hidden matcher progress
and no net visible change. Allocation, closed-stream, final-assertion and
verification failures each test all six sentinel outputs, clean directories
and temporary-file cleanup. Run the
suite against the sanitized compiler with `FSLC_BIN="$(pwd)/build/sanitize/fslc"`
and, after building `build/sanitize/fslc_fault`, set `FSLC_FAULT_BIN` to that
binary for allocation-failure injection.

## Parser boundaries and configurable transition limit

Parser and verification integration tests cover a required newline after the
last run item, including CRLF, comments, nested repeats and EOF. Run
`sh tests/integration/build_config.sh` separately to test invalid settings,
rapid default/extended switches, wildcard ordering and the 4,096-transition
ASan/UBSan build. It restores the default configuration; extended machines are
checked independently of the unmodified 100-transition simulator.
`sh tests/integration/header_dependencies.sh` checks indirect-header rebuilds
and unchanged incremental builds. Graphviz allocation-failure tests cover
both scratch arrays with existing outputs and rollback.

## Regex subset lookup

The subset unit tests force every key to the same hash, test bounded probing
and failure at initialization and successive resizes, then compare a complete
DFA with normal hashing. `tests/integration/regex_baseline.sh` accepts four
explicit baseline/candidate compiler and DFA-dump paths and compares complete
DFA tables, all generated output formats, traces and verification failures.
The baseline executable is built temporarily from the previous commit rather
than retained as a second production implementation.

## Direct run-transition lookup

The transition unit test compares every state and letter against a linear
reference, including an extended-build fixture. The integration suite checks
nested runs, sparse and wildcard alphabets, missing handlers, highlighting and
source replay. `tests/integration/transition_baseline.sh` accepts baseline and
candidate compilers and compares all three examples, traces, generated files,
verification and simulator output. `transition_extended.sh` compares a
600-transition machine independently of the original simulator.

## Example verification and diagram workflow

`tests/integration/verification.sh` checks every official property, replays
shortest witnesses in the simulator, and compares all six generated files
against copies without verification in default and minimized modes.

`make diagrams` uses Graphviz to render ten SVGs under `build/diagrams/`,
without writing into `examples/`. Use `make DOT=/path/to/dot diagrams` to
select another executable. `make diagram-check` tests generation, repetition,
missing Graphviz, rendering and compiler failures, and cleanup in an isolated
copy. It skips when the selected Graphviz executable is unavailable.
