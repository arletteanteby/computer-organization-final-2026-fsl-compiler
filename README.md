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
the supplied run through the generated machine, checks final assertions, and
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
The compiler also accepts `./fslc --minimize "$example_dir/shofar.fsl"`.

## Generated output files

Files are written beside the source, using the declared `machine` name as the
base. For example, `machine shofar` produces:

| File | Contents and use |
|---|---|
| `shofar.fsm` | One transition per line, `from:letter>to`; read by the simulator. |
| `shofar.inputs` | The expanded run, one lowercase input letter per line; read by the simulator. |
| `shofar.map` | Each generated state number followed by visible register values; interpret the simulator's final state here. |
| `shofar.dot` | A Graphviz directed graph with state/value labels and input-labeled edges. |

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
`repeat N { ... }` blocks. `assert final expression` checks the final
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
100-transition limit.

## Original example machines

The three programs use a biblical or Jewish theme. Their rules are simplified
teaching models, not complete historical accounts or practical halachic
rulings. Counts below are for default compilation.

| Example and inspiration | Alphabet | Registers and demonstration | Features and size |
|---|---|---|---|
| [Desert](examples/desert.fsl): Bnei Yisrael's wilderness journey | `h` hunger, `w` thirst, `m` manna, `q` quail, `g` Golden Calf, `s` spies, `k` Korach, `p` punishment, `r` repentance, `i` intercession, `d` forgiveness, `l` second Luchot, `f` renewed faith | `condition` represents six recurring behavioral conditions. The run follows provision, the Golden Calf, and the spies; after forgiveness, the final punishment leads to `PUNISHED`. | Named constants, conditions, cycles and self-loops. **6 states, 78 transitions**. |
| [Shofar](examples/shofar.fsl): shofar combinations | `t` tekiah, `s` shevarim, `r` teruah | `complete` matches one or more `tsrt`, `tst`, or `trt` combinations. The run contains 30 individual sounds. | Regex alternation and repetition, hidden matcher states and optional minimization. **9 states, 27 transitions**. |
| [Ma'asrot](examples/maasrot.fsl): six harvest years before Shemitah | `t` terumah, `r` ma'aser rishon, `l` the Levi's terumah, `m` second tithe | `year` and `step` track progress; `grain`, `kohen` and `levi` track current-year values; `sheni` and `ani` accumulate second tithes. The run processes six 5,000-unit harvests. | Arithmetic, constants, update shorthand and ordered assignments. **25 reachable states, 100 transitions**. |

For shofar, `--minimize` reduces the internal matcher from 9 states to 6. Its
DFA table covers all 26 lowercase letters, so it has 234 entries by default and
156 when minimized. The combined FSM also falls from 9 states to 6, with its
emitted transitions for the three-letter alphabet reduced from 27 to 18
(33.3%). Ma'asrot demonstrates that BFS
explores reachable configurations, not every combination allowed by register
bounds. Its sequential assignments calculate the Kohen's 149 units, Levi's
441, second tithe's 441 and remaining 3,969 each year.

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

The supplied simulator accepts lowercase input letters and at most 100
transitions. The compiler rejects machines requiring more, including when
`--minimize` is enabled. A pattern containing `.` adds all 26 letters to the
machine alphabet; patterns, handlers and run strings otherwise contribute their
literal letters. Regex DFA construction is eager and may grow rapidly for some
patterns. Expanded runs are held in memory. Register bounds are nonnegative
integer literals, and arithmetic intermediates are checked signed 64-bit values;
unary minus and regex escaping are not supported. General constant folding and
execution tracing are not implemented. Output replacement uses four separate
file operations, so rollback is best effort if a later operation fails.

## Future development

See [roadmap](docs/ROADMAP.md) for submission work, open questions, and optional
language and performance ideas.
