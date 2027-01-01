# Compiler architecture

This document describes the implementation in this repository. The FSL
assignment is authoritative for required behavior; [ROADMAP.md](ROADMAP.md)
records open interpretations and ideas that are not implemented.

## Architecture overview

```mermaid
flowchart TB
    Source["FSL source"] --> Load["main.c: load source"]
    Load --> Lexer["lexer.c: tokenize"]
    Lexer --> Parser["parser.c: construct AST"]
    Parser --> Declarations["semantic.c: declaration pass"]
    Declarations --> HasMatch{"Match declarations?"}
    HasMatch -- Yes --> NFA["regex.c: parse pattern and build Thompson NFA"]
    NFA --> Subset["regex.c: subset construction to DFA"]
    Subset --> Minimize{"--minimize enabled?"}
    Minimize -- Yes --> Moore["regex_minimize.c: Moore partition refinement"]
    Minimize -- No --> Matcher["Use original DFA"]
    Moore --> More{"More matchers?"}
    Matcher --> More
    More -- Yes --> NFA
    More -- No --> Check["semantic.c: type-check and normalize"]
    HasMatch -- No --> Check
    Check --> FSM["fsm.c: generate reachable FSM by BFS"]
    FSM --> Run["run.c: expand and simulate run"]
    Run --> Assert["run.c: check assertions and verification in source order"]
    Assert --> Output["output.c: stage and publish files"]
    Run -. observer events .-> Trace["trace.c / source_trace.c: optional tracing"]
    Run -. observer events .-> Highlight["highlight.c: optional execution statistics"]
    Trace -. source replay uses shared transition evaluator .-> FSM
    Source -. error locations .-> Diagnostics["diagnostics.c: render errors"]
    Check -. evaluates constant initializers .-> Eval["evaluator.c: expression and handler evaluation"]
    FSM -. evaluates handlers .-> Eval
    Assert -. evaluates final expressions .-> Eval
    Assert -. checks state properties .-> Verify["verification.c: evaluate reachable states"]
    Verify -. reconstructs paths .-> Store
    Verify -. evaluates expressions .-> Eval
    FSM -. finds or stores states .-> Store["state_store.c: state lookup and storage"]
```

`main.c` loads the source, calls the lexer, parser, semantic analyzer, FSM
generator, run evaluator, and output publisher in that order, and owns their
cleanup. Regex compilation—and optional minimization—occur as each match
declaration is processed in semantic analysis's first pass. `fsm.c` advances matchers and calls the evaluator for handlers;
`run.c` later follows generated transitions and calls the evaluator for final
assertions. Headers in `include/` define the interfaces. `ast.c` owns tree
cleanup and printing; `tools/print_ast.c` exposes the parser-only printer.
Normalization is in `semantic.c`. Each stage returns its own diagnostic to
`main.c`, which uses `diagnostics.c` to render it.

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
optional run, followed by assertions and verification statements. Blocks contain assignments and nested `if`
statements; run items are strings or nested `repeat` blocks. Empty strings and
zero repeats are allowed; a repeat block must contain at least one item. A
newline separates the final run item from a following top-level assertion or
verification; the run itself may span lines. The parser reports its first syntax error and releases partial nodes.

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

### Enumerated register domains

An enum declaration contains an AST domain node with member-name children.
Semantic analysis creates an owned token array on the corresponding register;
tokens borrow the source buffer, which must outlive output generation. Each
register ID identifies a distinct enum domain. Source order gives members
zero-based ordinals, and FSM configurations store those ordinals in the existing
visible-register slots. No hidden slots or per-state strings are needed.

An assignment target or an enum-register operand of equality/inequality
provides the domain for a member on the other side. Unqualified members without
such context are rejected. Members can be reused across domains, but collisions
with any register or constant, and duplicate members in one domain, are errors.
Semantic checking rejects cross-domain values, arithmetic, ordering and
shorthand before evaluation; assignments do not wrap. The shared output value
formatter maps an ordinal through its register's metadata for map and DOT output.
Cleanup frees member arrays, including during partial semantic failure.

