# Roadmap and project history

This document preserves planning, open questions and alternatives. **Optional**
means considered, not approved for automatic implementation. **Deferred**
means deliberately postponed; **Excluded** means not planned under the current
project constraints. The assignment remains authoritative, and significant
design changes require discussion before implementation.

## Completed milestones

| Status | Original progression and outcome |
|---|---|
| Completed | 1. Build and test the separate, unmodified professor simulator; establish the C build and test harness. |
| Completed | 2. Handwritten lexer with token positions, patterns, strings, comments and lexical errors. |
| Completed | 3. Recursive-descent parser, AST and parser-only printer, including blocks, precedence and repeat syntax. |
| Completed | 4. Semantic validation and evaluator: names, types, register ranges, ordered statements, conditions, wrapping and checked arithmetic. |
| Completed | 5. Deterministic reachable-state BFS, linear state store and 100-transition check. |
| Completed | 6. Run/repeat, final assertions and the four output files, including staged output and rollback. |
| Completed | 7. Independent regex parser, Thompson NFA, DFA construction, matcher integration and tests for hidden progress and update ordering. |
| Completed | 8. Baseline fixtures and named constants with compile-time evaluation; compare against literal programs. |
| Completed | 9. `+=` and `-=` normalized to assignments; output comparison with explicit forms. |
| Completed | 10. Standalone `++` and `--` using the same normalization path, with wraparound tests. |
| Completed | 11. `*`, `/`, `%` and their compound forms, checked evaluation and combined-extension regression tests. General constant folding was discussed separately and remains **Planned**, not implemented. |
| Completed | Optional individual-regex DFA minimization using Moore refinement, with equivalence and simulator tests. |
| Completed | Optional static `--pretty` Graphviz output groups labels, classifies absorbing states and single-matcher regex acceptance/dead states, and displays optional input-comment descriptions and a style key without changing the FSM. Actual-run highlighting remains optional future work. |
| Completed in part | 12. Three original examples and local simulator checks are present. Ada, final review, publication and presentation remain below. |

## Remaining submission requirements

- **Required before submission — Ada:** build and run compiler tests and
  simulator compatibility checks on `ada.sterncs.net`; record the compiler,
  commands and results. Local macOS results do not establish Ada portability.
- **Required before submission — final verification:** rerun `make check`,
  supported sanitizer tests, simulator tests and the three examples. Review
  output paths, error behavior and the professor's current instructions.
- **Planned — diagrams and documentation:** render the DOT outputs with
  Graphviz and visually inspect them; complete a final documentation review.
  The earlier layout also proposed a dedicated `docs/LANGUAGE.md` reference;
  creating one remains optional if the README and architecture are insufficient.
- **Required before submission — GitHub:** verify the repository is public,
  all intended commits are pushed, and the final implementation is on `main`.
  Change visibility only with explicit authorization.
- **Required before submission — presentation and oral examination:** prepare
  the three examples and be able to explain every submitted algorithm and code
  path, including authorship and AI-assisted work.
- **Awaiting confirmation — extension grading:** the previous plan grouped
  named constants, update shorthand, and additional arithmetic as three
  distinct categories, without assuming `+=` and `++` count separately. DFA
  minimization is now implemented as an additional opt-in optimization; confirm
  how the professor classifies each feature rather than assuming credit.

## Potential future extensions

No exact new syntax or flags were previously approved for these features. The
modules and designs below are options to review, not implementation commitments.
Difficulty estimates are relative and assume preserving the existing baseline.

