#include "parser.h"
#include "output.h"
#include "trace.h"
#include "verification.h"
#include <stdio.h>
#include <errno.h>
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

static void report_values(const SemanticProgram *program, const int64_t *values)
{
    size_t i;
    if (!values) return;
    for (i = 0; i < program->count; i++) {
        Token name = program->registers[i].name;
        fputs("  ", stderr); fwrite(program->source + name.offset, 1, name.length, stderr);
        fputs(" = ", stderr); (void)output_write_value(stderr, program, i, values[i]); fputc('\n', stderr);
    }
}

static void report_path(const char *label, const char *letters, size_t length)
{
    fprintf(stderr, "  %s: \"", label);
    if (length) fwrite(letters, 1, length, stderr);
    fputs("\"\n", stderr);
}

enum { ACTUAL_RUN_DISPLAY_LIMIT = 64 };

/* Borrow the expanded run; keep complete shortest witnesses on report_path. */
static void report_actual_run(const char *letters, size_t length)
{
    const size_t half = ACTUAL_RUN_DISPLAY_LIMIT / 2;
    if (length <= ACTUAL_RUN_DISPLAY_LIMIT) {
        report_path("Actual run", letters, length);
        return;
    }
    fputs("  Actual run: \"", stderr);
    fwrite(letters, 1, half, stderr);
    fputs("...", stderr);
    fwrite(letters + (length - half), 1, half, stderr);
    fprintf(stderr, "\"\n  Total inputs: %zu\n", length);
}

