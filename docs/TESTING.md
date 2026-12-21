# Testing

The lexer is implemented and tested independently. The complete `fslc`
compiler does not exist yet.

- `make test` builds and runs the lexer C unit tests through the test harness.
- `make test-sanitize` runs the lexer tests with address and undefined-behavior
  sanitizers, where supported. Its binary is separate from the normal tests.
- `make simulator-check` runs the supplied simulator's turnstile fixture and
  verifies its final state. The default simulator location is `../fsm`.
- `make check` runs both checks. It cannot build a compiler until source exists.
- `make -C ../fsm test` runs the simulator's own test suite separately.

Override the simulator location if needed, for example:

```sh
make simulator-check FSM_DIR=/path/to/fsm FSM_BIN=/path/to/fsm/fsm
```

`FSM_DIR` supplies the simulator's fixture paths; `FSM_BIN` selects the
executable. The simulator stays outside this repository. Once the compiler can
generate output, integration tests will also compare the simulator's final
state with the generated map and expected result.

When output generation is implemented, include an integration test that
compiles `example.fsl` containing `machine turnstile` and verifies that all
four outputs are named `turnstile.*` in the source file's directory.

`make`, `make debug`, and `make sanitize` intentionally report that no compiler
build exists yet. `make clean` removes the project's `build/` directory only.
When source is added, normal, debug, and supported sanitizer builds will use
separate build directories.
