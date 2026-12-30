#ifndef FSL_DIAGNOSTICS_H
#define FSL_DIAGNOSTICS_H
#include <stddef.h>
#include <stdio.h>
typedef enum {
    DIAG_LEXICAL, DIAG_SYNTAX, DIAG_SEMANTIC, DIAG_REGEX, DIAG_EVALUATION,
    DIAG_FSM, DIAG_RUN, DIAG_ASSERTION, DIAG_VERIFICATION, DIAG_MEMORY,
    DIAG_FILE, DIAG_OUTPUT
} DiagnosticCategory;
/* Source is borrowed and may be NULL; line and column are one-based byte positions. */
void diagnostic_render(FILE *out, const char *path, const char *source, size_t length,
                       size_t line, size_t column, DiagnosticCategory category, const char *message);
#endif
