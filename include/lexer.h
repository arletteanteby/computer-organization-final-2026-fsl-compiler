#ifndef FSL_LEXER_H
#define FSL_LEXER_H

#include <stddef.h>
#include "diagnostics.h"

typedef enum {
    TOK_EOF, TOK_NEWLINE, TOK_IDENTIFIER, TOK_NUMBER, TOK_STRING, TOK_PATTERN,
    TOK_MACHINE, TOK_REG, TOK_BOOL, TOK_MATCH, TOK_ON, TOK_IF, TOK_ELSE,
    TOK_RUN, TOK_REPEAT, TOK_ASSERT, TOK_FINAL, TOK_TRUE, TOK_FALSE,
    TOK_COLON, TOK_RANGE, TOK_ASSIGN, TOK_LBRACE, TOK_RBRACE, TOK_LPAREN,
    TOK_RPAREN, TOK_SEMICOLON, TOK_PLUS, TOK_MINUS, TOK_EQUAL, TOK_NOT_EQUAL,
    TOK_LESS, TOK_LESS_EQUAL, TOK_GREATER, TOK_GREATER_EQUAL, TOK_AND, TOK_OR,
    TOK_NOT, TOK_CONST, TOK_PLUS_ASSIGN, TOK_MINUS_ASSIGN, TOK_INCREMENT, TOK_DECREMENT,
    TOK_STAR, TOK_SLASH, TOK_PERCENT, TOK_STAR_ASSIGN, TOK_SLASH_ASSIGN, TOK_PERCENT_ASSIGN,
    TOK_COMMA
} TokenKind;

/* Offsets and lengths refer to the caller's source; quotes and slashes are included. */
typedef struct {
    TokenKind kind;
    size_t offset, length, line, column;
} Token;

/* Borrowed source slices, in first-valid annotation order. A zero length
 * denotes an absent description; no description strings are allocated. */
typedef struct {
    Token descriptions[26];
    unsigned char order[26];
    size_t count;
} InputAnnotations;

typedef struct {
    Token *items;
    size_t count, capacity;
    InputAnnotations inputs;
    const char *source; /* Borrowed for contextual parsing. */
} TokenList;

typedef struct {
    size_t offset, line, column;
    const char *message; /* Static text; no allocation to free. */
    DiagnosticCategory category;
} LexError;

/* Source is borrowed and need not be NUL-terminated. On failure, the partial
 * token array is freed and error describes the first failure. On success,
 * call token_list_free; keep source alive while using token offsets. */
int lex_source(const char *source, size_t length, TokenList *tokens, LexError *error);
void token_list_free(TokenList *tokens);

#endif
