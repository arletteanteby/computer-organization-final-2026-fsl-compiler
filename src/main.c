#include "parser.h"
#include "output.h"
#include "trace.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    InputAnnotations inputs;
    FsmError fsm_error; RunError run_error; OutputError output_error;
    AstNode *tree; SemanticProgram program; Fsm fsm; RunResult run;
    Trace tracing;
    int status = 1, minimize = 0, pretty = 0, trace = 0, options_done = 0, i;
    const char *path = NULL;
    for (i = 1; i < argc; i++) {
        if (!options_done && strcmp(argv[i], "--") == 0) {
            options_done = 1;
        } else if (!options_done && strcmp(argv[i], "--minimize") == 0) {
            if (minimize) { fprintf(stderr, "duplicate option: --minimize\n"); goto usage; }
            minimize = 1;
        } else if (!options_done && strcmp(argv[i], "--pretty") == 0) {
            if (pretty) { fprintf(stderr, "duplicate option: --pretty\n"); goto usage; }
            pretty = 1;
        } else if (!options_done && strcmp(argv[i], "--trace") == 0) {
            if (trace) { fprintf(stderr, "duplicate option: --trace\n"); goto usage; }
            trace = 1;
        } else if (!options_done && argv[i][0] == '-') {
            fprintf(stderr, "unknown option: %s\n", argv[i]); goto usage;
        } else {
            if (path) { fprintf(stderr, "expected exactly one source file\n"); goto usage; }
            path = argv[i];
        }
    }
    if (!path) goto usage;
    file = fopen(path, "rb");
    if (!file) { perror(path); return 1; }
    source = load_source(file, &length);
    if (fclose(file) != 0 || !source) { fprintf(stderr, "%s: cannot read source\n", path); free(source); return 1; }
    if (!lex_source(source, length, &tokens, &lex)) {
        fprintf(stderr, "%s:%zu:%zu: %s\n", path, lex.line, lex.column, lex.message); goto source_done;
    }
    inputs = tokens.inputs;
    if (!parse_program(&tokens, &tree, &parse)) {
        fprintf(stderr, "%s:%zu:%zu: %s\n", path, parse.line, parse.column, parse.message); goto tokens_done;
    }
    token_list_free(&tokens);
    if (!semantic_analyze_with_options(tree, source, &program, &semantic, minimize)) {
        fprintf(stderr, "%s:%zu:%zu: %s\n", path, semantic.line, semantic.column, semantic.message); goto tree_done;
    }
    program.inputs = inputs;
    if (minimize) {
        size_t i;
        for (i = 0; i < program.count; i++) {
            const Register *reg = &program.registers[i];
            if (reg->readonly) {
                double percent = 100.0 * (double)(reg->original_matcher_count - reg->matcher.count) /
                                 (double)reg->original_matcher_count;
                fputs("regex DFA ", stderr);
                fwrite(source + reg->name.offset, 1, reg->name.length, stderr);
                fprintf(stderr, ": %zu -> %zu states (%.1f%% reduction)\n",
                        reg->original_matcher_count, reg->matcher.count, percent);
            }
        }
    }
    if (!fsm_generate(&program, tree, &fsm, &fsm_error)) {
        fprintf(stderr, "%s:%zu:%zu: %s\n", path, fsm_error.line, fsm_error.column, fsm_error.message); goto semantic_done;
    }
    if (minimize)
        fprintf(stderr, "combined FSM: %zu states, %zu transitions\n", fsm.states.count, fsm.transition_count);
    if (trace) trace_init(&tracing, stderr, tree, &program, &fsm);
    if (!run_evaluate_observed(tree, &program, &fsm, &run, &run_error,
                               trace ? trace_observe : NULL, trace ? &tracing : NULL)) {
        if (trace && run_error.kind == RUN_ERROR_OBSERVER)
            run_error.message = "cannot write execution trace";
        fprintf(stderr, "%s:%zu:%zu: %s\n", path, run_error.line, run_error.column, run_error.message); goto fsm_done;
    }
    if (!output_publish(path, length, tree, &program, &fsm, &run, pretty, &output_error))
        fprintf(stderr, "%s: %s\n", path, output_error.message);
    else {
        if (output_error.message[0]) fprintf(stderr, "%s: warning: %s\n", path, output_error.message);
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
usage:
    fprintf(stderr, "usage: %s [--minimize] [--pretty] [--trace] [--] source.fsl\n", argv[0]);
    return 1;
}
