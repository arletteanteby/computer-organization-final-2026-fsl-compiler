#include "source_trace.h"
#include "output.h"
#include <inttypes.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static int indent(FILE *file, size_t depth)
{
    size_t i;
    if (fputs("    ", file) == EOF) return 0;
    for (i = 0; i < depth; i++) if (fputs("  ", file) == EOF) return 0;
    return 1;
}

/* Preserve multiline source while escaping terminal control bytes. */
static int text(SourceTrace *trace, size_t offset, size_t length, size_t depth)
{
    size_t i;
    if (offset > trace->source_length || length > trace->source_length - offset) return 0;
    for (i = 0; i < length; i++) {
        unsigned char c = (unsigned char)trace->program->source[offset + i];
        if (c == '\r' && i + 1 < length && trace->program->source[offset + i + 1] == '\n') continue;
        if (c == '\n') {
            if (fputc('\n', trace->file) == EOF || !indent(trace->file, depth)) return 0;
        } else if (c == '\t') {
            if (fputs("  ", trace->file) == EOF) return 0;
        } else if (c < 32 || c >= 127) {
            if (fprintf(trace->file, "\\x%02X", (unsigned)c) < 0) return 0;
        } else if (fputc(c, trace->file) == EOF) return 0;
    }
    return 1;
}

static int event_observer(void *context, const EvalEvent *event)
{
    SourceTrace *trace = context;
    const SemanticProgram *p = trace->program;
    FILE *out = trace->file;
    const Register *reg;
    if (event->kind == EVAL_MATCH) {
        reg = &p->registers[event->register_id];
        if (fputs("    ", out) == EOF || !text(trace, reg->name.offset, reg->name.length, 0) ||
            fputs(": ", out) == EOF || !output_write_value(out, p, event->register_id, event->before) ||
            fputs(" -> ", out) == EOF || !output_write_value(out, p, event->register_id, event->after)) return 0;
        if (event->hidden_changed && fputs(" (matcher progress changed)", out) == EOF) return 0;
        return fputc('\n', out) != EOF;
    }
    if (event->kind == EVAL_HANDLER) {
        if (!event->statement) return fprintf(out, "  No handler for '%c'\n", event->letter) >= 0;
        return fprintf(out, "  Line %zu | on %c\n", event->statement->as.location.line, event->letter) >= 0;
    }
    if (!indent(out, event->depth) || fprintf(out, "Line %zu | ", event->statement->as.location.line) < 0 ||
        !text(trace, event->statement->source_offset, event->statement->source_length, event->depth) || fputc('\n', out) == EOF) return 0;
    if (event->kind == EVAL_CONDITION) {
        if (!indent(out, event->depth) || fprintf(out, "  Result: %s\n", event->after ? "true" : "false") < 0 ||
            !indent(out, event->depth) || fprintf(out, "  Branch: %s\n", event->branch == 1 ? "then" : event->branch == 0 ? "else" : "none") < 0) return 0;
        return 1;
    }
    reg = &p->registers[event->register_id];
    if (!indent(out, event->depth) || fputs("  ", out) == EOF ||
        !text(trace, reg->name.offset, reg->name.length, event->depth) || fputs(": ", out) == EOF ||
        !output_write_value(out, p, event->register_id, event->before) || fputs(" -> ", out) == EOF ||
        !output_write_value(out, p, event->register_id, event->after) || fputc('\n', out) == EOF) return 0;
    if (reg->type == VALUE_INTEGER && (event->raw < reg->low || event->raw > reg->high))
        return indent(out, event->depth) && fprintf(out, "  Wrapped within range %" PRId64 "..%" PRId64 "\n", reg->low, reg->high) >= 0;
    return 1;
}

int source_trace_init(SourceTrace *trace, FILE *file, const SemanticProgram *program,
                      const Fsm *fsm, size_t source_length)
{
    size_t count = fsm->states.value_count;
    memset(trace, 0, sizeof(*trace));
    trace->file = file; trace->program = program; trace->fsm = fsm; trace->source_length = source_length;
#ifdef FSL_OUTPUT_TESTING
    if (getenv("FSL_TEST_FAIL_SOURCE_TRACE_ALLOC")) { trace->error = SOURCE_TRACE_MEMORY; return 0; }
#endif
    if (count) {
        if (count > SIZE_MAX / sizeof(*trace->updated)) { trace->error = SOURCE_TRACE_MEMORY; return 0; }
        trace->updated = malloc(count * sizeof(*trace->updated));
        trace->next = malloc(count * sizeof(*trace->next));
        if (!trace->updated || !trace->next) { source_trace_free(trace); trace->error = SOURCE_TRACE_MEMORY; return 0; }
    }
    return 1;
}

void source_trace_free(SourceTrace *trace)
{
    free(trace->updated);
    free(trace->next);
    trace->updated = NULL;
    trace->next = NULL;
}

int source_trace_step(SourceTrace *trace, const RunEvent *event)
{
    const SemanticProgram *p = trace->program;
    const int64_t *before = trace->fsm->states.states[event->from].values;
    const int64_t *after = trace->fsm->states.states[event->to].values;
    Token annotation = p->inputs.descriptions[(size_t)(event->input - 'a')];
    size_t i; int observer_failed = 0, result;
    FILE *out = trace->file;
    if (fprintf(out, "\nStep %zu | '%c'", event->step, event->input) < 0 ||
        (annotation.length && (fputs(" (", out) == EOF || !text(trace, annotation.offset, annotation.length, 0) || fputc(')', out) == EOF)) ||
        fprintf(out, " | State %zu -> %zu\n  Match updates:\n", event->from, event->to) < 0 ||
        (!p->matcher_count && fputs("    (none)\n", out) == EOF)) observer_failed = 1;
    result = fsm_evaluate_transition(p, before, event->input, trace->updated, trace->next,
                                     &trace->evaluation_error, event_observer, trace, &observer_failed);
    if (!result) { trace->error = SOURCE_TRACE_EVALUATION; return 0; }
    if (result < 0) { trace->error = SOURCE_TRACE_MISMATCH; return 0; }
    for (i = 0; i < trace->fsm->states.value_count; i++)
        if (trace->next[i] != after[i]) { trace->error = SOURCE_TRACE_MISMATCH; return 0; }
    if (!observer_failed && fprintf(out, "  Transition: State %zu -> State %zu%s\n", event->from, event->to,
                                    event->from == event->to ? " (self-loop)" : "") < 0) observer_failed = 1;
    if (observer_failed) { trace->error = SOURCE_TRACE_OUTPUT; return 0; }
    return 1;
}

int source_trace_assertion(SourceTrace *trace, const RunEvent *event)
{
    const AstNode *node = event->statement;
    const char *result = event->assertion_status == ASSERTION_PASSED ? "true" :
                         event->assertion_status == ASSERTION_FALSE ? "false" : "evaluation error";
    if (!node) return 0;
    return fprintf(trace->file, "Assertion line %zu | ", node->as.location.line) >= 0 &&
           text(trace, node->source_offset, node->source_length, 0) &&
           fprintf(trace->file, "\n  Result: %s\n", result) >= 0;
}