For a domain of `m` members and identifiers of length at most `L`, linear member
lookup costs O(mL), duplicate detection O(m²L), and checking member collisions
against `D` declarations costs O(mDL). Domain metadata costs O(m) space per
register; state storage remains one integer slot per visible register. Identifying
a member that lacks a valid context can scan all domains, costing O(ML) for M
total members.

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
reachable. A private open-addressed table stores DFA IDs plus one, reserving
zero for an empty slot. A 64-bit FNV-1a hash covers the subset bytes; linear
probing resolves collisions and `memcmp` establishes exact equality. Before
insertion would exceed 75% occupancy, capacity doubles and existing IDs are
rehashed into a newly allocated table. State numbering follows subset discovery,
never table iteration. The subset array owns each subset; the temporary table
owns its slots and is freed after construction or failure. Empty subsets and
DFA ID zero remain valid. The combined FSM store still uses linear lookup.
Each `Regex` owns a `count × 26` transition table, an acceptance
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
other matchers and registers. In the shofar example, minimization reduces the
internal matcher from nine states to six. The resulting combined FSM also
reduces from nine states to six, with 27 to 18 emitted transitions (33.3%).

| Shofar measurement | Default | Minimized |
|---|---:|---:|
| Internal regex DFA states | 9 | 6 |
| Internal DFA table entries (states × 26 letters) | 234 | 156 |
| Combined FSM states | 9 | 6 |
| Emitted FSM transitions (states × 3 input letters) | 27 | 18 |

Regex unit tests explore reachable pairs of original and minimized states and
check acceptance after every possible next letter.

## State representation and storage

A configuration is an ordered `int64_t` array: visible register values first,
then one hidden DFA state ID per matcher. `state_store.c` compares all entries
linearly and copies new configurations into owned arrays. The array of
`StoredState` records grows geometrically; callers use stable numeric IDs
rather than retaining pointers across insertion. Each record stores its
first-discovery parent and incoming letter, with `SIZE_MAX` as the initial
parent. Those links describe BFS discovery, not the actual run.

Hidden IDs affect equality even when distinct states display identical visible
register values: their future matches may differ. For example, in the default
shofar machine, state 0 and state 2 both display `complete=false`. State 0 is
the start; state 2 follows `t` and has different matcher progress. Their map
entries have different state IDs even though their displayed values match.
With `--minimize`, equivalent hidden progress may instead share an ID. The store frees all configuration arrays and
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
Self-loops and cycles reuse existing IDs. The fixed transition array uses the
configured limit (100 by default, at most 4,096); exceeding it fails before
output publication. The error reports alphabet size, discovered states and
the checked product giving the minimum transitions required for those states;
BFS may have stopped before discovering all reachable states.
An empty alphabet leaves one initial state and no transitions. The FSM also
stores the alphabet size and a 26-entry alphabet-rank map; rank 26 means absent.
For alphabet `{a,c,t}`, rank(`c`) is 1, so state 2's `c` transition is at
index `2*3+1 = 7`. Complete rows follow BFS state order and alphabetical letter
order; no additional state-by-letter transition table is allocated.

## Run and assertion evaluation

`run.c` recursively measures the expanded run with overflow checks, allocates
its input buffer, and expands nested repeats. Zero counts and empty expansions
are handled without repeating empty output. For each actual input,
`fsm_lookup_transition` computes `state * alphabet_size + alphabet_rank[input]`
and returns the existing transition index. It validates the input, alphabet,
state, table completeness, arithmetic and selected record before use; an
inconsistent table yields the existing missing-transition error. It evaluates every final
assertion against the final configuration; a false assertion or runtime
arithmetic error stops compilation. BFS explores all reachable inputs, while
this phase follows only the specified run, including repeated visits.

### Reachability and invariant verification

