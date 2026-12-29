#ifndef FSL_TRACE_H
#define FSL_TRACE_H

#include "output.h"

typedef struct {
    FILE *file; /* Borrowed, as are the program, tree and FSM. */
    const AstNode *tree;
    const SemanticProgram *program;
    const Fsm *fsm;
    size_t assertions_passed, verifications_passed;
    int has_run;
    int witness_allocation_failed;
} Trace;

/* Streams events without owning or retaining their data. */
void trace_init(Trace *trace, FILE *file, const AstNode *tree,
                const SemanticProgram *program, const Fsm *fsm);
int trace_observe(void *context, const RunEvent *event);

#endif
