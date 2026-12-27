#ifndef FSL_EVALUATOR_H
#define FSL_EVALUATOR_H

#include "semantic.h"

typedef struct { size_t line, column; const char *message; } EvalError;

/* The expression must have passed semantic validation. Values may be NULL
 * only for expressions that contain no register references. */
int evaluate_expression(const AstNode *expression, const char *source,
                        const int64_t *values, int64_t *result, EvalError *error);

/* Copies input into output, then executes the selected handler. Arrays must
 * each hold program->count elements and must not overlap. Match values in
 * input must already have been updated for the current letter. On error, output
 * may be partially changed; input is never changed. */
int evaluate_handler(const SemanticProgram *program, const int64_t *input,
                     char letter, int64_t *output, EvalError *error);

#endif