The parser recognizes `verify` in the trailing statement section and
`reachable` and `always` contextually after it, using borrowed source text in
the token list. These words remain identifiers elsewhere. Separate AST kinds
own the existing expression nodes. Semantic analysis applies the same Boolean
type checking. `assert final` requires a run as the assignment specifies;
`verify` does not. The run assertion loop processes both constructs in source
order and delegates each verification to `verification.c` after the FSM and
actual run are available.

The verifier scans every stored reachable configuration, including the initial
state and states distinguished by hidden matcher IDs, and evaluates the typed
expression without modifying the store. It records the first BFS-ordered state
that satisfies `reachable` or violates `always`, but continues the scan to
check for evaluation errors. The first error aborts verification at its
original expression location, even if an earlier state settled the property.
Normal Boolean short-circuiting applies within each state. Otherwise the
recorded state is a shortest witness or counterexample because BFS stores the
first-discovery parent and incoming letter for each state.

For a witness of length L, `verification_witness` follows parent IDs to state 0,
allocates L bytes and fills them backward. State 0 uses an empty witness without
allocation. The caller frees the buffer. Failed `verify always` statements report the
counterexample and visible values; failed `verify reachable` statements report that
no state satisfies the expression. Allocation failure during failure reporting
does not replace the original verification error. Successful details are emitted
with `--trace` or `--trace-source`, through a separate verification event
that the highlighting collector ignores. Verification events carry the statement location, including
when witness allocation fails. Witness letters are never simulated as the actual run.

With S reachable states and expression-evaluation cost E, each verification costs
O(S·E) time and no per-state allocation. A witness costs O(L) time and O(L)
temporary space. The stored state space is complete for the compiler's input
alphabet, so scanning it is sufficient for these state predicates; it does not
express temporal properties about ordering along a path.

### Optional execution tracing

`run_evaluate_observed` extends the existing run loop with an optional callback;
`run_evaluate` remains a wrapper without one. Start, transition, end, assertion
and completion events are borrowed for the callback only. Each transition
includes its one-based step, input, source, destination and transition index.
The loop still uses the same expanded input buffer and generated transition
table. Ordinary tracing does not evaluate handlers again; source-level tracing
optionally replays the actual handler as described below.

`trace.c` streams events to a borrowed `FILE *`, consulting immutable state
configurations for net visible differences and hidden matcher slots. It reuses
`output_write_value` for integers, Booleans and enums, and borrows annotation
source slices for input names. Non-ASCII and control bytes in descriptions
are escaped as hexadecimal bytes for safe terminal output. The formatter owns
no history and allocates no per-step memory. Assertion failure preserves the
trace and original diagnostic; stream failures stop compilation before output
publication. `RunErrorKind` distinguishes input, allocation, evaluation,
false-assertion and observer failures without depending on diagnostic text.
Assertion events distinguish a false result from an evaluation error. Observer
failure stops a successful execution; if an assertion or evaluation has already
failed, its original diagnostic takes precedence over an observer failure.
The highlighting collector receives the same events when enabled; the trace
formatter itself stores no counts.

For U expanded inputs and R visible registers, direct transition lookup takes
O(U) time; tracing adds O(U·R)
comparisons plus the bytes printed. It uses O(1) extra storage relative to U,
in addition to the existing O(U) expanded input buffer. A self-loop has the
same state ID; hidden matcher progress may change across distinct states whose
visible register values happen to match. The ordinary trace reports net
transition changes, not intermediate assignments; a self-loop can execute
assignments that restore the original configuration. Source-level tracing
reports each executed assignment and its intermediate values.

## Output generation

`output.c` formats `.fsm` transitions, `.inputs` letters, `.map` visible values,
and a `.dot` directed graph. `--pretty` adds `.pretty.dot`, and `--highlight`
adds `.highlight.dot`; the original four formats and contents remain unchanged.
Names use `machine NAME` in the source directory.
For example, `example.fsl` declaring `machine desert` produces `desert.fsm`,
`desert.inputs`, `desert.map` and `desert.dot` beside the source. The general
assignment example uses matching source and machine names; the FSL language
description explicitly assigns the output base to the declared machine name.
All semantic checks, BFS, run execution, assertions and verifications complete before output
publication. The publisher writes each file to an exclusively created staging
file, closes it, reserves or backs up destinations, and installs the four to
six requested files together using the same rollback bookkeeping.
If an installation fails, it attempts rollback and reports retained recovery
copies when restoration fails. Four separate replacements cannot be atomic as
a group; the same limitation applies to five or six files. To avoid a possible source
alias in portable C11, an existing output whose contents exactly equal the source is conservatively rejected, even if it
is a distinct file.

