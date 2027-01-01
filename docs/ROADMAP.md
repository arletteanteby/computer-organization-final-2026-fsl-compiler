# Roadmap and project history

The assignment is authoritative for required behavior. The ideas below are
alternatives for discussion, not commitments to add features.

## Completed milestones

- Handwritten lexer, recursive-descent parser, AST, semantic analysis,
  checked evaluator, breadth-first FSM generation, runs, assertions and the
  four required output formats.
- Named constants, compound assignment and increment/decrement, additional
  arithmetic and enum registers.
- Thompson NFA and eager DFA construction, hash-based subset lookup and
  optional individual regex DFA minimization.
- Pretty Graphviz, input annotations, execution and source-level tracing,
  highlighting with frequencies, enhanced diagnostics and independent
  reachability/invariant verification.
- Configurable transition limits, direct run-transition lookup and shared
  build dependencies. Combined-state lookup remains linear.
- Three original examples with state-space properties and automated rendering
  of ten example diagrams.

## Remaining submission requirements

- Run the compiler, simulator and relevant tests on Ada Linux; record compiler
  version, commands, results and any unsupported checks.
- Review the final changes and verify that the intended commits are on GitHub
  and the repository meets the professor's visibility and submission rules.
  Publishing and visibility changes require explicit authorization.
- Prepare to explain the examples, implementation, design choices and all
  submitted code in the presentation.

## Potential future enhancements

- General constant folding could simplify safe expressions after type checking;
  preserve checked arithmetic, short-circuit behavior and source locations.
  Named constant initializers are already evaluated; this is not general folding.
- `else if` and `switch` could make multiway logic clearer after their syntax,
  branch semantics and diagnostics are agreed upon.
- Broader generated regex and machine tests could compare independent models,
  exercise allocation failures and explore adversarial inputs.
- Resource-exhaustion safeguards could bound nesting, run size or regex growth,
  but require explicit policy and diagnostics.

## Deferred architectural alternatives

- **Combined-state hashing:** linear comparison is easier to inspect and
  preserves BFS order; revisit if larger configured machines warrant measured
  additional complexity. Regex subset hashing is already implemented separately.
- **Streaming run execution:** the complete expanded input is stored today,
  simplifying `.inputs`, diagnostics and replay; streaming would change those
  lifetimes and repeat handling.
- **Mixed-radix encoding or bit packing:** could reduce configuration storage,
  but need checked encoding and careful handling of hidden matcher state.
- **Memory arenas:** individual AST allocations have explicit ownership and
  partial-error cleanup; arenas would change lifetimes and failure handling.
- **Lazy DFA construction:** eager tables simplify matcher updates, but may grow
  exponentially. Reconsider only with a measured need.
- **Combined FSM minimization:** unlike individual DFA minimization, this can
  change observable configurations and required BFS numbering.
- **Recursion limits:** parsing and evaluation remain recursive without an
  arbitrary depth limit; deep inputs can exhaust the stack. A limit would need
  an agreed policy rather than an undocumented threshold.
- **Integer literals:** keep the current checked literal evaluation; no separate
  numeric representation or constant-folding pass is planned in this milestone.
- **Transition limit:** default 100 matches the unchanged simulator; compiler
  builds can select 1–4,096, with a compatible simulator needed above 100.

## Intentionally excluded features

Dead-code elimination, a full bytecode VM, parser generators, external regex
libraries and modifications to the supplied simulator are outside the current
scope. Multiple-error recovery is also outside the present first-fatal-error
design. Reconsider only after an explicit scope discussion.

## Remaining design ambiguities

- The assignment says `machine` is on the first line; the parser accepts
  leading blank or comment-only lines and requires it as the first declaration.
- Output basenames follow the declared machine name in the source directory;
  the assignment's general example uses matching source and machine names.
- Case-sensitive ASCII identifiers, empty strings and blocks, zero repeats,
  multiline expressions, declaration ordering and regex edge cases are
  documented implementation choices; confirm any professor interpretation
  that differs from the supplied assignment.
- The professor confirmed that regex `.` contributes all 26 lowercase letters
  to the machine alphabet and authorized the configurable compiler limit.
