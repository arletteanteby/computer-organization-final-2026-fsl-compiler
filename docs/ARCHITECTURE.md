# FSL compiler — architecture and development plan

## Status and goals

This is the agreed design direction from the planning conversation, not a claim about code already implemented. Priorities: correctness, clear source-level diagnostics, modularity, extensibility, debuggability, and portability to Ada Linux. The professor's specification wins if anything in this plan conflicts with it.

## Required functionality

- `machine NAME` first line; bounded nonnegative integer and Boolean registers with checked initial values.
- Assignments; `if`/optional `else`; statement separators are semicolons or newlines; `#` comments.
- Arithmetic `+` and `-`, comparisons `== != < <= > >=`, Boolean `&& || !`; range wrapping and type validation.
- `on LETTER` handlers for lowercase input; no duplicate handlers; letters without handlers leave ordinary registers unchanged.
- `match NAME /PATTERN/`: read-only Boolean reflecting a full match of the input prefix so far. Support letters, `.`, `|`, `*`, `+`, `?`, and parentheses; update before the current letter's handler. The underlying matcher state is part of machine identity, not merely its acceptance flag.
- Optional single `run` spanning one or more lines with at least one item. Support quoted input strings and nested `repeat N { ... }`. Any number of `assert final` expressions may follow. Assertions require a run and are evaluated at its end.
- Alphabet derived from handlers, run and patterns. Resolve the exact wildcard/alphabet interpretation against the specification or professor before finalizing edge-case behavior.
- State 0 is initial; explore states in discovery order and letters alphabetically; produce one transition per state/letter, at most 100 total. Do not prune states merely because the run does not visit them.
- Generate `.fsm` (`current:input>next`), `.inputs` (one letter per line), `.map` (state ID and register values), `.dot` (one node per state labeled with ID and register values, one edge per transition labeled with its letter), using machine name in source directory; no new output files on compilation error. Preserve existing unrelated files; define safe handling of existing outputs before implementing.
- Detect syntax errors, undeclared/duplicate names, invalid initial bounds and types, invalid/duplicate handlers, malformed patterns, transition overflow, and missing-run or false assertions; source line numbers where applicable.
- Three original FSL examples with runnable input; three custom extensions; do not count required features as extensions.

## Pipeline and module boundaries

```text
FSL source -> scanner -> tokens -> recursive descent parser -> AST
    -> semantic validation / symbol resolution -> normalized typed AST
    -> evaluator + compiled regex automata -> BFS state generator
    -> run simulation and assertion checking -> output generation
```

Shared diagnostics span all stages. Use the original syntax/locations to explain errors and source traces even after normalization. No output before all mandatory validation succeeds.

## Lexical rules and open decisions

The professor's assignment is the authority for required FSL. The scanner
must recognize the required keywords `machine`, `reg`, `bool`, `match`, `on`,
`if`, `else`, `run`, `repeat`, `assert`, and `final`, and Boolean literals
`true` and `false`. It must distinguish names and whole numbers, preserve
newlines, skip `#` comments through the end of the line, and recognize
quoted run strings and slash-delimited match patterns. Required punctuation
includes `:`, `..`, `=`, `{`, `}`, `(`, `)`, and `;`; expression operators
are `+`, `-`, `==`, `!=`, `<`, `<=`, `>`, `>=`, `&&`, `||`, and `!`.
Recognize longer punctuation and operators before their shorter prefixes.
Pattern syntax is validated by the regex module; the scanner reports an
unterminated pattern. Additional arithmetic and update operators are later
extensions, not required baseline grammar.

The following project choices and interpretations are collected for professor
confirmation in the local, ignored `reference/LEXER_QUESTIONS.md` file.
Identifiers begin with an ASCII letter (`A`–`Z` or `a`–`z`) or underscore,
followed by zero or more ASCII letters, digits (`0`–`9`), or underscores.
For example, `door_locked` and `count2` are identifiers, while `2count` is not
a single identifier.
Identifiers and keywords are case-sensitive: `count` and `Count` are distinct,
and `machine` is a keyword while `Machine` is an identifier.
The lowercase required keywords and Boolean literals listed above are reserved
and cannot be used as identifiers. With case sensitivity, `If` remains a valid
identifier.
Run strings do not support escape sequences. A backslash or any other
character outside lowercase `a`–`z` in a run string is an error. An empty
run string (`""`) is a valid run item and contributes
zero input letters without a warning. A run containing only empty strings
finishes in the initial state, produces an empty `.inputs` file, and evaluates
final assertions against the initial configuration.