## Optional execution highlighting

`--highlight` installs a bounded `ExecutionStats` observer beside the optional
trace observer. The dispatcher invokes each enabled consumer for the same run
events. `RUN_START` records whether a run exists and visits state 0 when it
does; `RUN_STEP` increments the indexed transition count and marks both state
IDs visited; `RUN_END` records the final state. Collection is O(1) per step and
uses fixed O(S + T) bounded storage (at most `FSM_MAX_TRANSITIONS + 1` states
and `FSM_MAX_TRANSITIONS` transitions). Counters are checked before increment.
The caller owns this stack value, with no allocations or execution history.
A failed run, assertion or verification never reaches publication.

The existing pretty writer consumes these statistics when producing the extra
`.highlight.dot` file. It groups transitions by source, destination and
executed status, sorting letters and printing an individual `xN` count for
each executed letter. Semantic fills and labels remain; execution labels and
outlines show visited, unvisited and final status, with the final outline taking
precedence. In highlighted diagrams absorbing states use a hexagonal shape,
which stays distinct from visited or final outlines and combines with the
double border of an accepting state or dashed border of a rejecting dead state.
The existing pretty diagram retains its heavy-border convention. The execution
summary computes distinct-state and transition
coverage; an empty alphabet has 0.0% transition coverage. Missing runs are
reported without assigning visitation or a final state. Grouping remains
O(T² + 26T) time and O(26T) bounded temporary space. Four required files and
an optional `.pretty.dot` remain byte-identical with or without highlighting.

## Optional pretty Graphviz output

`--pretty` passes a flag from `main.c` to `output.c` after the machine and run
are validated. The pretty writer reads the existing FSM and register values; it
does not change state generation, state IDs, transitions, or run behavior.
`--pretty` and `--minimize` can be combined in either order. The optional DOT
file uses left-to-right layout, rounded labeled nodes, a machine title and an
incoming start arrow. Enum labels use the existing per-register symbolic
metadata; integer registers remain numeric. No execution path is highlighted.

A state is absorbing if the alphabet is nonempty and all its transitions return
to itself. The writer initializes flags from the alphabet and clears a flag
for each transition to a different state. With an empty alphabet no state is
classified absorbing. This property does not imply failure: the Ma'asrot final
configuration is absorbing.

Only when there is exactly one register and it is a match register does its
Boolean value define regex acceptance. Starting from accepting states, the
writer repeatedly scans transitions backwards, marking their predecessors until
no further states can be marked. Unmarked states are rejecting dead states,
including nonabsorbing cycles. A nonaccepting state that can reach acceptance
is an incomplete prefix, not dead. This classification is not an assertion
result or a statement about a particular run. Mixed and ordinary-register
machines have no invented global acceptance condition.

State 0 has a start arrow; green indicates an otherwise ordinary initial state.
Regex accepting states have a purple fill and double border; rejecting dead
states have a red fill and dashed border. Absorbing states have a heavier border.
Each special category is also written in the node label, including combinations
such as accepting and absorbing, so color is not the sole indicator.

For S reachable states and T transitions, absorbing detection takes O(S+T+26)
time. Reverse reachability takes O(S·T+S) worst-case time with repeated scans,
including rejecting cycles. A nonempty alphabet requires at least one
transition per state, and an empty alphabet has only the initial state. The
writer owns a heap-allocated classification array sized to the actual S states.

