#ifndef FSL_FSM_H
#define FSL_FSM_H

#include "semantic.h"
#include "state_store.h"

#define FSM_MAX_TRANSITIONS 100

typedef struct { size_t from, to; char input; } FsmTransition;
typedef struct {
    StateStore states;
    FsmTransition transitions[FSM_MAX_TRANSITIONS];
    size_t transition_count;
    unsigned char alphabet[26];
} Fsm;

typedef struct {
    size_t line, column; const char *message; DiagnosticCategory category;
    char *witness; size_t witness_length; int has_witness; char handler;
    int64_t *values; /* Owned working configuration, or NULL. */
} FsmError;
void fsm_error_free(FsmError *error);

/* Requires a successfully validated program and its AST. On success, caller
 * owns result and frees it with fsm_free. On failure partial state is freed.
 * On failure call fsm_error_free to release optional diagnostic context.
 * Source and AST are borrowed only during generation. */
int fsm_generate(const SemanticProgram *program, const AstNode *tree,
                 Fsm *result, FsmError *error);
void fsm_free(Fsm *fsm);

#endif
