#ifndef FSL_OUTPUT_H
#define FSL_OUTPUT_H

#include "run.h"
#include "highlight.h"

typedef struct { char message[1024]; DiagnosticCategory category; } OutputError;

/* Write one visible register value using the map/DOT representation. */
int output_write_value(FILE *file, const SemanticProgram *program, size_t index, int64_t value);

/* After all compilation checks succeed, stage and publish the four required
 * outputs and any requested pretty and highlighted DOT files. The caller retains all
 * inputs. Failed publication attempts restoration; recovery files are retained
 * if restoration fails. */
int output_publish(const char *source_path, size_t source_length, const AstNode *tree,
                   const SemanticProgram *program, const Fsm *fsm,
                   const RunResult *run, int pretty, const ExecutionStats *highlight,
                   OutputError *error);

#endif