The writer also allocates at most T groups on the heap, each containing a
source ID, destination ID and 26 letter counts. It scans the transitions and
linearly finds or adds a group; groups appear in first-seen order and letters
are emitted alphabetically. Self-loops use the same grouping rule. Allocations
are overflow-checked and freed on success or failure; allocation failure uses
the existing output rollback path. Grouping takes O(T²) time and O(26T + S)
heap space; emitting letters takes O(26G) for G≤T groups.

### Input annotations and legend

When the lexer encounters a real comment, it recognizes optional
`# @input <lowercase-letter> <description>` metadata. It records the first
valid description per letter in a 26-entry direct table, with an order array
for display. Malformed and duplicate comments do not fail compilation. The
lexer stores source offsets, lengths and locations rather than allocating
strings. `main.c` copies that metadata into `SemanticProgram` before using
it; both borrow the source, which remains alive through output. The same
metadata supplies descriptions to ordinary and source-level traces without
changing FSM generation.

The pretty writer filters entries against the generated alphabet and emits
only annotated, used letters. It places a length-aware, escaped HTML-like
Graphviz table in the graph label below the machine; the title is in a
transparent enclosing subgraph above it. The table is not a state or a
transition. The State Key includes only categories present, using the same
fill colors as state nodes and text describing the start arrow and borders.
It is emitted even when there are no input descriptions. Description text
escapes HTML metacharacters and quotes; each backslash is doubled before
Graphviz applies its escape substitutions, preserving literal sequences such
as `\G`. Long text wraps, and
unprintable control bytes are displayed as spaces.

For source length N and total emitted description length D, comment scanning
is O(N) time; metadata uses O(26) fixed space and requires no separate
allocation. Filtering and layout inspect at most 26 entries and writing costs
O(D). Existing output staging, write-error propagation and rollback apply to
the table as part of the optional file.

The optional destination is staged, reserved/backed up, installed and rolled
back with the required four files. A pretty-output error propagates through
`OutputError`; partial staging files are removed, and unsuccessful recovery can
retain a named backup as with the existing publisher. Grouping reduces drawn
edges only: it does not reduce actual `.fsm` transitions. Long chains can
produce very wide layouts, as in the Maasrot example.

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

### Ownership summary

| Resource | Owner and lifetime |
|---|---|
| Source buffer | `main.c` loads and frees it after AST, semantic data, tracing and diagnostics finish; token and annotation spans borrow it. |
| Token array | Lexer allocates; `main.c` frees after parsing, or lexer frees on failure. |
| AST and normalized nodes | Parser owns partial allocations on failure; the completed tree owns descendants and `ast_free` releases them. |
| Registers, enum metadata and matcher DFAs | `SemanticProgram` owns them until `semantic_free`; names and spans borrow source. |
| NFA, subsets and subset table | Regex construction owns temporaries and frees them on success or failure; DFA arrays transfer to the semantic program. |
| Combined states and parent links | `Fsm` owns `StateStore` and its configuration copies; `fsm_free` releases them. |
| Expanded run and failure context | `RunResult` owns the run on success; failure can transfer it to `RunError`. FSM errors own optional snapshots and witnesses. Their matching free functions release them. |
| Source replay buffers | `SourceTrace` owns reusable arrays and borrows the program, FSM, source and stream. |
| Output staging | Publisher owns paths and scratch arrays, removes staged files, and retains a named backup when restoration fails. |

## Algorithmic complexity

These are implementation-level worst-case bounds, excluding allocator
management and I/O costs unless stated. Array-growth copy costs are included;
the Thompson construction bound is amortized over geometric growth. `B` is source bytes, `P` token/AST nodes, `D` declarations,
`E` name references, `L` maximum name length, `R` registers, `M` matchers,
`W=R+M`, `S` reachable combined states, `A≤26` alphabet letters, `T=S*A` on a
successful complete machine, `H` work to evaluate one handler, `U` expanded
run length, `Q` run-AST nodes, `h` run-AST depth (at least 1), and `Z` total
work to evaluate final assertions. For regexes, `p` is pattern length,
`N=O(p)` is the NFA state count, `Dfa` is the number of discovered subsets,
`k=26` is the number of letters, `n` is the input DFA state count and `r≤n`
is its reachable state count; `E_v` is one verification expression evaluation
and `L_w` a witness length. The configured transition limit bounds `T` for
successful output.

