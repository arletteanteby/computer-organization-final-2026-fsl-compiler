# FSL Compiler

A portable C11 compiler for Finite State Language (FSL), developed for Computer
Organization (COMP 2113) by Arlette Anteby. It builds a breadth-first-numbered
finite-state machine and checks the supplied run, final assertions and optional
state-space properties. Its `.fsm` and `.inputs` files run on the
[professor's unmodified simulator](https://github.com/ashamash/fsm).

## Prerequisites

A C11 compiler, `make` and a POSIX shell are required. Integration tests use
the separately built simulator. Graphviz `dot` is optional for rendering SVGs;
sanitizer targets require compiler support for AddressSanitizer and UBSan.

## Building the compiler

```sh
git clone https://github.com/ashamash/fsm.git ../fsm  # if needed
make -C ../fsm
make
```

The default compiler limit is 100 transitions, matching the original simulator.
`make MAX_TRANSITIONS=1000` selects another build limit; values from 1 to 4,096
are accepted. A machine with more than 100 transitions requires a correspondingly
configured simulator: the professor's original simulator remains limited to 100.
Changing the setting rebuilds affected binaries; ordinary `make` restores 100.

## Quick start

Compile a copy so generated files do not enter the examples directory:

```sh
example_dir=$(mktemp -d)
cp examples/shofar.fsl "$example_dir/"
./fslc --trace "$example_dir/shofar.fsl"
../fsm/fsm "$example_dir/shofar.fsm" "$example_dir/shofar.inputs"
cat "$example_dir/shofar.map"
```

The simulator reports a final state ID; the map gives its visible register
values. `--trace` also reports the example's verification witness on stderr.

## Running the compiler and simulator

```sh
./fslc [--minimize] [--pretty] [--trace] [--trace-source] [--highlight] [--] source.fsl
../fsm/fsm path/machine.fsm path/machine.inputs
```

The declared machine name supplies the output basename in the source file's
directory. Source and simulator paths can differ; use `--` before a source path
beginning with `-`. Errors go to stderr and produce a nonzero exit status.

## Generated output files

| File | Contents |
|---|---|
| `.fsm` | One `state:letter>state` transition per line. |
| `.inputs` | Expanded run, one input letter per line. |
| `.map` | State IDs and visible register values. Hidden matcher progress can distinguish otherwise identical rows. |
| `.dot` | Standard Graphviz state and transition graph. |
| `.pretty.dot` | Optional grouped, styled graph from `--pretty`. |
| `.highlight.dot` | Optional actual-run highlighting and frequencies from `--highlight`. |

Outputs are staged before publication; existing files are restored on a failed
installation where rollback succeeds. Multi-file replacement is not atomic;
a failed restoration can leave a named recovery backup.

## Supported FSL language

The required language includes `machine`, bounded integer and Boolean `reg`,
`match` regular expressions, `on` handlers with assignments and nested `if` /
`else`, expressions, `run` strings and nested `repeat`, and `assert final`.
Handlers execute sequentially, match registers update before handlers, and
integer assignments wrap within their declared range. A missing handler leaves
ordinary registers unchanged. Regex operators are lowercase letters, `.`, `|`,
concatenation, `*`, `+`, `?` and parentheses; `.` adds all 26 lowercase letters
to the alphabet. Comments begin with `#`. Top-level declarations are separated
by newlines; runs may span lines and contain whitespace-separated items.

```fsl
machine counter
reg count : 0..3 = 0
on a { count = count + 1 }
run repeat 2 { "a" }
assert final count == 2
verify reachable count == 3
```

Expressions include `+`, `-`, comparisons, `&&`, `||` and `!`; optional
arithmetic adds `*`, `/` and `%`. Logical operators short-circuit. The
compiler detects invalid syntax, names, types, bounds, handlers, regexes,
transition limits and failed assertions before publishing output.

## Custom extensions

- **Language:** named constants, compound assignments, increment/decrement,
  multiplication/division/remainder and enumerated registers.
- **Optimization:** optional minimization of each regex DFA; the combined FSM
  is not minimized.
- **Debugging and visualization:** pretty graphs, `# @input` descriptions,
  execution and source-level tracing, highlighting with transition frequencies
  and coverage, and source-line diagnostics with failure context. Evaluation
  errors can include a shortest triggering input and register values.
- **Verification:** `verify reachable` and `verify always` examine reachable
  configurations independently of the actual run. Reachability witnesses and
  invariant counterexamples are shortest in input length.

These extensions supplement the required run assertions and Graphviz output.
A final assertion requires a run; a verification statement does not.

## Command-line options

| Option | Effect |
|---|---|
| `--minimize` | Minimize each regex DFA before combined-state generation; report counts on stderr. |
| `--pretty` | Add grouped and styled `.pretty.dot` output. |
| `--trace` | Stream actual run transitions, net register changes and verification results to stderr. |
| `--trace-source` | Include execution tracing with original statements, branches and assignment values by replaying actual handlers. |
| `--highlight` | Add `.highlight.dot` with visited states and transition frequencies. |
| `--` | End option parsing, allowing a source path beginning with `-`. |

For example, `./fslc --minimize --pretty --highlight "$example_dir/shofar.fsl"`
combines graph and matcher options. `--trace --trace-source` produces one
integrated source trace. No tracing occurs unless requested.

## Official examples

| Example | Model and concepts | States / transitions | Run / final state | Independent verification |
|---|---|---:|---:|---|
| [Desert](examples/desert.fsl) | A simplified recurring model of events in the desert; enum conditions and input descriptions. | 6 / 78 | 12 / 4 | Repenting, forgiven and punished are reachable. |
| [Shofar](examples/shofar.fsl) | Valid sound combinations; regex matcher and hidden progress. | 9 / 27 | 30 / 5 | A complete combination is reachable. |
| [Maasrot](examples/maasrot.fsl) | Six years of grain allocation; sequential arithmetic and enum stages. | 25 / 100 | 24 / 24 | Allocation bound, reachable completion, final-grain invariant. |

Counts are for default compilation. Minimized Shofar has 6 states and 18
transitions. The examples are teaching models, not exhaustive historical or
practical halachic accounts.

## Graphviz visualization

```sh
make diagrams                 # requires dot
make DOT=/path/to/dot diagrams
```

Ten SVGs are generated under `build/diagrams/`, including standard, pretty and
highlighted versions for each example and a minimized pretty Shofar. The target
uses temporary source copies and regenerates its outputs. `make clean` removes
them. Alternatively, render an individual `.dot` file with
`dot -Tsvg machine.dot -o machine.svg`.

## Testing

| Command | Purpose |
|---|---|
| `make` | Build `fslc`. |
| `make debug` | Build `build/debug/fslc`. |
| `make sanitize` | Build the ASan/UBSan compiler. |
| `make test` | Run C unit tests and the AST-printer integration test. |
| `make test-sanitize` | Run sanitized C unit tests. |
| `make simulator-check` | Run compiler and simulator integration tests. |
| `make check` | Run `test` and `simulator-check`. |
| `make diagrams` | Render the example SVGs; requires Graphviz. |
| `make diagram-check` | Test diagram generation in an isolated copy; skips if Graphviz is unavailable. |
| `make clean` | Remove build artifacts and generated diagrams. |

The simulator path can be overridden with `FSM_DIR` and `FSM_BIN`. See
[testing](docs/TESTING.md) for sanitized integration commands and coverage.

## Project structure

`src/` contains compiler modules; `include/` contains their C interfaces;
`examples/` contains the three machines; `tests/` holds unit, integration and
fixture tests; `tools/` contains the AST printer and diagram script. `build/`
contains ignored generated files.

## Limitations and design decisions

The compiler reports the first fatal error. Regex DFAs are built eagerly and
can grow exponentially. Combined configurations use linear state lookup;
actual-run transitions use direct indexing. Runs are expanded in memory, and
recursive parsing and evaluation have no artificial depth limit. The compiler
defaults to the simulator's 100-transition limit; output publication uses
best-effort rollback rather than an atomic multi-file transaction.

See [architecture](docs/ARCHITECTURE.md) for algorithms and ownership,
[testing](docs/TESTING.md) for verification, and [roadmap](docs/ROADMAP.md)
for open submission tasks and deferred ideas.
