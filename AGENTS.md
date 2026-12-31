# FSL compiler repository instructions

## Before modifying code

- Before implementing each milestone, read `reference/ASSIGNMENT.md` from the compiler repository root. Compare the relevant requirements and examples with `README.md` and `docs/ARCHITECTURE.md`.
- The professor's original assignment takes precedence. Flag any discrepancy to Arlette before implementing the affected behavior. Identify the conflicting requirements and discuss the proposed resolution.
- If the assignment is missing, tell Arlette which requirements remain unverified and ask for the local copy. Continue independent work that does not depend on those requirements.
- Keep `reference/ASSIGNMENT.md` local. Check that Git ignores it before staging changes. Never force-add or publish the assignment.
- Inspect the current repository, existing implementation, and Git status first. Do not replace an existing working implementation blindly.
- Explain intended changes and tradeoffs before implementing unfamiliar or consequential algorithms.
- Preserve diagnostic categories, source locations, failure-only snapshots and the distinction between BFS witnesses and actual runs.
- Keep source-trace replay and BFS on the shared transition evaluator; compare visible and hidden state without mutating stored configurations.
- Preserve BFS row order and validate direct transition lookup against its stored record.

## Learning and collaboration

- Explain the purpose of each new module before implementing it.
- Explain important data structures, memory ownership and algorithmic complexity.
- Prefer readable implementations that the student can independently reproduce and explain.
- When multiple reasonable approaches exist, present the tradeoffs before selecting a consequential design.
- Avoid implementing multiple milestones in a single request unless explicitly instructed.
- At the end of each milestone, provide a short walkthrough of the implementation and its tests.
- Before implementing a significant departure from `docs/ARCHITECTURE.md`, discuss it with Arlette. Explain the proposed change, why it would help and which modules or tests it would affect. Wait for her approval before proceeding.

## Non-negotiable constraints

- Use portable C11 and standard-library functionality. No Lex, Flex, Yacc, Bison, external regular expression libraries, or existing compiler/state-machine generators.
- Do not modify the supplied simulator. Preserve its exact output contract and deterministic BFS numbering. Keep 100 transitions as the default; configured builds may use up to 4,096 and require a compatible simulator above 100.
- Preserve source locations and report clear diagnostics. Validate before publishing any of the four output files.
- Keep modules independent, functions understandable, and code readable enough that Arlette can explain every part in the presentation.
- Respect the assignment's academic-integrity requirements: Arlette is responsible for understanding and being able to explain all submitted code, including AI-assisted work.
- Do not add dead code elimination, a full bytecode VM, or unapproved optional optimizations or features.
- Keep flags or syntax for extensions backward compatible with the required language. Run the baseline tests after each extension.

## Extension scope

- The required language and the named-constant, update-shorthand, arithmetic, enum-register, pretty Graphviz, execution tracing, execution highlighting, reachability verification and optional regex-DFA-minimization extensions are implemented. `assert final` requires a run; independent state-space checks use `verify`. Consult `docs/ROADMAP.md` before implementing optional features; distinguish proposed ideas from approved work.
- Resolve constants during compilation. Normalize register update shorthands into ordinary assignments after type checking. Preserve the original source location and apply the same wrapping rules as an explicit assignment.
- Preserve checked arithmetic, short-circuit evaluation and wrapping only at assignment. Do not assume the two shorthand features count separately for grading.
- Source-level tracing is implemented; defer `else if` and `switch` until explicitly requested. Preserve source locations, BFS parent links and the distinction between exploration and the actual run.

## Reference simulator

The [professor's simulator](https://github.com/ashamash/fsm) is a separate Git repository. Resolve these paths from the compiler repository root, even when both folders are open in VS Code.

- Read `../fsm/README.md` for usage, inspect `../fsm/fsm.c` for behavior and consult `../fsm/tests/` for compatibility cases.
- Build with `make -C ../fsm` and run the supplied suite with `make -C ../fsm test`.
- Run `../fsm/fsm <machine>.fsm <machine>.inputs` with the generated file paths. Compare the simulator's final state with the compiler's expected state and the corresponding entry in the generated map.
- Keep the Makefile defaults configurable with `FSM_DIR ?= ../fsm` and `FSM_BIN ?= $(FSM_DIR)/fsm`. Honor overrides in integration tests. If the simulator is unavailable, report which checks could not run.
- Keep the professor's files unchanged. Do not copy, stage or commit simulator sources, binaries or tests in the compiler repository.

## Implementation and verification

- Start with the unmodified simulator, Makefile and test harness. Keep the simulator outside this repository.
- Follow the ownership rules in `docs/ARCHITECTURE.md`. Document who frees each allocation and what happens if allocation fails. Avoid pointers into arrays that can move during growth.
- Use tagged unions for AST nodes, numeric register IDs and a direct table for lowercase handlers. Regex subset hashing and optional DFA minimization are implemented; defer arenas, combined-FSM state hashing and final FSM minimization unless approved.
- For each milestone, explain the design, implement one component, run focused tests, fix failures, walk through the result with Arlette, then rerun the relevant regression suite before proposing a commit.
- Use C unit tests and shell integration tests. Check exact output, simulator compatibility, error cases and preservation of existing outputs. If Ada or the simulator is unavailable, identify the checks still outstanding.

## Development workflow

- Use one active topic branch at a time, starting from current `main`. Suggested names include `chore/setup`, `feature/lexer` and `feature/parser`. Keep commits small and descriptive, using prefixes such as `build:`, `feat:`, `test:`, `fix:`, `docs:` and `refactor:`.
- Review changes before merging and preserve individual commits. Only merge when requested.

- Prefer small changes with focused tests and explicit edge cases; test each module independently when possible.
- Report actual verification commands and results; never claim a test passed if it was not run.
- Keep planning docs current when the student approves a design change. When a feature is completed, update the relevant README, architecture, testing and roadmap documentation.
- Do not commit, push, publish the repository, or change its visibility without explicit user instruction. Never commit credentials, personal tokens, local temporary build outputs or unrelated files.
- Explain what changed, why, and what remains uncertain after each milestone.