| Operation | Time | Additional space and notes |
|---|---|---|
| Lexing | O(B) | O(P) token array; fixed keyword table and geometric growth. |
| Parsing | O(P) | O(P) AST plus recursion depth. |
| Semantic names/types | O((D² + E·D)·L + P + B), excluding regex compilation and expression evaluation; enum checks additionally scan members as described above | O(D) register/constant tables plus normalization nodes and enum metadata. Duplicate and name lookups are linear comparisons, not hashes. Constant initializers are also evaluated. |
| Expression/handler evaluation | O(nodes actually visited) | O(expression/block recursion depth); short-circuiting can skip subtrees. |
| Thompson NFA | O(p) amortized for pattern length `p` | O(p) NFA and parser stack; NFA state count `N=O(p)`. |
| DFA subset construction | Expected O(k·Dfa·N² + k·Dfa²) under well-distributed hashes; worst-case O(k·Dfa·(N² + Dfa·N + Dfa)) | O(Dfa·N + k·Dfa + N), including O(Dfa) hash slots. A lookup hashes O(N) bytes; collisions require exact O(N) comparisons and can yield O(Dfa·N) lookup. Doubling costs O(Dfa·N) per resize, amortized O(N) per insertion. Repeated-scan closure can take O(N²), and exact-sized DFA table reallocations can copy rows. `Dfa` can be exponential in `N`. |
| Moore minimization | O(n + k·r³) | O(n) temporary arrays and O(k·r) new table for `n` input states and `r≤n` reachable states. |
| State lookup | O(S·(W+1) + W) per candidate | O(S·W + S) stored values and records. Comparisons scan values linearly; a growth operation can copy O(S) records. |
| Combined BFS | O(T·(1 + R + M + H + S·(W+1)) + P + B) | O(S·W + S + T + W), excluding AST and DFAs. Matching-state updates and handler work occur per transition. |
| Run expansion and simulation | O(P + B + Q + U·h + U + Z) | O(U + h), excluding the AST and FSM. Measuring repeat counts scans source digits; validated transition lookup is O(1) per input. |
| Verification | O(S·E_v) per property | O(expression recursion); witness reconstruction costs O(L_w) time and memory for path length L_w. |
| Source-level replay | O(U·(W + H) + bytes emitted) | O(W) reusable buffers plus evaluator recursion; only actual run steps replay. |
| Output | O(bytes emitted + existing destination bytes inspected), plus filesystem operations | Staging uses disk space proportional to output and path bookkeeping; four to six replacements and possible rollback are separate operations; optional pretty grouping adds O(T² + 26T + 26G) work and O(26T + S) heap space (see above). |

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

## Enhanced diagnostics

Each stage still returns its first error to `main`, which renders the category,
message and optional source excerpt to stderr through `diagnostics.c`. Lexical
and parser tokens carry byte offsets and one-based line/column positions; AST
operators retain their tokens, including through update normalization. Semantic,
regex and evaluation failures preserve the relevant line and column. Regex and
allocation failures are explicitly classified at their origin. The renderer
borrows the source buffer, validates positions, expands tabs, clips long lines
and allocates no excerpt buffer. The source outlives all diagnostic rendering.
The lexer counts CRLF as a single newline without changing byte offsets; the
newline token points to the original LF byte. A standalone CR remains one
horizontal whitespace byte, including at EOF, and the renderer treats it as
part of that line. Mixed LF/CRLF inputs follow the same rule.

Each state-store entry records its BFS parent and incoming input. The shared
`state_store_witness` walks those links twice, allocating exactly the path length
and optionally appending the failed transition letter. Breadth-first state
order and alphabetical letter order make the first failing transition shortest
and deterministic; it need not have a destination state. Verification errors
retain a failing state ID and borrow the live FSM's values. Final assertion
errors retain the expanded actual run, which need not be a shortest path.
The error display writes at most 64 run letters, preserving full runs up to
that length and otherwise displaying 32 letters from each end and the exact
total. This reads the existing buffer without another allocation and does not
change simulation, trace, highlighting or output files.

