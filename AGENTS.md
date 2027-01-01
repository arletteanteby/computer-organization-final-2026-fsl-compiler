# FSL compiler development instructions

## Before changing the project

- Read `reference/ASSIGNMENT.md`, inspect Git status and the relevant code, and
  compare required behavior with `README.md` and `docs/ARCHITECTURE.md`. The
  assignment is authoritative; discuss a discrepancy before changing behavior.
- The assignment is local and ignored. Never force-add or publish it.
- Explain meaningful algorithms, ownership, complexity and tradeoffs. Discuss
  significant architectural departures before implementing them; wait for
  approval when the user requests it.
- Preserve first-fatal-error diagnostics, source locations, BFS numbering,
  witness semantics, source-trace replay and the output rollback contract.

## Implementation

- Use portable C11, handwritten scanning/parsing and no external regex or
  compiler generators. Keep the professor's simulator separate and unchanged.
- The default transition limit is 100; configured builds allow 1–4,096 and
  require a compatible simulator above 100. Preserve rank-ordered BFS rows.
- Follow ownership and cleanup rules in `docs/ARCHITECTURE.md`; borrowed source
  spans require the source buffer to remain alive. Never retain pointers into
  arrays across a possible realloc.
- Keep modules understandable, comments selective and focused on non-obvious
  invariants, and avoid unrelated refactoring or unapproved features. Preserve
  short-circuit evaluation, ordered assignments and normalization source spans.
- This is a learning project: provide a walkthrough the student can reproduce
  and explain, including algorithms, memory, tests and limitations.

## Testing and workflow

- Use focused C and shell tests, then run relevant regression and sanitizer
  suites. Check simulator compatibility and output preservation. Report actual
  results and unsupported checks; macOS results do not establish Ada portability.
- Consult `docs/ROADMAP.md` for completed and deferred work. Do not silently
  implement future ideas. Keep documentation accurate when behavior changes.
- Preserve existing work, use the requested branch workflow and do not commit,
  merge, push, publish or change visibility without user authorization. Never
  commit credentials, temporary build outputs or unrelated files.
