# Testing

The lexer, parser, semantic validation, single-handler evaluator, and state
generation are implemented and tested. The complete `fslc` compiler does not
exist yet.

- `make test` builds and runs lexer, parser, semantic, evaluator, and state
  generation C unit tests and AST printer integration tests.
- `make test-sanitize` runs the C unit tests with address and
  undefined-behavior sanitizers, where supported. Its binaries are separate
  from the normal tests.
- `make simulator-check` runs the supplied simulator's turnstile fixture and a
  test-only serialization of generated turnstile transitions. It compares the
  transitions, simulator final state, and expected final register values. The
  default simulator location is `../fsm`.
- `make check` runs both checks. It cannot build a compiler until source exists.
- `make -C ../fsm test` runs the simulator's own test suite separately.

Override the simulator location if needed, for example:

```sh
make simulator-check FSM_DIR=/path/to/fsm FSM_BIN=/path/to/fsm/fsm
```

`FSM_DIR` supplies the simulator's fixture paths; `FSM_BIN` selects the
executable. The simulator stays outside this repository. Once the compiler can
generate output, integration tests will also compare the simulator's final
state with the generated map and expected result once map output exists.

When output generation is implemented, include an integration test that
compiles `example.fsl` containing `machine turnstile` and verifies that all
four outputs are named `turnstile.*` in the source file's directory.

`make`, `make debug`, and `make sanitize` intentionally report that no compiler
build exists yet. `make clean` removes the project's `build/` directory only.
When source is added, normal, debug, and supported sanitizer builds will use
separate build directories.

To inspect a parsed program, run:

```sh
make build/test/print_ast
./build/test/print_ast path/to/program.fsl
```

This prints the syntax tree or a lexical/syntax error with its location. It
does not perform semantic checks or create compiler output files. The parser
allows leading blank and comment-only lines, and requires `machine` to be the
first meaningful declaration.

Semantic tests exercise declarations, types, name resolution and diagnostics.
Evaluator tests exercise a single handler, copied input values, statement order,
range wrapping, overflow, and short-circuit conditions. Programs containing
match registers cannot yet be evaluated; matcher execution is milestone seven.

State generation tests check exact turnstile numbering, discovery parent links,
alphabet ordering, unreachable configurations, empty alphabets, and the
100-transition boundary. Match-containing programs are rejected by generation
until matcher state is available. The simulator integration uses a test-only
adapter; it does not implement or test the production output files.