On handler failure, `FsmError` takes ownership of the evaluator's existing
working array before the partially built FSM is freed. This array contains
matcher updates and all successful earlier assignments; the state store is not
mutated. The error also owns its optional witness. `fsm_error_free` releases
both. `RunError` owns an actual run transferred on final assertion failure;
`run_error_free` releases it. No snapshot is allocated for successful
transitions. If witness allocation fails the original error and available
register values remain intact. The renderer prints only visible registers via
the existing value formatter, never hidden matcher IDs.

For source size B, locating a line is O(B); excerpt rendering is proportional
to the displayed bytes. A witness of length L requires O(L) time and memory.
Inspecting R visible registers takes O(R) operations plus emitted name/value
bytes; the failure snapshot reuses an existing working array. Successful BFS
asymptotic time and space are unchanged. Rendering an actual run now takes
O(min(U, 64)) time and O(1) extra space for expanded run length U; expansion
and simulation continue to require their existing O(U) storage and work.

Temporary output-path creation reports a structured status distinguishing
size overflow, allocation failure and file creation failure. Allocation errors
use the memory category; size and filesystem errors use the output category.
The output publisher owns each successful path until cleanup; a failed helper
frees its path before returning. Rollback appends recovery details without
replacing the primary diagnostic category or message.

## Source-level execution tracing

The parser records source byte spans for assignment statements, conditional
headers and final assertions before semantic normalization. Those slices borrow
the source buffer; original operators, multiple statements on a line, comments
and multiline expressions remain available without independent text copies.
Source and AST remain alive throughout the trace. Embedded line endings and
control characters are rendered safely; expressions are never reevaluated merely
to print them.

`fsm_evaluate_transition` is shared by BFS and detailed replay. It copies the
source configuration, advances match DFAs and visible match values, and invokes
the same handler evaluator. Optional borrowed evaluator events report match
updates, handler selection, evaluated conditions and assignments with their
pre-wrap and final values. A failed observer is suppressed while evaluation
finishes, preserving any primary evaluation error. With tracing disabled BFS
passes no observer and the actual run performs no extra handler evaluation.

`source_trace.c` owns two reusable arrays and borrows the program, source,
FSM and output stream. On each actual run event it streams statement details,
then compares every visible value and hidden matcher ID against the stored
destination. A mismatch or trace failure stops compilation before publication.
It never changes stored states or follows verification witnesses; highlighting
continues to receive actual run events only. Source trace and ordinary trace
share run-level reporting, while `--trace` without `--trace-source` is unchanged.

For L run steps, R configuration slots and handler evaluation cost E per step,
replay adds O(L*(R+E) + output bytes) time, including copies, matcher updates,
comparison and streaming. Scratch storage is O(R), plus evaluator recursion,
independent of L and excluding the existing expanded run. Source-span fields
add O(P) fixed metadata over P AST nodes; no per-step history is retained.

## Build configuration and bounded stack storage

`MAX_TRANSITIONS` is validated from 1 through 4,096 and passed to every build as
`FSM_MAX_TRANSITIONS`; plain `make` selects 100. A configuration stamp
invalidates generated compiler and test binaries on a switch, including a
rapid switch on Make versions with one-second timestamp precision. All binary
targets depend on the shared header list.

The FSM transition array and highlighting counters remain fixed-size stack
values bounded by the configured limit. On the tested 64-bit build at 4,096,
`sizeof(Fsm)` is 98,376 bytes and `sizeof(ExecutionStats)` is 36,896 bytes:
135,272 bytes combined, excluding other stack frames and recursion. Graphviz
scratch storage instead grows with the actual machine on the heap. An extended
compiler does not modify the professor's simulator; machines above 100 require
a separately configured compatible simulator.
