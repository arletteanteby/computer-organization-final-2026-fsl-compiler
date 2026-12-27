#ifndef FSL_RUN_H
#define FSL_RUN_H

#include "fsm.h"

typedef struct {
    char *inputs; /* Owned; may be NULL when length is zero. */
    size_t length, final_state;
} RunResult;

typedef struct { size_t line, column; const char *message; } RunError;

/* Borrows all inputs. On failure frees partial output. Caller frees a
 * successful result with run_free. No run means an empty input sequence. */
int run_evaluate(const AstNode *tree, const SemanticProgram *program,
                 const Fsm *fsm, RunResult *result, RunError *error);
void run_free(RunResult *result);

#endif
