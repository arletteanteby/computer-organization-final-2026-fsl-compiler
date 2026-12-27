#ifndef FSL_OUTPUT_H
#define FSL_OUTPUT_H

#include "run.h"

typedef struct { char message[1024]; } OutputError;

/* After all compilation checks succeed, stage and publish the four outputs.
 * The caller retains ownership of all inputs. On failed publication, attempts
 * to restore prior outputs; recovery files are retained if restoration fails. */
int output_publish(const char *source_path, size_t source_length, const AstNode *tree,
                   const SemanticProgram *program, const Fsm *fsm,
                   const RunResult *run, OutputError *error);

#endif