| Status and idea | Purpose, proposed behavior and modules | Data, dependencies, edge cases and tests | Tradeoff and educational value |
|---|---|---|---|
| Optional — execution tracing | Report the actual run's input, old/new states, and register values or changes. Extend `run.c` and CLI/output interfaces; a flag and format would need design. Existing borrowed input-description metadata could supply human-readable input names. | Store or stream per-step records with clear ownership; account for empty runs, revisits and long repeats. Compare trace steps with simulator and map, including cycles. | Medium effort; makes behavior easy to demonstrate but can produce large output and must not alter required file formats. |
| Optional — Graphviz path highlighting | Mark edges traversed by the actual run while retaining the full reachable graph; extend `run.c` and `output.c`. | Depends on tracking actual transitions, including repeated edges; own and free the path or edge counts. Check empty runs, cycles and DOT escaping; render and compare graphs. | Medium; visually engaging but a single highlighted edge can hide how often it was used. |
| Optional — transition frequencies | Count how often each transition occurs in the actual run and optionally show counts in a visualization or trace. | Extend run recording and output; define ownership and handle repeated edges, empty runs and count overflow. Compare counts with known input sequences. | Builds on run tracking; useful for demonstrations, but adds storage and display choices. |
| Optional — source-level tracing | Explain executed source statements and selected branches, not BFS exploration; extend evaluator, AST metadata and run reporting. | Depends on preserving source spans through normalization and mapping each actual step to statements. Test nested conditions, short-circuiting, shorthand and revisits. Trace storage needs explicit lifetime. | High effort; strong presentation value, but instrumentation can complicate a readable evaluator. |
| Optional — reachability assertions | Check a property across all reachable configurations and provide a shortest input witness using existing BFS parent links. Syntax and failure semantics are undecided; extend lexer/parser, semantics and FSM analysis. | Separate exploration witnesses from the actual run; reconstruct paths via parent IDs and free buffers. Test initial-state failures, cycles, multiple witnesses and match progress. | High effort; demonstrates BFS and verification, but adds language and reporting complexity. |
| Optional — `else if` | Express condition chains, potentially lowering to nested conditionals in parser/AST. Exact grammar and source locations need review. | Preserve evaluation order and diagnostic locations; check nested else association, multiline input and short-circuit behavior. Own any new AST nodes under existing tree rules. | Low–medium effort; readable programs, modest algorithmic novelty. |
| Optional — `switch` | Dispatch among cases; decide syntax, matching, defaults, duplicates and fall-through before implementing. Potentially lower to existing conditionals. | Extend lexer/parser, semantic checking and possibly AST normalization; test invalid/duplicate cases, default and nesting. New nodes or lowered trees need normal ownership/cleanup. | High effort; convenient for multiway state logic but has many semantic choices. |
| Completed — named-value registers | Register-specific enum domains use contextual member resolution and strong typing. | Ordinals occupy existing state slots; persistent domain metadata supplies symbolic output. | See the architecture and testing documents for design and verification. |

## Deferred optimizations

| Status | Idea, reason for deferral, and conditions for reconsideration |
|---|---|
| Planned, not implemented | **General constant folding:** simplify safe constant expressions after type checking. Reuse checked evaluation, preserve source locations and short-circuit behavior, and leave potentially failing expressions unevaluated when reachability is unknown. Compare folded programs with equivalent literals and test overflow, guarded division and skipped branches. Named constant initializers already evaluate at compile time; that is not a general folding pass. |
| Deferred | **Hash-based state lookup:** linear comparison is simple and sufficient under 100 transitions. Reconsider if a supported simulator/format permits much larger state spaces; preserve exact equality, BFS discovery order, stable IDs, failure handling and collision tests. |
| Deferred | **Mixed-radix configuration encoding and bit packing:** reduce storage/comparison overhead, but require bounds checks, encoding design and care with matcher IDs. Measure before adopting and compare generated machines with the array representation. |
| Deferred | **Arenas or other allocation strategies:** individual AST nodes have simple ownership and error cleanup. Consider arenas only if measured allocation overhead justifies changing lifetimes; test partial failures and cleanup. |
| Deferred | **Final combined-FSM minimization:** could reduce transitions but changes observable state identities and default BFS numbering. Preserve register observations and default specification behavior; design an opt-in mode and prove equivalence before considering it. |
| Deferred / not planned | **Lazy DFA construction:** build matcher states only as needed. Eager construction is simpler and full BFS often needs reachable matcher states anyway. Reconsider only if measured eager state growth is a practical problem; test determinism and resource failures. |
| Completed | **Individual regex DFA minimization:** Moore refinement is implemented as opt-in `--minimize`; it is distinct from final FSM minimization. |

## Alternative architectural approaches

- **Recursive descent versus table-driven parsing:** the handwritten parser
  exposes the grammar, precedence and diagnostics in understandable functions;
  a table-driven parser could help a much larger grammar but would add
  machinery. Parser generators are prohibited by the assignment.
- **Typed AST evaluation versus intermediate instructions or bytecode:**
  direct evaluation keeps statement order and source locations visible. A
  normalized instruction representation might become useful if the language
  grows; a full bytecode VM is excluded under the current scope.
- **Linear lookup versus hashing:** arrays and linear equality are easy to
  inspect and preserve BFS numbering; hashing adds collision and allocation
  complexity and is deferred until measurements justify it.
- **Individual allocations versus arenas:** explicit ownership and reverse
  cleanup make failure paths visible; arenas can simplify bulk freeing but
  change lifetime and error-handling assumptions.
