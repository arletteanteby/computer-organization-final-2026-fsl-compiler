# FSL Compiler

Computer Organization (COMP 2113) final project — Arlette Anteby.

`fslc` is a planned C compiler that translates Finite State Language (FSL) programs into finite state machines compatible with Professor Shamash's unmodified [FSM simulator](https://github.com/ashamash/fsm).

## Project status

The lexer, parser, semantic validation, single-handler evaluator, and deterministic state generation are implemented and tested for programs without match registers. Match evaluation, run/assertion execution, and production output generation remain planned. Build the required language and verify simulator compatibility before adding extensions. The usage commands below describe the target interface.

## Planned extensions

| Initial feature | Purpose |
|---|---|
| Named constants | Declare integer or Boolean values such as `const STEP = 2` before use. Constants take no state slots. |
| Compound assignment | Use `+=`, `-=`, then `*=`, `/=` and `%=` with the corresponding arithmetic operators. |
| Increment/decrement | Use `count++` or `count--` as a standalone statement. |
| Additional arithmetic | Support multiplication, integer division and remainder with `*`, `/` and `%`. |

These are four planned features. For the three-extension requirement, count the two update shorthands together unless the professor confirms they qualify separately.

Normalization translates shorthand into ordinary assignments and folds safe constant expressions. We document constant folding as a compiler optimization and count the language features above toward the extension requirement.

Execution tracing, Graphviz execution path highlighting, source-level tracing, reachability assertions, `else if` and `switch` are future possibilities. Dead code elimination is excluded.

## Intended usage

```sh
make
./fslc examples/turnstile.fsl
```

The compiler will produce `<machine>.fsm`, `<machine>.inputs`, `<machine>.map`, and `<machine>.dot` in the source file's directory. The first two will run with the supplied simulator. Graphviz can render the DOT file.

## First milestone

Keep the supplied simulator in a sibling directory. Run `make` and `make test` there first. This repository has a setup-stage Makefile and a small test harness. Compiler build targets will become available when source is added; currently they report that the build is unavailable. See [testing instructions](docs/TESTING.md) for the checks available now.

| Target | Purpose |
|---|---|
| `make` | Build `fslc` with the system C compiler |
| `make clean` | Remove only project build products |
| `make test` | Run C unit tests and shell integration tests |
| `make test-sanitize` | Run unit tests with supported sanitizers |
| `make debug` | Build with debugging symbols |
| `make sanitize` | Build with address and undefined-behavior checks where supported |
| `make check` | Build, run the regression suite and check simulator compatibility |
| `make simulator-check` | Check the supplied simulator's turnstile fixture |

## Development

- Write portable C11 and validate on `ada.sterncs.net` (Linux).
- Implement the scanner, parser and regex engine ourselves; no parser generators or regex libraries.
- Keep the professor's simulator unchanged.
- Use incremental, meaningful commits and tests. All submitted code must be understood by the student.
- Submit three original runnable FSL examples under `examples/` and three custom extensions in addition to mandatory features.
- The assignment requires a public GitHub repository; keep private during development only if appropriate, and verify visibility before submission.

See [architecture and implementation plan](docs/ARCHITECTURE.md) for design choices, requirements, and extension milestones. [AGENTS.md](AGENTS.md) provides coding-assistant guidance.
