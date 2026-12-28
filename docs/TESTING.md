# Testing

The compiler supports match registers, runs, final assertions, and the four output files.

- `make test` builds and runs C unit tests and AST printer integration tests.
- `make test-sanitize` runs the C unit tests with address and
  undefined-behavior sanitizers, where supported. Its binaries are separate
  from the normal tests.
- `make simulator-check` checks the supplied simulator, the test-only generated
  transitions, and the compiler's four turnstile output files. It also tests
  validation failures, output rollback, optional regex DFA minimization, and the three original example machines. The default simulator location is
  `../fsm`.
- `make check` runs both checks and builds `fslc`.
- `make -C ../fsm test` runs the simulator's own test suite separately.

Override the simulator location if needed, for example:

```sh
make simulator-check FSM_DIR=/path/to/fsm FSM_BIN=/path/to/fsm/fsm
```

`FSM_DIR` supplies the simulator's fixture paths; `FSM_BIN` selects the
executable. The simulator stays outside this repository. Integration tests
compare the simulator's final state with the generated map and expected result.

The compiler integration test compiles `input.fsl` containing
`machine turnstile` and checks all four `turnstile.*` files beside the source.

`make` builds `./fslc`. `make debug` builds `build/debug/fslc`;
`make sanitize` builds `build/sanitize/fslc` where sanitizers are supported.
`make clean` removes project build products, including `fslc` and `build/`.

To inspect a parsed program, run:

```sh
make build/test/print_ast
./build/test/print_ast path/to/program.fsl
```

This prints the syntax tree or a lexical/syntax error with its location. It
does not perform semantic checks or create compiler output files. The parser
allows leading blank and comment-only lines, and requires `machine` to be the
first meaningful declaration.

Regex unit tests cover whole-input matching, the supported operators, invalid patterns, and wildcard alphabet expansion. The compiler integrates the engine into state generation.

Semantic tests exercise declarations, types, name resolution and diagnostics, including named constants, declaration order, immutable names and checked constant expressions. Integration tests compare all four generated files against equivalent literal and explicit-assignment programs. Update-shorthand tests cover upper and lower wraparound, consecutive operations, invalid operands, read-only targets, overflow locations, and equivalence among increment/decrement, compound, and explicit assignments. Arithmetic tests cover precedence, checked multiplication, zero divisors, signed division and remainder, short-circuiting, and use with regex and the other extensions.
Evaluator tests exercise a single handler, copied input values, statement order,
range wrapping, overflow, and short-circuit conditions. Match values are advanced before the evaluator executes each handler.

State generation tests check exact turnstile numbering, discovery parent links,
alphabet ordering, unreachable configurations, empty alphabets, and the
100-transition boundary. Match tests cover hidden matcher progress, initial acceptance, handler ordering, multiple matchers, and wildcard alphabet expansion.

Run tests cover nested and empty repeats, false assertions, and oversized
counts. Integration tests compare exact output files and check that existing
outputs survive failed validation and an injected installation failure. A
second injected failure verifies that an unrestored backup is retained and its
path reported. Four separate file replacements cannot be atomic as a group;
if recovery itself fails, inspect the reported recovery copies.

Publication rejects an output path that is the source path. Since portable C11
does not provide a file-identity check, it also conservatively rejects an
existing output whose bytes exactly match the source: that output could be the
target of a source symlink. This can reject two distinct files with identical
contents; neither file is changed when that happens.

Optional minimization is exercised with `./fslc --minimize input.fsl`. Tests
compare default output against fixed pre-extension fixtures and check DFA
equivalence by BFS over pairs of original and minimized states for all 26
letters. Constructed DFAs cover equivalent accepting and rejecting states,
unreachable and dead states, single-state and uniformly accepting/rejecting
machines; injected allocation failures test cleanup. Integration tests cover
multiple match registers, handlers, assertions, no matchers, CLI errors,
transition limits, unchanged existing files, and the unmodified simulator.
Default and optimized state IDs may differ, so integration tests compare the
visible values at the simulator's final state rather than requiring equal IDs.
See the architecture document for measured examples and algorithm complexity.

The example integration tests compile temporary copies in default and minimized
modes, check all four output files, compare simulator final states with maps,
and exercise alternative and invalid inputs. They check the complete approved
desert transition table, shofar's minimized state mapping, and ma'asrot's
out-of-order self-loops and annual allocations. If Graphviz `dot` is installed,
the tests also render each generated diagram to temporary SVG files.
