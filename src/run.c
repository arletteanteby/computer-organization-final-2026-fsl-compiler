#include "run.h"
#include "evaluator.h"
#include "verification.h"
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
            error->kind = RUN_ERROR_INPUT; error->message = "repeat count is too large"; return 0;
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
    error->kind = RUN_ERROR_INPUT; error->message = "expanded run is too large"; return 0;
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

void run_error_free(RunError *error)
{
    free(error->actual_run); error->actual_run = NULL;
}

static int notify(RunObserver observer, void *context, const RunEvent *event, RunError *error)
{
    if (!observer || observer(context, event)) return 1;
    error->kind = RUN_ERROR_OBSERVER; error->message = "execution observer failed";
    if (event->kind == RUN_VERIFICATION) { error->line = event->line; error->column = event->column; }
    return 0;
}

int run_evaluate_observed(const AstNode *tree, const SemanticProgram *program,
                          const Fsm *fsm, RunResult *result, RunError *error,
                          RunObserver observer, void *context)
{
    const AstNode *item, *run = NULL;
    size_t position = 0, i, j;
    RunEvent event = {0};
    memset(result, 0, sizeof(*result));
    error->line = error->column = 0; error->message = NULL; error->kind = RUN_ERROR_NONE;
    error->has_counterexample = 0; error->counterexample_state = 0;
    error->has_evaluation_state = error->evaluation_is_verification = 0;
    error->evaluation_state = 0; error->actual_run = NULL; error->actual_run_length = 0;
    error->has_actual_run = 0;
    for (item = tree->first_child->next_sibling; item; item = item->next_sibling)
        if (item->kind == AST_RUN) run = item;
    if (run) {
        if (!measure(run, program->source, &result->length, error)) goto fail;
        if (result->length) {
            result->inputs = malloc(result->length);
            if (!result->inputs) { error->kind = RUN_ERROR_MEMORY; error->message = "out of memory while expanding run"; goto fail; }
            expand(run, program->source, result->inputs, &position);
        }
    }
    event.kind = RUN_START; event.has_run = run != NULL; event.length = result->length;
    if (!notify(observer, context, &event, error)) goto fail;
    for (i = 0; i < result->length; i++) {
        for (j = 0; j < fsm->transition_count; j++)
            if (fsm->transitions[j].from == result->final_state &&
                fsm->transitions[j].input == result->inputs[i]) break;
        if (j == fsm->transition_count) { error->kind = RUN_ERROR_INPUT; error->message = "run input has no transition"; goto fail; }
        event.kind = RUN_STEP; event.step = i + 1; event.from = result->final_state;
        event.to = fsm->transitions[j].to; event.transition = j; event.input = result->inputs[i];
        result->final_state = fsm->transitions[j].to;
        if (!notify(observer, context, &event, error)) goto fail;
    }
    event.kind = RUN_END; event.to = result->final_state;
    if (!notify(observer, context, &event, error)) goto fail;
    for (item = tree->first_child->next_sibling; item; item = item->next_sibling) {
        int64_t value; EvalError eval;
        if (item->kind == AST_VERIFY_REACHABLE || item->kind == AST_VERIFY_ALWAYS) {
            VerificationResult verification;
            event.kind = RUN_VERIFICATION; event.verification_kind = item->kind; event.statement = item;
            event.line = item->as.location.line; event.column = item->as.location.column;
            if (!verification_check(item, program, fsm, &verification, &eval)) {
                error->kind = RUN_ERROR_EVALUATION;
                error->line = eval.line; error->column = eval.column; error->message = eval.message;
                error->has_evaluation_state = 1; error->evaluation_is_verification = 1;
                error->evaluation_state = verification.state;
                event.assertion_status = ASSERTION_EVALUATION_ERROR;
                if (observer) (void)observer(context, &event);
                goto fail;
            }
            if (!verification.passed) {
                error->kind = RUN_ERROR_VERIFICATION;
                error->line = item->as.location.line; error->column = item->as.location.column;
                if (item->kind == AST_VERIFY_ALWAYS) {
                    error->message = "verify always failed";
                    error->has_counterexample = 1; error->counterexample_state = verification.state;
                } else error->message = "verify reachable failed: no reachable configuration satisfies the expression";
                event.assertion_status = ASSERTION_FALSE;
                if (observer) (void)observer(context, &event);
                goto fail;
            }
            event.assertion_status = ASSERTION_PASSED;
            event.verification_state = verification.state; event.verified_count = verification.checked;
            if (!notify(observer, context, &event, error)) goto fail;
            continue;
        }
        if (item->kind != AST_ASSERT) continue;
        event.statement = item;
        if (!evaluate_expression(item->first_child, program->source,
                                 fsm->states.states[result->final_state].values, &value, &eval)) {
            error->kind = RUN_ERROR_EVALUATION;
            error->line = eval.line; error->column = eval.column; error->message = eval.message;
            error->has_evaluation_state = 1; error->evaluation_state = result->final_state;
            error->has_actual_run = 1;
            event.kind = RUN_ASSERTION; event.assertion_status = ASSERTION_EVALUATION_ERROR;
            event.line = item->as.location.line; event.column = item->as.location.column;
            /* The evaluation error is primary even if its observer fails. */
            if (observer) (void)observer(context, &event);
            goto fail;
        }
        if (!value) {
            error->line = item->as.location.line; error->column = item->as.location.column;
            error->kind = RUN_ERROR_ASSERTION; error->message = "final assertion is false";
            error->has_actual_run = 1;
            event.kind = RUN_ASSERTION; event.assertion_status = ASSERTION_FALSE;
            event.line = error->line; event.column = error->column;
            /* Preserve the original failed-assertion diagnostic. */
            if (observer) (void)observer(context, &event);
            goto fail;
        }
        event.kind = RUN_ASSERTION; event.assertion_status = ASSERTION_PASSED;
        event.line = item->as.location.line; event.column = item->as.location.column;
        if (!notify(observer, context, &event, error)) goto fail;
    }
    event.kind = RUN_COMPLETE;
    if (!notify(observer, context, &event, error)) goto fail;
    return 1;
fail:
    if (error->has_actual_run) {
        error->actual_run = result->inputs; error->actual_run_length = result->length;
        result->inputs = NULL;
    }
    run_free(result); return 0;
}

int run_evaluate(const AstNode *tree, const SemanticProgram *program,
                 const Fsm *fsm, RunResult *result, RunError *error)
{
    return run_evaluate_observed(tree, program, fsm, result, error, NULL, NULL);
}
