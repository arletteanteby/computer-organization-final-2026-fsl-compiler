#include "parser.h"
#include "output.h"
#include <stdio.h>
#include <stdlib.h>

static char *load_source(FILE *file, size_t *length)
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
    FILE *file; char *source; size_t length;
    TokenList tokens; LexError lex; ParseError parse; SemanticError semantic;
    FsmError fsm_error; RunError run_error; OutputError output_error;
    AstNode *tree; SemanticProgram program; Fsm fsm; RunResult run;
    int status = 1;
    if (argc != 2) { fprintf(stderr, "usage: %s source.fsl\n", argv[0]); return 1; }
    file = fopen(argv[1], "rb");
    if (!file) { perror(argv[1]); return 1; }
    source = load_source(file, &length);
    if (fclose(file) != 0 || !source) { fprintf(stderr, "%s: cannot read source\n", argv[1]); free(source); return 1; }
    if (!lex_source(source, length, &tokens, &lex)) {
        fprintf(stderr, "%s:%zu:%zu: %s\n", argv[1], lex.line, lex.column, lex.message); goto source_done;
    }
    if (!parse_program(&tokens, &tree, &parse)) {
        fprintf(stderr, "%s:%zu:%zu: %s\n", argv[1], parse.line, parse.column, parse.message); goto tokens_done;
    }
    token_list_free(&tokens);
    if (!semantic_analyze(tree, source, &program, &semantic)) {
        fprintf(stderr, "%s:%zu:%zu: %s\n", argv[1], semantic.line, semantic.column, semantic.message); goto tree_done;
    }
    if (!fsm_generate(&program, tree, &fsm, &fsm_error)) {
        fprintf(stderr, "%s:%zu:%zu: %s\n", argv[1], fsm_error.line, fsm_error.column, fsm_error.message); goto semantic_done;
    }
    if (!run_evaluate(tree, &program, &fsm, &run, &run_error)) {
        fprintf(stderr, "%s:%zu:%zu: %s\n", argv[1], run_error.line, run_error.column, run_error.message); goto fsm_done;
    }
    if (!output_publish(argv[1], length, tree, &program, &fsm, &run, &output_error))
        fprintf(stderr, "%s: %s\n", argv[1], output_error.message);
    else {
        if (output_error.message[0]) fprintf(stderr, "%s: warning: %s\n", argv[1], output_error.message);
        status = 0;
    }
    run_free(&run);
fsm_done:
    fsm_free(&fsm);
semantic_done:
    semantic_free(&program);
tree_done:
    ast_free(tree);
    goto source_done;
tokens_done:
    token_list_free(&tokens);
source_done:
    free(source);
    return status;
}