static char *load_source(FILE *file, size_t *length, DiagnosticCategory *category)
{
    char *buffer = NULL;
    size_t capacity = 0;
    int c;
    *length = 0; *category = DIAG_MEMORY;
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
    if (ferror(file)) { *category = DIAG_FILE; free(buffer); return NULL; }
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
    SourceTrace source_tracing;
    ExecutionStats execution;
    Observers observers = {0};
    int status = 1, minimize = 0, pretty = 0, trace = 0, trace_source = 0, highlight = 0, options_done = 0, i;
    const char *path = NULL;
    DiagnosticCategory load_category;
    int close_error;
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
        } else if (!options_done && strcmp(argv[i], "--trace-source") == 0) {
            if (trace_source) { fprintf(stderr, "duplicate option: --trace-source\n"); goto usage; }
            trace_source = 1;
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
    if (!file) { diagnostic_render(stderr, path, NULL, 0, 0, 0, DIAG_FILE, strerror(errno)); return 1; }
    source = load_source(file, &length, &load_category);
    close_error = fclose(file) != 0;
    if (close_error) load_category = DIAG_FILE;
    if (close_error || !source) {
        diagnostic_render(stderr, path, NULL, 0, 0, 0, load_category,
                          load_category == DIAG_MEMORY ? "out of memory while reading source" : "cannot read source");
        free(source); return 1;
    }
    if (!lex_source(source, length, &tokens, &lex)) {
        diagnostic_render(stderr, path, source, length, lex.line, lex.column, lex.category, lex.message); goto source_done;
    }
    inputs = tokens.inputs;
    if (!parse_program(&tokens, &tree, &parse)) {
        diagnostic_render(stderr, path, source, length, parse.line, parse.column, parse.category, parse.message); goto tokens_done;
    }
    token_list_free(&tokens);
    if (!semantic_analyze_with_options(tree, source, &program, &semantic, minimize)) {
        diagnostic_render(stderr, path, source, length, semantic.line, semantic.column, semantic.category, semantic.message); goto tree_done;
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
        diagnostic_render(stderr, path, source, length, fsm_error.line, fsm_error.column, fsm_error.category, fsm_error.message);
        if (fsm_error.limit_exceeded) {
            fprintf(stderr, "  Alphabet size: %zu\n  Reachable states discovered: %zu\n",
                    fsm_error.alphabet_size, fsm_error.discovered_states);
            if (fsm_error.minimum_available)
                fprintf(stderr, "  Minimum transitions for discovered states: %zu\n", fsm_error.minimum_transitions);
            fprintf(stderr, "  Configured transition limit: %zu\n", fsm_error.configured_limit);
        }
        if (fsm_error.category == DIAG_EVALUATION) {
            if (fsm_error.has_witness) report_path("Shortest failing input", fsm_error.witness, fsm_error.witness_length);
            fprintf(stderr, "  Failing handler: %c\n", fsm_error.handler);
            report_values(&program, fsm_error.values);
        }
        fsm_error_free(&fsm_error); goto semantic_done;
    }
    if (minimize)
        fprintf(stderr, "combined FSM: %zu states, %zu transitions\n", fsm.states.count, fsm.transition_count);
    if (trace_source && !source_trace_init(&source_tracing, stderr, &program, &fsm, length)) {
        diagnostic_render(stderr, path, source, length, 0, 0, DIAG_MEMORY, "out of memory preparing source trace");
        goto fsm_done;
    }
    if (trace || trace_source) {
        trace_init(&tracing, stderr, tree, &program, &fsm); observers.trace = &tracing;
        if (trace_source) tracing.source_trace = &source_tracing;
    }
    if (highlight) { execution_stats_init(&execution); observers.stats = &execution; }
    if (!run_evaluate_observed(tree, &program, &fsm, &run, &run_error,
                               trace || trace_source || highlight ? observe_run : NULL,
                               trace || trace_source || highlight ? &observers : NULL)) {
        if (run_error.kind == RUN_ERROR_OBSERVER) {
            if (trace_source && source_tracing.error == SOURCE_TRACE_EVALUATION) {
                run_error.kind = RUN_ERROR_EVALUATION;
                run_error.line = source_tracing.evaluation_error.line;
                run_error.column = source_tracing.evaluation_error.column;
                run_error.message = source_tracing.evaluation_error.message;
            } else if (trace_source && source_tracing.error == SOURCE_TRACE_MISMATCH) {
                run_error.kind = RUN_ERROR_INPUT; run_error.message = "internal error: source trace replay differs from FSM transition";
            } else if (observers.trace_failed && tracing.witness_allocation_failed) {
                run_error.kind = RUN_ERROR_MEMORY; run_error.message = "out of memory while building verification witness";
            } else run_error.message = observers.trace_failed ? "cannot write execution trace" : "cannot collect execution statistics";
        }
        {
            DiagnosticCategory category = run_error.kind == RUN_ERROR_MEMORY ? DIAG_MEMORY :
                run_error.kind == RUN_ERROR_EVALUATION ? DIAG_EVALUATION :
                run_error.kind == RUN_ERROR_ASSERTION ? DIAG_ASSERTION :
                run_error.kind == RUN_ERROR_VERIFICATION ? DIAG_VERIFICATION : DIAG_RUN;
            diagnostic_render(stderr, path, source, length, run_error.line, run_error.column, category, run_error.message);
        }
        if (run_error.has_counterexample) report_counterexample(&program, &fsm, run_error.counterexample_state);
        if (run_error.has_actual_run) report_actual_run(run_error.actual_run, run_error.actual_run_length);
        if (run_error.has_evaluation_state) {
            if (run_error.evaluation_is_verification) {
                char *letters; size_t n;
                if (state_store_witness(&fsm.states, run_error.evaluation_state, 0, &letters, &n)) {
                    report_path("Shortest path to failing configuration", letters, n); free(letters);
                }
            }
            report_values(&program, fsm.states.states[run_error.evaluation_state].values);
        }
        run_error_free(&run_error);
        goto fsm_done;
    }
    if (!output_publish(path, length, tree, &program, &fsm, &run, pretty,
                        highlight ? &execution : NULL, &output_error))
        diagnostic_render(stderr, path, NULL, 0, 0, 0, output_error.category, output_error.message);
    else {
        if (output_error.message[0]) fprintf(stderr, "%s: warning: %s\n", path, output_error.message);
        status = 0;
    }
    run_free(&run);
fsm_done:
    if (trace_source) source_trace_free(&source_tracing);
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
    fprintf(stderr, "usage: %s [--minimize] [--pretty] [--trace] [--trace-source] [--highlight] [--] source.fsl\n", argv[0]);
    return 1;
}
