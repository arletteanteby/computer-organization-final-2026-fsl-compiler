#include "parser.h"
#include "run.h"
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); failures++; return; } } while (0)

static int execute_observed(const char *source, RunResult *run, RunError *error,
                            RunObserver observer, void *context)
{
    TokenList tokens; LexError lex; ParseError parse; SemanticError sem;
    FsmError fsm_error; SemanticProgram program; AstNode *tree; Fsm fsm; int ok;
    if (!lex_source(source, strlen(source), &tokens, &lex)) return 0;
    if (!parse_program(&tokens, &tree, &parse)) { token_list_free(&tokens); return 0; }
    token_list_free(&tokens);
    if (!semantic_analyze(tree, source, &program, &sem)) { ast_free(tree); return 0; }
    if (!fsm_generate(&program, tree, &fsm, &fsm_error)) { semantic_free(&program); ast_free(tree); return 0; }
    ok = run_evaluate_observed(tree, &program, &fsm, run, error, observer, context);
    fsm_free(&fsm); semantic_free(&program); ast_free(tree);
    return ok;
}

static int execute(const char *source, RunResult *run, RunError *error)
{
    return execute_observed(source, run, error, NULL, NULL);
}

typedef struct { size_t starts, steps, ends, passes, failures, evaluations, completes; int stop_kind; } Seen;
static int observe(void *context, const RunEvent *event)
{
    Seen *seen = context;
    if (event->kind == RUN_START) seen->starts++;
    if (event->kind == RUN_STEP) {
        seen->steps++;
        if (event->step != seen->steps || event->input != 'a') return 0;
    }
    if (event->kind == RUN_END) seen->ends++;
    if (event->kind == RUN_ASSERTION) {
        if (event->assertion_status == ASSERTION_PASSED) seen->passes++;
        else if (event->assertion_status == ASSERTION_FALSE) seen->failures++;
        else seen->evaluations++;
    }
    if (event->kind == RUN_COMPLETE) seen->completes++;
    return seen->stop_kind != (int)event->kind;
}

static void nested(void)
{
    const char *source = "machine m\nreg x : 0..3 = 0\non a { x = x + 1 }\n"
        "run \"a\" repeat 2 { \"a\" repeat 2 { \"a\" } }\nassert final x == 3\n";
    RunResult run; RunError error;
    CHECK(execute(source, &run, &error));
    CHECK(error.kind == RUN_ERROR_NONE);
    CHECK(run.length == 7 && memcmp(run.inputs, "aaaaaaa", 7) == 0 && run.final_state == 3);
    run_free(&run);
}

static void empty_and_errors(void)
{
    RunResult run; RunError error;
    CHECK(execute("machine m\nrun repeat 1000000000 { \"\" }\nassert final true\n", &run, &error));
    CHECK(run.length == 0 && run.inputs == NULL && run.final_state == 0);
    run_free(&run);
    CHECK(execute("machine m\n", &run, &error));
    CHECK(run.length == 0 && run.final_state == 0); run_free(&run);
    CHECK(!execute("machine m\nrun \"\"\nassert final false\n", &run, &error));
    CHECK(error.kind == RUN_ERROR_ASSERTION && strcmp(error.message, "final assertion is false") == 0 && error.line == 3);
    CHECK(run.inputs == NULL && run.length == 0);
    CHECK(!execute("machine m\nrun repeat 999999999999999999999999999999999 { \"a\" }\n", &run, &error));
    CHECK(error.kind == RUN_ERROR_INPUT && strcmp(error.message, "repeat count is too large") == 0 && error.line == 2);
}

