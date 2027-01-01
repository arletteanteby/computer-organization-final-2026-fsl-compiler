# Testing and verification

Run commands from the compiler repository root. The integration suite uses a
separate, unmodified professor simulator. The default location is `../fsm`;
override `FSM_DIR` and `FSM_BIN` if it is elsewhere.

```sh
make -C ../fsm
make
make test                    # unit tests and AST printer
make simulator-check         # compiler/simulator integrations
make check                   # both groups
make test-sanitize           # ASan/UBSan unit tests
make sanitize                # ASan/UBSan compiler
make -C ../fsm test
make diagrams                # optional Graphviz SVGs
make diagram-check           # isolated diagram tests; skips without dot
```

For example, run integrations with the sanitized compiler and the fault-enabled
sanitized compiler:

```sh
make sanitize build/sanitize/fslc_fault
for suite in examples verification trace source_trace highlight minimization diagnostics; do
  FSLC_BIN="$PWD/build/sanitize/fslc" \
  FSLC_FAULT_BIN="$PWD/build/sanitize/fslc_fault" \
    sh "tests/integration/$suite.sh"
done
```

`make MAX_TRANSITIONS=1000` tests an extended build; ordinary `make` returns to
the default of 100. Above 100 transitions, compare generated artifacts directly
or use a compatible simulator. The original simulator remains limited to 100.
Shared headers and the configuration stamp trigger rebuilds of compiler and test
binaries. `make clean` removes generated binaries and diagrams.

## Unit tests

| File in `tests/unit/` | Main coverage |
|---|---|
| `test_lexer.c`, `test_parser.c` | Tokens, source positions, CRLF, syntax, precedence and run boundaries. |
| `test_semantic.c` | Names, types, enums, normalization, arithmetic, wrapping and short-circuiting. |
| `test_regex.c` | Regex behavior and invalid patterns; minimized/unminimized DFA equivalence and minimizer allocation failures. |
| `test_regex_subsets.c` | Forced hash collisions, wraparound, duplicate/empty subsets, resizing and allocation failure. |
| `test_fsm.c`, `test_transition_lookup.c` | BFS order, state store, limits, matcher progress and direct lookup against an independent linear reference. |
| `test_run.c`, `test_verification.c` | Run expansion, assertions, verification, shortest witnesses and failure handling. |
| `test_source_trace.c`, `test_highlight.c` | Replay events and consistency, invalid matcher states, observers and execution statistics. |
| `test_diagnostics.c`, `test_source_failure.c` | Source excerpts and primary source-read failure preservation. |
| `test_visual.c` | State classification for Graphviz. |

Regex minimization equivalence explores pairs of original and minimized DFA
states and compares acceptance and all 26 transitions. Selected tests establish
regressions, not correctness for every possible FSL program.

## Integration and comparison tests

| File in `tests/integration/` | Main coverage |
|---|---|
| `simulator.sh`, `generated_fsm.sh`, `generate_turnstile.c` | Supplied simulator and generated turnstile compatibility. |
| `compiler.sh`, `output_fault.c` | Golden required files, syntax and semantic failures, staging, injected file failures and rollback. |
| `examples.sh`, `enums.sh` | Three official examples, simulator results, exact machine dimensions and enum/integer fixture comparisons. |
| `minimization.sh`, `regex_baseline.sh` | Minimized behavior, flags and full DFA/output comparisons against supplied temporary baseline binaries. |
| `pretty.sh`, `legend.sh`, `highlight.sh` | Graph structure, classifications, input legends, actual-run frequencies and output preservation. |
| `trace.sh`, `source_trace.sh` | Trace paths against the simulator, original statement spans, replay consistency and failure handling. |
| `verification.sh`, `diagnostics.sh` | Verification and witness replay, assertions, source locations, failure context and output preservation. |
| `transition_lookup.sh`, `transition_baseline.sh`, `transition_extended.sh` | Lookup consistency with highlighting and tracing; baseline comparisons, including a 600-transition fixture. |
| `build_config.sh`, `header_dependencies.sh` | Configurable limits and incremental rebuild behavior; invoke these standalone scripts explicitly. |
| `diagrams.sh` | Ten nonempty SVGs, repeated generation, missing renderer and failure cleanup in a temporary copy; run with `make diagram-check`. |
| `print_ast.sh` (using `tools/print_ast.c`) | AST-printer output and support code. |

`tests/run_tests.sh` runs unit binaries and the AST printer test;
`make simulator-check` invokes the compiler integration suites. The separate
baseline scripts require the explicit compiler or DFA-dump arguments documented
in those scripts; a prior committed build is used temporarily, not retained as a
second implementation. Examples and integration fixtures are copied before
compilation. Some graph tests render SVGs only when `dot` is present.

Output tests inject allocation, staging, backup, rename and observer failures.
They compare pre-existing outputs against saved bytes and check cleanup;
rollback is best effort if restoration itself fails. Diagnostics tests check
categories, source positions and caret alignment, witnesses and snapshots.

## Verification record

- **Executed locally:** on macOS, a clean temporary copy passed `make`, `make
  check`, `make test-sanitize`, `make sanitize`, `make diagrams` and `make
  diagram-check`. The simulator's `make test` reported 23 passed. Default
  example state/transition counts are 6/78, 9/27 and 25/100; minimized Shofar
  is 6/18. The examples, verification, trace, source-trace, highlight,
  minimization, diagnostics and transition-lookup integrations also passed
  with the sanitized compiler. The temporary checkout switched to a 1,000
  transition build, passed the lookup test, then rebuilt the default. The
  standalone build-configuration suite also passed at the 4,096 maximum under
  ASan/UBSan; shared-header incremental rebuild checks passed.
  The local environment reported Apple clang 17.0.0, Darwin 25.1.0 and
  Graphviz 16.1.2.
- **Previously reported by the user:** macOS `leaks -atExit` reported zero leaks
  for selected pretty-example runs. Those reports noted restricted memory
  inspection and do not establish leak freedom for other paths.
- **Environment limitation:** macOS AddressSanitizer in this environment reports
  `detect_leaks=1` unsupported; ASan/UBSan tests do not replace LeakSanitizer.
- **Outstanding:** build and run on Ada Linux. Record the compiler version,
  date, commands, results and any unsupported checks here after running them.
  Do not infer Ada success from the macOS results.
