# FSL Compiler

Computer Organization (COMP 2113) final project — Arlette Anteby.

`fslc` is a planned C compiler that translates Finite State Language (FSL) programs into finite state machines compatible with Professor Shamash's unmodified [FSM simulator](https://github.com/ashamash/fsm).

## Project status

The compiler handles required FSL programs, including match registers. It generates the four output files, executes runs and checks final assertions. Named constants, update shorthands, additional arithmetic, and optional regex DFA minimization are implemented.

## Planned extensions

| Initial feature | Purpose |
|---|---|
| Named constants (implemented) | Declare integer or Boolean values such as `const STEP = 2` before use. Constants take no state slots. |
| Compound assignment (implemented) | Use `+=`, `-=`, `*=`, `/=` and `%=`. |
| Increment/decrement (implemented) | Use `count++` or `count--` as a standalone statement. |
| Additional arithmetic (implemented) | Support multiplication, integer division and remainder with `*`, `/` and `%`. |
| Regex DFA minimization (implemented) | Optionally reduce equivalent matcher states with `--minimize`. |

These are five implemented features. For the three-extension requirement, count the two update shorthands together unless the professor confirms they qualify separately; confirm how optional DFA minimization is graded.

Normalization translates update shorthand into ordinary assignments. Named constant initializers are evaluated during compilation; general constant folding remains planned separately from the language features above.

Execution tracing, Graphviz execution path highlighting, source-level tracing, reachability assertions, `else if` and `switch` are future possibilities. Dead code elimination is excluded.

## Intended usage

```sh
make
./fslc examples/turnstile.fsl
```

To minimize each regex DFA before generating the machine, use:

```sh
./fslc --minimize examples/turnstile.fsl
```

The option reports each matcher’s DFA state reduction and the generated combined
FSM size on standard error. It is optional so ordinary compilation preserves
its existing states and numbering. It does not minimize the final combined FSM
or change the simulator’s 100-transition limit.

The compiler will produce `<machine>.fsm`, `<machine>.inputs`, `<machine>.map`, and `<machine>.dot` in the source file's directory. The first two will run with the supplied simulator. Graphviz can render the DOT file.

## First milestone

Keep the supplied simulator in a sibling directory. Run `make` and `make test` there first. This repository has compiler build and test targets; see [testing instructions](docs/TESTING.md).

| Target | Purpose |
|---|---|
| `make` | Build `fslc` with the system C compiler |
| `make clean` | Remove only project build products |
| `make test` | Run C unit tests and shell integration tests |
| `make test-sanitize` | Run unit tests with supported sanitizers |
| `make debug` | Build `build/debug/fslc` with debugging symbols |
| `make sanitize` | Build `build/sanitize/fslc` with supported sanitizers |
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
