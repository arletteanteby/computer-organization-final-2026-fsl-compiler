# Compiler architecture

This document describes the implementation in this repository. The FSL
assignment is authoritative for required behavior; [ROADMAP.md](ROADMAP.md)
records open interpretations and ideas that are not implemented.

## Architecture overview

```mermaid
flowchart LR
    Source[FSL source] --> Lexer[lexer.c: tokens]
    Lexer --> Parser[parser.c: AST]
    Parser --> Semantic[semantic.c: validate and normalize]
    Semantic --> Regex[regex.c: NFA and DFA]
    Regex --> Min[regex_minimize.c: optional Moore refinement]
    Semantic --> FSM[fsm.c: reachable-state BFS]
    Min --> FSM
    FSM --> Store[state_store.c: state lookup]
    FSM --> Eval[evaluator.c: handlers and expressions]
    FSM --> Run[run.c: expand run and check assertions]
    Run --> Output[output.c: stage and publish four files]
    Source --> Output
```

`main.c` loads the source, calls the lexer, parser, semantic analyzer, FSM
generator, run evaluator, and output publisher in that order, and owns their
cleanup. Regex compilation—and optional minimization—occur during semantic
analysis. `fsm.c` advances matchers and calls the evaluator for handlers;
`run.c` later follows generated transitions and calls the evaluator for final
assertions. Headers in `include/` define the interfaces. `ast.c` owns tree
cleanup and printing; `tools/print_ast.c` exposes the parser-only printer.
There are no separate normalization or diagnostics modules: normalization is
in `semantic.c`, and each stage returns its own diagnostic to `main.c`.

## Lexical analysis

`lexer.c` scans the borrowed source buffer into a geometrically grown token
array. Each token carries a kind, byte offset and length, and one-based line
and column; string quotes and pattern slashes are included in the span.
Keywords and identifiers are case-sensitive. Names start with an ASCII letter
or underscore and continue with letters, digits, or underscores. Required
keywords are reserved. `const` is tokenized specially but accepted as an
identifier in the parser's identifier positions for backward compatibility.

The scanner preserves newlines and skips `#` comments. Run strings contain
only lowercase ASCII letters, with no escapes. A slash after `match` and its
name starts a slash-delimited pattern; elsewhere `/` and `/=` are arithmetic
operators. Longer operators are recognized before their shorter prefixes.
Malformed characters, strings, and unterminated patterns yield a location and
message; regex syntax is checked later by `regex.c`.

## Parsing

`parser.c` uses recursive descent for declarations, blocks and run items, and
precedence climbing for expressions. From high to low, binary precedence is
`* / %`, `+ -`, relational comparisons, equality, `&&`, then `||`; operators
at the same level associate left to right. Unary `!` and parentheses bind more
tightly. Unary minus is not part of this grammar.

The first meaningful declaration is `machine`; leading blank and comment
lines are accepted. Registers, constants, matches and handlers precede the
optional run and final assertions. Blocks contain assignments and nested `if`
statements; run items are strings or nested `repeat` blocks. Empty strings and
zero repeats are allowed; a repeat block must contain at least one item. The
parser reports its first syntax error and releases partial nodes.

## Abstract syntax tree

`AstNode` in `include/ast.h` has an `AstKind` tag and a union for source tokens,
operators, or register metadata, plus type, register ID, constant value and
update-operator fields. Nodes use first-child, last-child and next-sibling
links, not parent pointers. Their tokens refer to the source buffer, which
must outlive the tree. The parser tracks allocations separately for cleanup on
parse failure; after success, parents own children and `ast_free` recursively
frees the tree. The AST printer traverses children and siblings recursively.

Semantic analysis annotates the tree and rewrites update shorthand into
ordinary assignments. New arithmetic nodes retain the original operator token
for diagnostics. No general constant-folding pass is implemented.

## Semantic analysis

`semantic.c` first registers declarations and handlers, rejects duplicate
register/constant names, validates handlers as unique lowercase letters, and
compiles each match pattern. It assigns numeric register IDs and keeps handlers
in a direct 26-entry table. Register and match names resolve against the
registered array; constants are evaluated in source order, so constant
references must follow their declarations. A constant initializer must be
well typed and independent of registers. References are replaced with typed
constant values; constants consume no configuration slots.

Expressions, assignments, conditions and assertions are type-checked. Match
registers and constants are read-only. After checking an update target and
operand, normalization converts `x += e` into `x = x + e` and similarly for
other compound forms; `x++`/`x--` use an internal value of one. It preserves
the original source location and leaves evaluation and wrapping to the
ordinary assignment path.

