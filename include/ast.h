#ifndef FSL_AST_H
#define FSL_AST_H

#include <stdio.h>
#include <stdint.h>
#include "lexer.h"

typedef enum {
    AST_PROGRAM, AST_REGISTER, AST_MATCH, AST_HANDLER, AST_RUN, AST_ASSERT,
    AST_BLOCK, AST_ELSE, AST_ASSIGN, AST_IF, AST_REPEAT, AST_STRING,
    AST_NAME, AST_NUMBER, AST_BOOLEAN, AST_PATTERN, AST_UNARY, AST_BINARY,
    AST_CONST_DECL, AST_CONST_VALUE, AST_INTEGER_VALUE, AST_ENUM_DOMAIN, AST_ENUM_VALUE,
    AST_VERIFY_REACHABLE, AST_VERIFY_ALWAYS
} AstKind;

/* A node owns its children; sibling links are owned by their parent.
 * Tokens contain source offsets, so the source must outlive the tree. */
typedef struct AstNode AstNode;
struct AstNode {
    AstKind kind;
    /* Set by semantic validation for expressions and resolved names. */
    int value_type;
    size_t register_id;
    size_t enum_domain; /* Register ID identifying an enum type. */
    int64_t constant_value; /* Value substituted for a constant or generated literal. */
    size_t source_offset, source_length; /* Original statement/header slice, borrowed from source. */
    Token update_operator; /* Original assignment operator until normalized. */
    union {
        Token location; /* Constructs whose text is represented by children. */
        Token text;     /* Names, literals, strings, and patterns. */
        Token op;       /* Unary or binary operator. */
        struct { Token location; int is_boolean, is_enum; } reg;
    } as;
    AstNode *first_child, *last_child, *next_sibling;
    AstNode *allocation_next; /* Used only to clean up a failed parse. */
};

void ast_free(AstNode *node);
int ast_print(FILE *out, const AstNode *node, const char *source);

#endif
