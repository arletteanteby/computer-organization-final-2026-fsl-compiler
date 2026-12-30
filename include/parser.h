#ifndef FSL_PARSER_H
#define FSL_PARSER_H

#include "ast.h"

typedef struct {
    size_t offset, line, column;
    const char *message; /* Static text, not owned by the caller. */
    DiagnosticCategory category;
} ParseError;

/* On success the caller owns *root. On failure *root is NULL, all partial
 * nodes are freed, and error identifies the first problem. Tokens and their
 * source are borrowed; source must remain alive while the AST is used. */
int parse_program(const TokenList *tokens, AstNode **root, ParseError *error);

#endif