## Expression evaluation

`evaluator.c` evaluates typed expressions and executes handler statements in
order on a copied register array. An assignment's right side sees previous
statements' updates; its result is wrapped once into the target's inclusive
range. Boolean `&&` and `||` short-circuit. Addition, subtraction and
multiplication check signed 64-bit overflow before performing the operation.
Division and remainder reject zero divisors and the unrepresentable
`INT64_MIN / -1` case, including remainder; C11 division truncates toward zero
and remainder follows the dividend's sign. Boolean assignments are not
integer-wrapped. The FSM generator supplies updated match values before the
handler runs.

## Regular expression compilation

`regex.c` recursively parses alternation, concatenation, repetition and grouped
atoms. Thompson construction turns fragments into NFA states with at most two
outgoing edges; epsilon edges consume no input. Epsilon closure repeatedly
follows those edges until no new state is reached.

Subset construction treats each reachable NFA-state set as a DFA state. For
each of 26 letters it finds destinations, takes their epsilon closure, and
reuses or appends the resulting set. The empty set supplies a dead state when
reachable. Each `Regex` owns a `count × 26` transition table, an acceptance
array and alphabet metadata. State 0 is the start; its acceptance initializes
the match register, including empty-string matches such as `a*`. Every input
advances each DFA and updates the corresponding Boolean before its handler.

## DFA minimization

`--minimize` calls `regex_minimize.c` on each individual DFA during semantic
analysis. It discards unreachable states, separates accepting from rejecting
states, then applies Moore partition refinement: states remain together only
when their current blocks and destination blocks for all 26 letters agree.
Each iteration can only split blocks, so it terminates. The final blocks become
DFA states; BFS over the quotient, with letters in order, assigns the original
start block ID 0 and deterministic IDs to the rest. Acceptance and the original
alphabet metadata are preserved.

This is opt-in: default matcher states and output numbering stay unchanged.
The combined FSM is not minimized. A smaller matcher does not necessarily
reduce the combined machine, because reachable combinations also depend on
other matchers and registers. In the shofar example the matcher and combined
machine reduce from 9 to 6 states, and from 27 to 18 transitions. Regex unit
tests explore reachable pairs of original and minimized states and check
acceptance after every possible next letter.

## State representation and storage

A configuration is an ordered `int64_t` array: visible register values first,
then one hidden DFA state ID per matcher. `state_store.c` compares all entries
linearly and copies new configurations into owned arrays. The array of
`StoredState` records grows geometrically; callers use stable numeric IDs
rather than retaining pointers across insertion. Each record stores its
first-discovery parent and incoming letter, with `SIZE_MAX` as the initial
parent. Those links describe BFS discovery, not the actual run.

Hidden IDs affect equality even when two `.map` lines display the same Boolean
values: the future matches may differ. With `--minimize`, equivalent hidden
progress may instead share an ID. The store frees all configuration arrays and
its record array; it leaves its state unchanged on allocation failure.

## FSM generation

`fsm.c` builds an alphabet from handler letters, all letters appearing in run
strings, and regex alphabet metadata. A `.` contributes all 26 lowercase
letters, following the professor's clarification. Even a run string inside a
zero-count repeat contributes its literal letters to this static alphabet.

Initial values and DFA state 0 form combined state 0. For each state in
number order and each alphabet letter in alphabetical order, the generator
copies the configuration, advances all matchers, executes the handler if
present, finds or adds the resulting configuration, and records a transition.
Self-loops and cycles reuse existing IDs. The fixed transition array permits
100 entries; an attempted 101st transition fails before output publication.
An empty alphabet leaves one initial state and no transitions.

## Run and assertion evaluation

`run.c` recursively measures the expanded run with overflow checks, allocates
its input buffer, and expands nested repeats. Zero counts and empty expansions
are handled without repeating empty output. For each actual input it scans the
generated transition array to find the next state. It evaluates every final
assertion against the final configuration; a false assertion or runtime
arithmetic error stops compilation. BFS explores all reachable inputs, while
this phase follows only the specified run, including repeated visits.

## Output generation

