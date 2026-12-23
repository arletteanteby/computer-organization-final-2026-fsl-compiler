#include "parser.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/* The caller owns the returned source buffer. */
static char *read_source(FILE *file, size_t *length)
{
    char *buffer = NULL;
    size_t capacity = 0;
    int c;
    *length = 0;
    while ((c = fgetc(file)) != EOF) {
        if (*length == capacity) {
            size_t next;
            char *grown;
            if (capacity > SIZE_MAX / 2) { free(buffer); return NULL; }
            next = capacity ? capacity * 2 : 1024;
            grown = realloc(buffer, next);
            if (!grown) { free(buffer); return NULL; }
            buffer = grown; capacity = next;
        }
        buffer[(*length)++] = (char)c;
    }
    if (ferror(file)) { free(buffer); return NULL; }
    if (!buffer) buffer = malloc(1);
    return buffer;
}

int main(int argc, char **argv)
{
    FILE *file;
    char *source;
    size_t length;
    TokenList tokens;
    LexError lex_error;
    ParseError parse_error;
    AstNode *root;
    int ok;
    if (argc != 2) { fprintf(stderr, "usage: %s source.fsl\n", argv[0]); return 1; }
    file = fopen(argv[1], "rb");
    if (!file) { perror(argv[1]); return 1; }
    source = read_source(file, &length);
    if (fclose(file) != 0 || !source) { fprintf(stderr, "%s: cannot read source\n", argv[1]); free(source); return 1; }
    if (!lex_source(source, length, &tokens, &lex_error)) {
        fprintf(stderr, "%s:%zu:%zu: %s\n", argv[1], lex_error.line, lex_error.column, lex_error.message);
        free(source); return 1;
    }
    ok = parse_program(&tokens, &root, &parse_error);
    token_list_free(&tokens);
    if (!ok) {
        fprintf(stderr, "%s:%zu:%zu: %s\n", argv[1], parse_error.line, parse_error.column, parse_error.message);
        free(source); return 1;
    }
    ok = ast_print(stdout, root, source);
    if (!ok) fprintf(stderr, "cannot print syntax tree\n");
    ast_free(root); free(source);
    return ok ? 0 : 1;
}
