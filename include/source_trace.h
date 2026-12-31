#ifndef FSL_SOURCE_TRACE_H
#define FSL_SOURCE_TRACE_H
#include "run.h"
#include "evaluator.h"
#include <stdio.h>

typedef enum { SOURCE_TRACE_OK, SOURCE_TRACE_MEMORY, SOURCE_TRACE_OUTPUT,
               SOURCE_TRACE_EVALUATION, SOURCE_TRACE_MISMATCH } SourceTraceError;
typedef struct {
    FILE *file; /* All program data and the file are borrowed. */
    const SemanticProgram *program;
    const Fsm *fsm;
    size_t source_length;
    int64_t *updated, *next; /* Owned reusable work arrays. */
    SourceTraceError error;
    EvalError evaluation_error;
} SourceTrace;

int source_trace_init(SourceTrace *trace, FILE *file, const SemanticProgram *program,
                      const Fsm *fsm, size_t source_length);
void source_trace_free(SourceTrace *trace);
int source_trace_step(SourceTrace *trace, const RunEvent *event);
int source_trace_assertion(SourceTrace *trace, const RunEvent *event);
#endif