`output.c` formats `.fsm` transitions, `.inputs` letters, `.map` visible values,
and a `.dot` directed graph. Names use `machine NAME` in the source directory.
All semantic checks, BFS, run execution and assertions complete before output
publication. The publisher writes each file to an exclusively created staging
file, closes it, reserves or backs up destinations, and installs the four files.
If an installation fails, it attempts rollback and reports retained recovery
copies when restoration fails. Four separate replacements cannot be atomic as
a group. To avoid a possible source alias in portable C11, an existing output
whose contents exactly equal the source is conservatively rejected, even if it
is a distinct file.

## Memory management and errors

The source loader owns the buffer until all token slices and AST references are
finished. The lexer owns the token array until parsing completes. The AST owns
its nodes and semantic normalization nodes. `SemanticProgram` owns its
register array and compiled regex DFAs; it borrows source and handler nodes.
Regex compilation frees NFA and subset temporaries after DFA construction;
the minimizer borrows the original and owns its new table, leaving the original
unchanged on failure. `Fsm` owns the state store; `RunResult` owns expanded
inputs. The output publisher owns path and staging/backup bookkeeping. Cleanup
runs in reverse dependency order, including on partial failures.

Allocations and relevant size calculations are checked in these paths.
Lexical, parse, semantic, FSM and run errors carry a message and, where
available, source line and column; `main.c` prints filename and location.
Output errors use a separate message buffer. Allocation failures or invalid
input stop compilation and clean up owned partial structures. Deep recursive
input and large eager DFAs can still exhaust stack or memory.

## Algorithmic complexity

These are implementation-level worst-case bounds, excluding allocator and I/O
costs unless stated. `B` is source bytes, `P` token/AST nodes, `D` declarations,
`E` name references, `L` maximum name length, `R` registers, `M` matchers,
`W=R+M`, `S` reachable combined states, `A≤26` alphabet letters, `T=S*A` on a
successful complete machine, `H` work to evaluate one handler, `U` expanded
run length, `Q` run-AST nodes, `h` nesting depth, and `Z` total work to evaluate
final assertions. The 100-transition limit bounds `T` for successful output.

| Operation | Time | Additional space and notes |
|---|---|---|
| Lexing | O(B) | O(P) token array; fixed keyword table and geometric growth. |
| Parsing | O(P) | O(P) AST plus recursion depth. |
| Semantic names/types | O((D² + E·D)·L + P + B), excluding regex compilation and expression evaluation | O(D) register/constant tables plus normalization nodes. Duplicate and name lookups are linear comparisons, not hashes. Constant initializers are also evaluated. |
| Expression/handler evaluation | O(nodes actually visited) | O(expression/block recursion depth); short-circuiting can skip subtrees. |
| Thompson NFA | O(p) amortized for pattern length `p` | O(p) NFA and parser stack; NFA state count `N=O(p)`. |
| DFA subset construction | O(k·Dfa·(N² + Dfa·N + Dfa)) for `k=26`, `Dfa` discovered subsets | O(Dfa·N + k·Dfa + N). Repeated-scan closure can take O(N²); sets are compared linearly and table reallocations can copy rows. `Dfa` may be exponential in `N`. |
| Moore minimization | O(n + k·r³) | O(n) temporary arrays and O(k·r) new table for `n` input states and `r≤n` reachable states. |
| State lookup | O(S·W) per candidate | O(S·W) stored configuration values, plus O(S) records. |
| Combined BFS | O(T·(R + M + H + S·W) + P + B) | O(S·W + T + W), excluding AST and DFAs. Matching-state updates and handler work occur per transition. |
| Run expansion and simulation | O(Q + U·h + U·T + Z) | O(U + h), excluding the AST and FSM. Transition lookup is linear in `T`. |
| Output | O(bytes emitted + existing destination bytes inspected), plus filesystem operations | Staging uses disk space proportional to output and path bookkeeping; four replacements and possible rollback are separate operations. |

## Design decisions and tradeoffs

The handwritten scanner and recursive-descent parser make the grammar and
source diagnostics visible without generators. Typed AST evaluation and
numeric register IDs avoid a VM while keeping statement order clear. Thompson
construction and eager subset conversion provide constant-time DFA transitions,
at the cost of potentially exponential matcher state growth. Optional Moore
refinement can merge equivalent matcher states but adds compile-time work and
can change optimized-mode numbering. Linear state lookup and copied arrays are
simple and adequate under the transition limit, but do not scale like hashing
or compact encodings. BFS explores only reachable configurations and keeps
stable discovery IDs; it is not DFA minimization. Four-file staging improves
recovery but cannot provide an atomic group replacement in portable C11.
Alternatives and their deferred status are recorded in [ROADMAP.md](ROADMAP.md).