- **Eager DFA construction versus lazy construction; minimized versus raw
  DFA:** eager tables make each input update a lookup but can grow
  exponentially. Optional minimization merges equivalent matcher states while
  retaining the default representation and numbering when disabled.
- **Module boundaries:** the earlier sketch proposed separate `normalize.c`
  and `diagnostics.c`; current normalization is in `semantic.c` and stage
  diagnostics are returned to `main.c`. Splitting them is not a requirement;
  reconsider if growth makes the current modules hard to understand. The
  earlier plan also considered collecting independent semantic errors where
  safe; the current analyzer stops on the first error.

## Open design decisions

### Confirmed

- **Completed — wildcard alphabet:** the professor confirmed that `.` adds all
  26 lowercase letters to the static machine alphabet. The old local question
  note proposing a smaller alphabet is superseded.
- **Completed — simulator contract:** current default and minimized modes keep
  the supplied simulator and its 100-transition limit unchanged. The professor
  also noted in discussion that the limit was somewhat arbitrary and might be
  changed if examples require it. How to reconcile such a change with the
  assignment's unmodified-simulator requirement remains **Awaiting confirmation**;
  no limit change is implied.

### Documented implementation decision

- **Output base name:** output files use the declared machine name in the source
  directory. The general assignment example uses matching source and machine
  names, while its specific FSL language description assigns the output base to
  the declared machine name. Thus `example.fsl` containing `machine desert`
  produces `desert.fsm`, `desert.inputs`, `desert.map` and `desert.dot` beside
  the source. This is an implementation decision, not a reported individual
  confirmation by the professor.

### Awaiting confirmation or review

- **First line:** the assignment says `machine` must be the first line; the
  parser accepts preceding blank or comment-only lines as long as it is the
  first meaningful declaration. Confirm that interpretation.
- **Lexical and grammar interpretations:** confirm ASCII/case-sensitive names
  and reserved keywords; lowercase, unescaped run strings and empty strings;
  multiline expressions; empty handler/conditional blocks; nonempty repeat
  blocks and zero repeats; declaration order; repeated semicolons; and
  whitespace-separated multiline run items. These are implemented choices,
  not additional confirmed professor rulings. The ignored local question note
  contains the earlier question list; its wildcard assumption is outdated.
- **Extension classification:** confirm whether named constants, update
  shorthand, arithmetic and optional DFA minimization qualify as distinct
  extensions and how they should be demonstrated. Do not assume related
  shorthand forms count separately.
- **Regex syntax:** the implementation accepts lowercase pattern letters and
  the listed operators; escaping and empty alternatives are not implemented.
  Confirm any required behavior beyond the assignment's stated operators.

## Intentionally excluded features

- **Excluded — dead-code elimination:** outside the approved project scope; it
  would complicate explanation and could change diagnostics or state discovery.
  Reconsider only on explicit request and after discussing the tradeoffs.
- **Excluded — full bytecode VM:** the typed AST evaluator already covers the
  language and is easier to explain; an intermediate instruction form is an
  alternative to evaluate if requirements change, not a commitment.
- **Not planned — lazy DFA construction:** retained above as a deferred
  alternative, not a proposed task to perform automatically.
- External parser generators, regex libraries, compiler generators, changes to
  the supplied simulator, and changes to its output contract are outside the
  assignment/current safeguards.

## Suggested optional implementation order

After required submission verification, a possible sequence is: (1) simple
actual-run tracing for visible presentation value; (2) Graphviz highlighting
if the trace representation proves useful; (3) safe constant folding as a
small compiler optimization; (4) `else if` for syntax practice; (5) source
tracing or reachability assertions for deeper compiler/BFS work; and (6)
`switch` or performance restructuring only if a
specific use case justifies their complexity. This order is **optional** and
not a commitment to implement any feature. Define syntax, ownership, tests and
regression risks before selecting one.

## Future testing improvements

Extend allocation-failure injection beyond current minimizer/output cases;
add broader generated-pattern and state-machine equivalence tests; compare
folded and unfurled expressions if folding is implemented; cover large and
adversarial inputs and resource exhaustion; test deeper rollback failures;
and run the full suite across supported compilers and Ada. The earlier layout
also suggested separate `tests/valid/`, `tests/invalid/` and `tests/expected/`
fixture directories; current tests use C and shell fixtures instead, so create
such directories only if they improve maintainability. Preserve fixtures,
100/101-transition checks, nonzero register bounds, guarded division, negative
remainders, regex/division token interactions and source-name/output-name tests.