Interpret the assignment's first-line requirement as the first meaningful line:
allow blank lines and comment-only lines before `machine NAME`, but no other
program construct. Spaces or tabs may precede the declaration on its line.
The assignment literally says the first line; this interpretation is listed
among the questions for the professor.

For parsing, a run continues across newlines while the next token starts a run
item (a string or `repeat`); another construct or end of file ends the run.
Run items are separated by whitespace, including newlines, not semicolons.
An expression may continue across a newline after an operator that requires a
right operand, without a warning. A newline after a complete expression can
separate statements. Newlines are allowed inside parenthesized expressions,
including immediately after `(` and before `)`. An `else` may follow the preceding `if` block on the same
line or after one or more newlines, as in the assignment example.
Handler and conditional blocks may contain zero statements; an empty block
performs no register updates.
Each `repeat` block must contain at least one run item; `repeat 3 { }` is a
syntax error, while an empty string may be used as an item. A repeat count of
zero is allowed and contributes no input letters; its contents must still be
parsed and validated.
After the machine line, register declarations, match declarations, and
handlers may appear in any order. The optional run and final assertions follow
those constructs. Name declaration checks belong to semantic validation.
Repeated semicolons in statement blocks are accepted as empty statements and
omitted from the AST; blank lines and trailing semicolons are also allowed.
The parser may represent `assert final` without a run; semantic validation
must then report the assignment-required missing-run error.

Use `machine NAME` as the base of all four output filenames, in the source
file's directory. The assignment's general instructions illustrate filenames
matching the source filename, but its explicit language description says the
machine name supplies the filenames. For example, `examples/example.fsl`
containing `machine turnstile` produces `examples/turnstile.fsm`,
`examples/turnstile.inputs`, `examples/turnstile.map`, and
`examples/turnstile.dot`.

| Module (proposed filename) | Responsibility |
|---|---|
| `main.c` | CLI, orchestration, cleanup, exit status |
| `lexer.c` | Handwritten scanner with keyword/operator tables, source locations, comments, newline preservation, pattern/string tokens |
| `parser.c` | Recursive descent grammar, expression precedence, nested blocks and repeat items |
| `ast.h` / `ast.c` | Declarations and typed expression/statement tree representation, lifetime management |
| `semantic.c` | Symbol and type checking, resolve names into numeric register IDs |
| `normalize.c` | Safe constant folding and approved syntactic desugaring, preserve locations |
| `regex.c` (split if needed) | Independent regex parser, Thompson NFA and eager DFA construction; optional minimization |
| `evaluator.c` | Copy a configuration, advance matcher states, run handler statements in order, evaluate expressions and wrap numeric assignment results |
| `state_store.c` | State identity, equality, storage, lookup independent of BFS |
| `fsm.c` | On-the-fly BFS, transitions, shortest-discovery parent links |
| `run.c` | Expand run items, follow actual run, evaluate final assertions |
| `output.c` | Format and safely publish four output files |
| `diagnostics.c` | Clear errors, source line/column information, error status |

## C11 build and memory ownership

