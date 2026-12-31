#ifndef FSL_FSM_H
#define FSL_FSM_H

#include "semantic.h"
#include "state_store.h"
#include "evaluator.h"

#ifndef FSM_MAX_TRANSITIONS
#define FSM_MAX_TRANSITIONS 100
#endif
#if FSM_MAX_TRANSITIONS < 1 || FSM_MAX_TRANSITIONS > 4096
#error FSM_MAX_TRANSITIONS must be between 1 and 4096
#endif

typedef struct { size_t from, to; char input; } FsmTransition;
typedef struct {
    StateStore states;
    FsmTransition transitions[FSM_MAX_TRANSITIONS];
    size_t transition_count;
    unsigned char alphabet[26];
    unsigned char alphabet_rank[26], alphabet_size; /* Rank 26 means absent. */
} Fsm;

typedef struct {
    size_t line, column; const char *message; DiagnosticCategory category;
    char *witness; size_t witness_length; int has_witness; char handler;
    int64_t *values; /* Owned working configuration, or NULL. */
    int limit_exceeded, minimum_available;
    size_t alphabet_size, discovered_states, minimum_transitions, configured_limit;
} FsmError;
void fsm_error_free(FsmError *error);

/* Returns the authoritative transition index, or zero if lookup is invalid. */
int fsm_lookup_transition(const Fsm *fsm, size_t state, char input, size_t *index);

/* Scratch arrays hold count + matcher_count values, do not overlap source.
 * Returns 1 on success, 0 for evaluation error, -1 for invalid matcher state.
 * Optional events borrow their contents; observer failure is recorded separately. */
int fsm_evaluate_transition(const SemanticProgram *program, const int64_t *source,
                            char letter, int64_t *updated, int64_t *next,
                            EvalError *error, EvalObserver observer, void *context,
                            int *observer_failed);

/* Requires a successfully validated program and its AST. On success, caller
 * owns result and frees it with fsm_free. On failure partial state is freed.
 * On failure call fsm_error_free to release optional diagnostic context.
 * Source and AST are borrowed only during generation. */
int fsm_generate(const SemanticProgram *program, const AstNode *tree,
                 Fsm *result, FsmError *error);
void fsm_free(Fsm *fsm);

#endif
