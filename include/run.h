#ifndef FSL_RUN_H
#define FSL_RUN_H

#include "fsm.h"

typedef struct {
    char *inputs; /* Owned; may be NULL when length is zero. */
    size_t length, final_state;
} RunResult;

typedef enum {
    RUN_ERROR_NONE, RUN_ERROR_INPUT, RUN_ERROR_MEMORY,
    RUN_ERROR_EVALUATION, RUN_ERROR_ASSERTION, RUN_ERROR_VERIFICATION, RUN_ERROR_OBSERVER
} RunErrorKind;
typedef struct {
    size_t line, column; const char *message; RunErrorKind kind;
    int has_counterexample; size_t counterexample_state;
    int has_evaluation_state, evaluation_is_verification;
    size_t evaluation_state;
    char *actual_run; size_t actual_run_length; int has_actual_run; /* Owned on failure. */
} RunError;

typedef enum { RUN_START, RUN_STEP, RUN_END, RUN_ASSERTION, RUN_COMPLETE, RUN_VERIFICATION } RunEventKind;
typedef enum { ASSERTION_PASSED, ASSERTION_FALSE, ASSERTION_EVALUATION_ERROR } RunAssertionStatus;
typedef struct {
    RunEventKind kind;
    size_t step, length, from, to, transition, line, column;
    char input;
    int has_run;
    RunAssertionStatus assertion_status;
    const AstNode *statement; /* Borrowed during assertion/verification event. */
    AstKind verification_kind;
    size_t verification_state, verified_count;
} RunEvent;
/* Observer borrows the event during the call and returns zero on failure. */
typedef int (*RunObserver)(void *context, const RunEvent *event);

/* Borrows all inputs. On failure frees partial output. Caller frees a
 * successful result with run_free. On failure call run_error_free.
 * No run means an empty input sequence. */
int run_evaluate(const AstNode *tree, const SemanticProgram *program,
                 const Fsm *fsm, RunResult *result, RunError *error);
int run_evaluate_observed(const AstNode *tree, const SemanticProgram *program,
                          const Fsm *fsm, RunResult *result, RunError *error,
                          RunObserver observer, void *context);
void run_free(RunResult *result);
void run_error_free(RunError *error);

#endif