static void observer_events(void)
{
    const char *source = "machine m\nrun repeat 3 { \"a\" }\nassert final true\nassert final false\n";
    Seen seen = {0}; RunResult run; RunError error; int kind;
    seen.stop_kind = -1;
    CHECK(!execute_observed(source, &run, &error, observe, &seen));
    CHECK(seen.starts == 1 && seen.steps == 3 && seen.ends == 1 && seen.passes == 1 &&
          seen.failures == 1 && seen.completes == 0 && error.line == 4);
    run_error_free(&error);
    memset(&seen, 0, sizeof(seen)); seen.stop_kind = RUN_STEP;
    CHECK(!execute_observed(source, &run, &error, observe, &seen));
    CHECK(seen.steps == 1 && seen.ends == 0 && error.kind == RUN_ERROR_OBSERVER && strcmp(error.message, "execution observer failed") == 0);
    for (kind = RUN_START; kind <= RUN_COMPLETE; kind++) {
        const char *ok = "machine m\nrun \"a\"\nassert final true\n";
        memset(&seen, 0, sizeof(seen)); seen.stop_kind = kind;
        CHECK(!execute_observed(ok, &run, &error, observe, &seen));
        CHECK(error.kind == RUN_ERROR_OBSERVER && run.inputs == NULL && run.length == 0);
    }
    memset(&seen, 0, sizeof(seen)); seen.stop_kind = RUN_VERIFICATION;
    CHECK(!execute_observed("machine m\nrun \"a\"\nverify reachable true\n", &run, &error, observe, &seen));
    CHECK(error.kind == RUN_ERROR_OBSERVER && error.line == 3 && error.column == 1 && run.inputs == NULL && run.length == 0);
    /* A failed observer must not replace the assertion's existing diagnostic. */
    memset(&seen, 0, sizeof(seen)); seen.stop_kind = RUN_ASSERTION;
    CHECK(!execute_observed("machine m\nrun \"a\"\nassert final false\n", &run, &error, observe, &seen));
    CHECK(error.kind == RUN_ERROR_ASSERTION && error.line == 3 && seen.failures == 1);
    run_error_free(&error);
    memset(&seen, 0, sizeof(seen)); seen.stop_kind = -1;
    CHECK(!execute_observed("machine m\nreg x : 0..5 = 0\nrun \"a\"\nassert final true\nassert final 10 / x == 2\nassert final false\n", &run, &error, observe, &seen));
    CHECK(error.kind == RUN_ERROR_EVALUATION && error.line == 5 && error.column == 17 &&
          strcmp(error.message, "division by zero") == 0 && seen.passes == 1 && seen.evaluations == 1 && seen.failures == 0);
    run_error_free(&error);
    memset(&seen, 0, sizeof(seen)); seen.stop_kind = RUN_ASSERTION;
    CHECK(!execute_observed("machine m\nreg x : 0..5 = 0\nrun \"a\"\nassert final 10 / x == 2\n", &run, &error, observe, &seen));
    CHECK(error.kind == RUN_ERROR_EVALUATION && error.line == 4 && seen.evaluations == 1);
    run_error_free(&error);
    memset(&seen, 0, sizeof(seen)); seen.stop_kind = RUN_VERIFICATION;
    CHECK(!execute_observed("machine m\nverify always false\n", &run, &error, observe, &seen));
    CHECK(error.kind == RUN_ERROR_VERIFICATION && error.has_counterexample && error.counterexample_state == 0);
    memset(&seen, 0, sizeof(seen)); seen.stop_kind = RUN_VERIFICATION;
    CHECK(!execute_observed("machine m\nreg x : 0..1 = 0\non a { x = 1 }\nverify reachable x == 0 || 1 / (x - 1) > 0\n", &run, &error, observe, &seen));
    CHECK(error.kind == RUN_ERROR_EVALUATION && strcmp(error.message, "division by zero") == 0);
}

static void missing_transition(void)
{
    const char *source = "machine m\nrun \"a\"\n";
    TokenList tokens; LexError lex; ParseError parse; SemanticError sem;
    FsmError fsm_error; SemanticProgram program; AstNode *tree; Fsm fsm;
    RunResult run; RunError error;
    CHECK(lex_source(source, strlen(source), &tokens, &lex));
    CHECK(parse_program(&tokens, &tree, &parse));
    token_list_free(&tokens);
    CHECK(semantic_analyze(tree, source, &program, &sem));
    CHECK(fsm_generate(&program, tree, &fsm, &fsm_error));
    fsm.transition_count = 0; /* Simulate an inconsistent generated machine. */
    CHECK(!run_evaluate(tree, &program, &fsm, &run, &error));
    CHECK(error.kind == RUN_ERROR_INPUT && strcmp(error.message, "run input has no transition") == 0);
    CHECK(run.inputs == NULL && run.length == 0);
    fsm_free(&fsm); semantic_free(&program); ast_free(tree);
}

int main(void)
{
    nested(); empty_and_errors(); observer_events(); missing_transition();
    if (failures) { fprintf(stderr, "%d run test group(s) failed\n", failures); return 1; }
    puts("PASS: run and assertion unit tests"); return 0;
}