Use a Makefile with a configurable C compiler. Start with `-std=c11 -Wall -Wextra -Wpedantic -g`. Leave `-Werror` off for portability. For supported sanitizer builds use `-fsanitize=address,undefined -fno-omit-frame-pointer` at compile and link time. Keep separate build products under `build/` so changing modes cannot reuse incompatible objects. See the [target list](../README.md#first-milestone).

| Owner | Storage and lifetime |
|---|---|
| Source loader | Own one input buffer. Keep it alive until tokens, borrowed name slices and diagnostics are finished. |
| Lexer | Own a growing token array. Store source offsets or borrowed slices. Release the array after parsing once no references remain. |
| AST | Allocate individual nodes with a kind tag and a union of payloads. Each parent owns its children. Free partial trees on errors and release the completed tree after use. Defer arenas. |
| Semantic analyzer | Own a resizable symbol array. Resolve register names once to stable numeric IDs. Constants have typed values. |
| Program | Index handlers by validated lowercase letter in a zero-initialized 26-entry table. Entries borrow AST nodes. Track alphabet membership separately and iterate in letter order. |
| Regex engine | Own NFA and DFA storage. Release temporary construction data after conversion and retain the DFA for evaluation. |
| State store | Own a dynamic array of configurations and their value arrays. Refer to states by ID across insertions. |
| FSM | Own at most 100 transitions. Check capacity before writing. |

AST names, run strings, and patterns use offsets and lengths into the borrowed
source buffer rather than separate text copies. The caller keeps the source
alive until the AST and diagnostics are finished; AST cleanup frees its own
nodes, not the source buffer.
Integer literal nodes also retain their source spans. A later validation step
converts the text with range checks and reports unrepresentable values without
performing overflowing C arithmetic.
For parser development and testing, print the AST as a readable indented tree
that exposes the grouping of expressions and statements.

Grow dynamic arrays geometrically for amortized constant-time append. Check size calculations and preserve the original pointer if `realloc` fails. Avoid retaining pointers into movable arrays. Free resources in reverse dependency order on success and failure. Use small header interfaces and split regex parsing, NFA and DFA construction into separate files only as needed.

## Diagnostics and output safety

Stop at the first unrecoverable lexical or syntax error. Collect independent semantic errors only when safe. Identify malformed patterns, stop before transition 101 and report failed assertions after a valid run. Use a shared diagnostic formatter with filename, line, column and a useful explanation where applicable. Return zero on success and nonzero on failure.

Validate the entire program, machine and assertions before opening output files. Stage all four results in temporary files in the destination directory. Check writes and closes before replacing any destination. Preserve existing outputs on compilation failure. Publication involves four separate replacements. If one fails, restore prior outputs from backups where possible, remove newly installed files without predecessors and report any incomplete recovery. Keep recovery copies until restoration succeeds. Clean up temporary files without touching unrelated paths.

## State generation and optimization decisions

A configuration is an ordered array of register values plus one underlying automaton-state ID per matcher. Do not use raw struct padding as a state key. Register names resolve once during semantic analysis. Keep stable discovery IDs independent of representation or lookup strategy. Start with linear state equality/lookup: with 100 transitions, baseline state counts are small. The state store may be replaced later without rewriting BFS.

For each state in discovery order, for each alphabet letter in sorted order: copy the configuration, advance all matchers, execute the handler, identify or append the resulting configuration, then record the transition. Preserve parent state and incoming character on first discovery; these reconstruct a shortest witness path (not necessarily the actual run). Transition-limit checks must be explicit. The compiler separately follows the actual run for assertions/tracing; cycles and repeated visits are allowed.

| Technique | Decision |
|---|---|
| On-the-fly reachability BFS | Include |
| BFS parent tracking | Include |
| Register ID resolution | Include |
| Constant folding | Include after semantic checks; preserve source metadata and FSL arithmetic semantics |
| Linear state lookup behind an interface | Include |
| Eager regex DFA construction | Include |
| Regex DFA minimization (Moore partition refinement) | Optional with `--minimize`; default remains unchanged |
| Hash-based lookup | Future advancement |
| Mixed-radix configuration encoding | Future advancement |
| Bit packing | Future advancement |
| Final FSM minimization | Future advancement, optional; preserve observable registers and spec numbering in default mode |
| Lazy DFA construction | Not planned; complete exploration generally needs all reachable matcher states |
| Dead code elimination | Explicitly excluded |
| Full bytecode VM | Not planned; use a normalized typed AST and recursive evaluation |

## Optional regex DFA minimization

`--minimize` minimizes each compiled regex DFA before combined FSM generation.
Default compilation does not run the minimizer, preserving its existing
numbering and output. Minimization keeps the original alphabet metadata and
compares transitions for all 26 letters, including letters introduced by other
matchers, handlers, or run items. It does not minimize the combined FSM or alter
the 100-transition limit.

Moore refinement first finds states reachable from DFA state 0. It separates
accepting from non-accepting states, then repeatedly splits blocks when states
have transitions into different blocks on any letter. Refinement stops when no
block splits. Each block becomes a state of a new DFA. The initial block is
numbered 0; BFS over quotient states and alphabetically ordered letters assigns
the remaining IDs deterministically. The old DFA is freed only after a complete
replacement has been built. On allocation failure, temporary and partial
storage is freed and the original DFA remains unchanged.

For `n` reachable states and `k = 26` letters, the straightforward signature
comparisons take O(k*n^3) time in the worst case and O(n) temporary space; the
new transition table occupies O(k*n) space. This is separate from the compiler's
BFS, which explores reachable combinations of register and matcher states and
identifies equal configurations. DFA minimization groups matcher states with
identical future acceptance behavior, so the combined FSM can have fewer states
and different numbering in optimized mode even though BFS remains deterministic.

Measured on match-only machines with the current construction: `/a|b/` has
4 DFA states and 8 combined transitions by default, versus 3 states and 6
transitions with minimization. `/.*(a|b)/` has 4 DFA states by default and 2
after minimization; its minimized combined machine has 52 transitions, while
the default exceeds the 100-transition limit. `/.*abc/` reduces from 5 DFA
states to 4; all 26 letters still require 104 combined transitions for the
match-only machine, so optimized compilation also reports the limit. The tool
reports matcher and combined counts separately and does not estimate a combined
reduction when only one mode was compiled.

## Matcher and run behavior

Use the alphabet derived from literal letters in handlers, run items and patterns. A `.` in any pattern adds all 26 lowercase letters to the alphabet, as confirmed by the professor. Keep alphabet construction in one place.

Initialize each matcher from its DFA start state, including acceptance of the empty string for patterns such as `a*`. Advance every matcher even if a letter has no ordinary handler. Include its internal state ID in configuration comparisons. After BFS, follow the generated transition table for the actual run and evaluate assertions against its final configuration. Test repeated visits independently of BFS discovery paths.

## Initial extensions

Implement these four features after the required compiler passes its baseline tests. Add each feature with its acceptance tests.

| Feature | Implementation | Acceptance tests |
|---|---|---|
| Named constants | Resolve and type-check immutable names in `semantic.c`. Replace references with typed values during normalization. Constants take no register slots and add no state dimensions. | Compare with an equivalent literal program. Reject duplicate names, undefined references and writes to constants. |
| Compound assignment | Recognize `+=` and `-=` as single tokens. Add `*=`, `/=` and `%=` at milestone 11. Require a writable integer register. Lower `count += step` to `count = count + step` and handle subtraction symmetrically. | Compare both forms at the upper and lower bounds. Reject Boolean and read-only targets. |
| Increment/decrement | Start with standalone `count++` and `count--`. Reuse the compound assignment logic with an operand of one. Keep side effects out of expressions. | Compare with explicit assignments. Check wraparound, consecutive updates, invalid targets and use inside an expression. |
| Additional arithmetic | Add multiplication, integer division and remainder. Use the same checked arithmetic rules for constant folding and runtime evaluation. | Test precedence, parentheses, boundary values and invalid operands. Compare folded expressions with equivalent register expressions. |

For example, if `count` ranges from 0 through 3 and starts at 3, `count++`, `count += 1` and `count = count + 1` must all leave it at 0. Apply wrapping once at assignment. Preserve each original statement's location for diagnostics.

### Expression rules

- Declare integer or Boolean constants before use, for example `const STEP = 2` and `const ENABLED = true`. Initializers may combine literals and earlier constants. Reject register-dependent initializers, forward references, redeclarations and writes.
- From highest to lowest precedence use parentheses, unary `!`, multiplicative operators, additive operators, relational comparisons, equality, logical AND and logical OR. Binary operators at each level associate left to right. Unary minus remains outside the baseline grammar.
- Recognize pattern delimiters in a match declaration. In arithmetic contexts scan `/=` before `/`. Test both alongside regex patterns and recognize compound tokens before shorter prefixes.
- Use checked integer intermediates. Report overflow before performing unsafe C arithmetic, including an unrepresentable division. Use C11 integer division toward zero and remainder with the dividend's sign. Reject division or remainder by zero when evaluated.
- Evaluate conditions and logical operators with short-circuit behavior. Type-check every branch. Constant folding must preserve skipped expressions and diagnostics. Leave potentially failing operations for evaluation when reachability is unknown.
- Apply wrapping once when assigning to a bounded register. For bounds L through H, use the least nonnegative residue of the result minus L modulo the width H − L + 1, then add L. Check intermediate operations and handle negative remainders. For a register spanning 0 through 3, decrementing 0 yields 3 and assigning `(3 + 1) / 2` yields 2.

Normalization implements the update syntax. Constant folding is a separate optimization. Demonstrate it by comparing folded and literal programs without relying on it for extension credit.

**Grading.** Plan for three distinct extension groups — named constants, register update shorthand and additional arithmetic. Confirm the grouping against the professor's rubric before submission. Demonstrate each group with a runnable example and a regression test.

## Future advancements

Keep the following features outside the initial milestones. The existing module boundaries leave room for them without adding new flags, output formats or syntax now.

| Deferred feature | Design support |
|---|---|
| Execution tracing | Follow the input in `run.c` and record actual steps and register changes, including revisits. |
| Graphviz execution path highlighting | Let `output.c` use the actual run's traversed edges to annotate the DOT graph while retaining every reachable edge. |
| Source-level tracing | Preserve statement and branch locations through normalization so a run can explain which statements executed. |
| Reachability assertions | Check properties across BFS configurations. Use first-discovery parent links to reconstruct a shortest counterexample independently of the supplied run. |
| `else if` | Represent a chain as nested conditionals in the existing AST. |
| `switch` | Decide case matching, defaults and fall-through rules before lowering cases to conditional branches. |

## Test strategy

1. Exercise each module in C, including token locations, AST precedence, type errors, ordered assignments, wrapping, configuration equality and empty-string matches.
2. Use a shell runner in a temporary directory. Compare the four generated files against reviewed fixtures. Verify DOT labels and run the unmodified simulator with the generated FSM and inputs. The supplied turnstile run must end in state 0.
3. Test invalid programs in empty and prepopulated directories. Check nonzero status, meaningful diagnostics, source lines, no new outputs and unchanged existing files. Exercise exactly 100 and more than 100 transitions.
4. Compare shorthand and folded programs with explicit equivalents. Cover guarded division, negative remainders, nonzero register lower bounds and regex delimiters next to arithmetic. Run the baseline suite after every extension.
5. Run supported sanitizer checks and repeat build, tests and simulator checks on Ada. Record actual results and outstanding checks.
6. Compile a source whose filename differs from its machine name, and verify
   that all four output filenames use the machine name in the source directory.

## Milestones (proposed order)

1. Build/test professor simulator unmodified; establish portable C build and a small test harness. Inventory existing work before creating new source files.
2. Handwritten scanner; tests for keywords, ranges, operators, newlines, strings, comments, patterns, malformed tokens and positions.
3. Parser and AST; print a parsed program; test nested blocks, separators, precedence, invalid syntax.
4. Semantic validation and evaluator; single-register counter, Boolean types, boundaries, ordered assignments, wrapping and nested conditions. Test one transition independently.
5. Deterministic BFS and state lookup; compare exact turnstile example (four states, eight transitions); test 100-transition boundary and unreachable configurations.
6. Run/repeat, final assertions, and all output formats including DOT; test nested repeat, false assertions, exact outputs, and no output on errors.
7. Independent regex engine, integration with evaluator and BFS; test all required operators, malformed patterns, prefix acceptance, and distinct hidden matcher progress. Validate update-before-handler ordering.
8. Freeze the baseline test fixtures. Add named constants and verify that replacing literals with constants preserves the generated machine.
9. Add compound assignment and compare the four output files against equivalent explicit assignments.
10. Add increment/decrement using the same normalization path. Test boundary wrapping and statement ordering.
11. Implement `*`, `/`, `%` and compound forms. Test parsing, folding and evaluation together. Rerun the baseline suite and test all four features in one program.
12. Three original examples under `examples/`, compatibility tests against professor simulator, build/run on Ada, documentation, presentation preparation, public visibility as required by professor.

## Suggested repository layout

```text
README.md
AGENTS.md
docs/ARCHITECTURE.md
src/                  C implementation
include/              shared module headers
examples/             original .fsl examples
tests/unit/           C tests
tests/integration/    shell test runners
tests/valid/          valid FSL programs
tests/invalid/        diagnostic cases
tests/expected/       reviewed expected outputs
docs/TESTING.md       planned test commands and edge cases
docs/LANGUAGE.md      planned language reference
build/                generated objects and test binaries, ignored by Git
reference/            optional local assignment copy, ignored by Git
Makefile              portable build/test entry points
.gitignore            build artifacts, local temporary files, credentials
```

Use existing layout/build system if already appropriate. The simulator may be cloned separately as a reference/test dependency; do not overwrite or vendor its source unnecessarily. Record actual test outcomes and prepare small working milestones for review. Commit only when requested.
