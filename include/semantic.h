#ifndef FSL_SEMANTIC_H
#define FSL_SEMANTIC_H

#include <stdint.h>
#include "ast.h"
#include "regex.h"

typedef enum { VALUE_INTEGER = 1, VALUE_BOOLEAN = 2, VALUE_ENUM = 3 } ValueType;

typedef struct {
    Token name;
    ValueType type;
    int readonly;
    int64_t low, high, initial;
    Token *enum_members; /* Owned array; token text belongs to the source. */
    size_t enum_count;
    Regex matcher; /* Owned DFA for read-only match registers. */
    size_t matcher_index;
    size_t original_matcher_count; /* DFA size before optional minimization. */
} Register;

typedef struct {
    Register *registers;
    size_t count;
    const char *source; /* Borrowed; kept alive with the AST. */
    InputAnnotations inputs; /* Source slices copied from lexer; source is borrowed. */
    const AstNode *handlers[26]; /* Borrowed from the AST. */
    size_t matcher_count;
} SemanticProgram;

typedef struct {
    size_t line, column;
    const char *message; /* Static text. */
    DiagnosticCategory category;
} SemanticError;

/* Borrows source and tree; tree nodes receive types and numeric IDs.
 * Caller frees a successful result with semantic_free. Failure frees partial
 * storage; diagnostics and any AST annotations remain available. */
int semantic_analyze(AstNode *tree, const char *source,
                     SemanticProgram *program, SemanticError *error);
/* As above, optionally minimize each matcher after compilation. */
int semantic_analyze_with_options(AstNode *tree, const char *source,
                                  SemanticProgram *program, SemanticError *error,
                                  int minimize);
void semantic_free(SemanticProgram *program);

#endif
