#include "run.h"
#include "evaluator.h"
#include <stdlib.h>
#include <string.h>

static int repeat_count(const AstNode *number, const char *source, size_t *value)
{
    size_t i, result = 0;
    Token t = number->as.text;
    for (i = 0; i < t.length; i++) {
        unsigned digit = (unsigned)(source[t.offset + i] - '0');
        if (result > (SIZE_MAX - digit) / 10) return 0;
        result = result * 10 + digit;
    }
    *value = result;
    return 1;
}

static int measure(const AstNode *item, const char *source, size_t *length, RunError *error)
{
    const AstNode *child;
    size_t total = 0, part, count;
    if (item->kind == AST_STRING) { *length = item->as.text.length - 2; return 1; }
    child = item->first_child;
    if (item->kind == AST_REPEAT) {
        if (!repeat_count(child, source, &count)) {
            error->line = child->as.text.line; error->column = child->as.text.column;
            error->message = "repeat count is too large"; return 0;
        }
        child = child->next_sibling;
    } else count = 1;
    for (; child; child = child->next_sibling) {
        if (!measure(child, source, &part, error)) return 0;
        if (part > SIZE_MAX - total) goto overflow;
        total += part;
    }
    if (count && total > SIZE_MAX / count) goto overflow;
    *length = total * count;
    return 1;
overflow:
    error->line = item->as.location.line; error->column = item->as.location.column;
    error->message = "expanded run is too large"; return 0;
}

static void expand(const AstNode *item, const char *source, char *out, size_t *position)
{
    const AstNode *child;
    size_t count = 1, start, unit, i;
    if (item->kind == AST_STRING) {
        size_t n = item->as.text.length - 2;
        if (n) memcpy(out + *position, source + item->as.text.offset + 1, n);
        *position += n; return;
    }
    child = item->first_child;
    if (item->kind == AST_REPEAT) {
        (void)repeat_count(child, source, &count);
        child = child->next_sibling;
    }
    if (!count) return;
    start = *position;
    for (; child; child = child->next_sibling) expand(child, source, out, position);
    unit = *position - start;
    if (!unit) return;
    for (i = 1; i < count; i++) { memcpy(out + *position, out + start, unit); *position += unit; }
}

void run_free(RunResult *result)
{
    free(result->inputs);
    memset(result, 0, sizeof(*result));
}

int run_evaluate(const AstNode *tree, const SemanticProgram *program,
                 const Fsm *fsm, RunResult *result, RunError *error)
{
    const AstNode *item, *run = NULL;
    size_t position = 0, i, j;
    memset(result, 0, sizeof(*result));
    error->line = error->column = 1; error->message = NULL;
    for (item = tree->first_child->next_sibling; item; item = item->next_sibling)
        if (item->kind == AST_RUN) run = item;
    if (run) {
        if (!measure(run, program->source, &result->length, error)) goto fail;
        if (result->length) {
            result->inputs = malloc(result->length);
            if (!result->inputs) { error->message = "out of memory while expanding run"; goto fail; }
            expand(run, program->source, result->inputs, &position);
        }
    }
    for (i = 0; i < result->length; i++) {
        for (j = 0; j < fsm->transition_count; j++)
            if (fsm->transitions[j].from == result->final_state &&
                fsm->transitions[j].input == result->inputs[i]) break;
        if (j == fsm->transition_count) { error->message = "run input has no transition"; goto fail; }
        result->final_state = fsm->transitions[j].to;
    }
    for (item = tree->first_child->next_sibling; item; item = item->next_sibling) {
        int64_t value; EvalError eval;
        if (item->kind != AST_ASSERT) continue;
        if (!evaluate_expression(item->first_child, program->source,
                                 fsm->states.states[result->final_state].values, &value, &eval)) {
            error->line = eval.line; error->column = eval.column; error->message = eval.message; goto fail;
        }
        if (!value) {
            error->line = item->as.location.line; error->column = item->as.location.column;
            error->message = "final assertion is false"; goto fail;
        }
    }
    return 1;
fail:
    run_free(result); return 0;
}
