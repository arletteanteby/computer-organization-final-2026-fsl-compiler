#include "trace.h"
#include "verification.h"
#include <stdlib.h>
#include <string.h>

static int token_text(FILE *file, const char *source, Token token)
{
    return fwrite(source + token.offset, 1, token.length, file) == token.length;
}

/* Descriptions are borrowed slices and may contain terminal control bytes. */
static int description(FILE *file, const char *source, Token token)
{
    size_t i;
    for (i = 0; i < token.length; i++) {
        unsigned char c = (unsigned char)source[token.offset + i];
        if (c < 32 || c >= 127) {
            if (fprintf(file, "\\x%02X", (unsigned)c) < 0) return 0;
        } else if (fputc(c, file) == EOF) return 0;
    }
    return 1;
}

static int all_values(Trace *trace, size_t state)
{
    size_t i; const SemanticProgram *p = trace->program;
    const int64_t *values = trace->fsm->states.states[state].values;
    if (!p->count) return fputs("  (no visible registers)\n", trace->file) != EOF;
    for (i = 0; i < p->count; i++) {
        if (fputs("  ", trace->file) == EOF || !token_text(trace->file, p->source, p->registers[i].name) ||
            fputs(" = ", trace->file) == EOF || !output_write_value(trace->file, p, i, values[i]) ||
            fputc('\n', trace->file) == EOF) return 0;
    }
    return 1;
}

static int step(Trace *trace, const RunEvent *event)
{
    const SemanticProgram *p = trace->program; FILE *out = trace->file;
    const int64_t *before = trace->fsm->states.states[event->from].values;
    const int64_t *after = trace->fsm->states.states[event->to].values;
    Token annotation = p->inputs.descriptions[(size_t)(event->input - 'a')];
    size_t i; int changes = 0, hidden = 0;
    if (fprintf(out, "\nStep %zu | '%c'", event->step, event->input) < 0) return 0;
    if (annotation.length && (fputs(" (", out) == EOF || !description(out, p->source, annotation) || fputc(')', out) == EOF)) return 0;
    if (fprintf(out, " | State %zu -> %zu\n", event->from, event->to) < 0) return 0;
    for (i = 0; i < p->count; i++) if (before[i] != after[i]) {
        changes = 1;
        if (fputs("  ", out) == EOF || !token_text(out, p->source, p->registers[i].name) ||
            fputs(": ", out) == EOF || !output_write_value(out, p, i, before[i]) ||
            fputs(" -> ", out) == EOF || !output_write_value(out, p, i, after[i]) || fputc('\n', out) == EOF) return 0;
    }
    if (!changes) {
        if (fputs(event->from == event->to ? "  Self-loop; no net register changes\n" : "  No net visible register changes\n", out) == EOF) return 0;
    }
    for (i = 0; i < p->count; i++) if (p->registers[i].readonly) {
        size_t slot = p->count + p->registers[i].matcher_index;
        if (before[slot] != after[slot]) {
            if (fputs(hidden ? ", " : "  Hidden matcher progress changed: ", out) == EOF ||
                !token_text(out, p->source, p->registers[i].name)) return 0;
            hidden = 1;
        }
    }
    return !hidden || fputc('\n', out) != EOF;
}

void trace_init(Trace *trace, FILE *file, const AstNode *tree,
                const SemanticProgram *program, const Fsm *fsm)
{
    memset(trace, 0, sizeof(*trace));
    trace->file = file; trace->tree = tree; trace->program = program; trace->fsm = fsm;
}

int trace_observe(void *context, const RunEvent *event)
{
    Trace *trace = context; FILE *out = trace->file;
    switch (event->kind) {
    case RUN_START:
        trace->has_run = event->has_run;
        if (fputs("Execution trace: ", out) == EOF ||
            !token_text(out, trace->program->source, trace->tree->first_child->as.text) || fputc('\n', out) == EOF) return 0;
        if (!event->has_run) return fputs("No run provided.\n", out) != EOF;
        return fprintf(out, "Inputs: %zu\n\nInitial state: 0\n", event->length) >= 0 && all_values(trace, 0);
    case RUN_STEP: return trace->source_trace ? source_trace_step(trace->source_trace, event) : step(trace, event);
    case RUN_END:
        if (!trace->has_run) return 1;
        return fprintf(out, "\nFinal state: %zu\n", event->to) >= 0 && all_values(trace, event->to);
    case RUN_ASSERTION:
        if (trace->source_trace && !source_trace_assertion(trace->source_trace, event)) return 0;
        if (event->assertion_status == ASSERTION_PASSED) { trace->assertions_passed++; return 1; }
        if (event->assertion_status == ASSERTION_EVALUATION_ERROR) {
            if (fputs("Assertion evaluation error\n", out) == EOF) return 0;
        } else if (fprintf(out, "Assertion failed at %zu:%zu\n", event->line, event->column) < 0) return 0;
        if (fprintf(out, "Assertions passed before failure: %zu\n", trace->assertions_passed) < 0) return 0;
        return fflush(out) == 0;
    case RUN_COMPLETE:
        if (trace->assertions_passed && fprintf(out, "Assertions passed: %zu\n", trace->assertions_passed) < 0) return 0;
        if (trace->verifications_passed && fprintf(out, "Verifications passed: %zu\n", trace->verifications_passed) < 0) return 0;
        return fflush(out) == 0;
    case RUN_VERIFICATION:
        if (event->assertion_status != ASSERTION_PASSED) {
            if (event->assertion_status == ASSERTION_EVALUATION_ERROR) {
                if (fputs("Verification evaluation error\n", out) == EOF) return 0;
            } else if (fprintf(out, "Verification failed at %zu:%zu\n", event->line, event->column) < 0) return 0;
            if (fprintf(out, "Verifications passed before failure: %zu\n", trace->verifications_passed) < 0) return 0;
            return fflush(out) == 0;
        }
        if (event->verification_kind == AST_VERIFY_ALWAYS) {
            if (fprintf(out, "ALWAYS: PASS\n  Configurations verified: %zu\n", event->verified_count) < 0) return 0;
            trace->verifications_passed++; return 1;
        }
        else {
            char *letters; size_t length; int ok;
            if (!verification_witness(trace->fsm, event->verification_state, &letters, &length)) {
                trace->witness_allocation_failed = 1; return 0;
            }
            ok = fputs("REACHABLE: PASS\n  Witness: \"", out) != EOF &&
                 (!length || fwrite(letters, 1, length, out) == length) &&
                 fprintf(out, "\"\n  State: %zu\n", event->verification_state) >= 0;
            free(letters); if (ok) trace->verifications_passed++; return ok;
        }
    }
    return 0;
}
