#include "parser.h"
#include "output.h"
#include "trace.h"
#include "verification.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { Trace *trace; ExecutionStats *stats; int trace_failed; } Observers;

/* Both consumers observe the same simulation event without retaining it. */
static int observe_run(void *context, const RunEvent *event)
{
    Observers *observers = context;
    if (observers->stats && !execution_stats_observe(observers->stats, event)) return 0;
    if (observers->trace && !trace_observe(observers->trace, event)) {
        observers->trace_failed = 1; return 0;
    }
    return 1;
}

static void report_counterexample(const SemanticProgram *program, const Fsm *fsm, size_t state)
{
    char *letters; size_t length, i;
    const int64_t *values = fsm->states.states[state].values;
    if (!verification_witness(fsm, state, &letters, &length)) {
        fputs("  Counterexample unavailable: unable to construct witness\n", stderr); return;
    }
    fputs("  Counterexample input: \"", stderr);
    if (length) fwrite(letters, 1, length, stderr);
    fprintf(stderr, "\"\n  State: %zu\n", state);
    for (i = 0; i < program->count; i++) {
        Token name = program->registers[i].name;
        fputs("  ", stderr); fwrite(program->source + name.offset, 1, name.length, stderr);
        fputs(" = ", stderr); (void)output_write_value(stderr, program, i, values[i]); fputc('\n', stderr);
    }
    free(letters);
}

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
    ExecutionStats execution;
    Observers observers = {0};
    int status = 1, minimize = 0, pretty = 0, trace = 0, highlight = 0, options_done = 0, i;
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
        } else if (!options_done && strcmp(argv[i], "--highlight") == 0) {
            if (highlight) { fprintf(stderr, "duplicate option: --highlight\n"); goto usage; }
            highlight = 1;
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
    if (trace) { trace_init(&tracing, stderr, tree, &program, &fsm); observers.trace = &tracing; }
    if (highlight) { execution_stats_init(&execution); observers.stats = &execution; }
    if (!run_evaluate_observed(tree, &program, &fsm, &run, &run_error,
                               trace || highlight ? observe_run : NULL,
                               trace || highlight ? &observers : NULL)) {
        if (run_error.kind == RUN_ERROR_OBSERVER) {
            if (observers.trace_failed && tracing.witness_allocation_failed) {
                run_error.kind = RUN_ERROR_MEMORY; run_error.message = "out of memory while building verification witness";
            } else run_error.message = observers.trace_failed ? "cannot write execution trace" : "cannot collect execution statistics";
        }
        fprintf(stderr, "%s:%zu:%zu: %s\n", path, run_error.line, run_error.column, run_error.message);
        if (run_error.has_counterexample) report_counterexample(&program, &fsm, run_error.counterexample_state);
        goto fsm_done;
    }
    if (!output_publish(path, length, tree, &program, &fsm, &run, pretty,
                        highlight ? &execution : NULL, &output_error))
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
    fprintf(stderr, "usage: %s [--minimize] [--pretty] [--trace] [--highlight] [--] source.fsl\n", argv[0]);
    return 1;
}
