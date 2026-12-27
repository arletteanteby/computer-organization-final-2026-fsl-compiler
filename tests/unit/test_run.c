#include "parser.h"
#include "run.h"
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); failures++; return; } } while (0)

static int execute(const char *source, RunResult *run, RunError *error)
{
    TokenList tokens; LexError lex; ParseError parse; SemanticError sem;
    FsmError fsm_error; SemanticProgram program; AstNode *tree; Fsm fsm; int ok;
    if (!lex_source(source, strlen(source), &tokens, &lex)) return 0;
    if (!parse_program(&tokens, &tree, &parse)) { token_list_free(&tokens); return 0; }
    token_list_free(&tokens);
    if (!semantic_analyze(tree, source, &program, &sem)) { ast_free(tree); return 0; }
    if (!fsm_generate(&program, tree, &fsm, &fsm_error)) { semantic_free(&program); ast_free(tree); return 0; }
    ok = run_evaluate(tree, &program, &fsm, run, error);
    fsm_free(&fsm); semantic_free(&program); ast_free(tree);
    return ok;
}

static void nested(void)
{
    const char *source = "machine m\nreg x : 0..3 = 0\non a { x = x + 1 }\n"
        "run \"a\" repeat 2 { \"a\" repeat 2 { \"a\" } }\nassert final x == 3\n";
    RunResult run; RunError error;
    CHECK(execute(source, &run, &error));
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
    CHECK(strcmp(error.message, "final assertion is false") == 0 && error.line == 3);
    CHECK(run.inputs == NULL && run.length == 0);
    CHECK(!execute("machine m\nrun repeat 999999999999999999999999999999999 { \"a\" }\n", &run, &error));
    CHECK(strcmp(error.message, "repeat count is too large") == 0 && error.line == 2);
}

int main(void)
{
    nested(); empty_and_errors();
    if (failures) { fprintf(stderr, "%d run test group(s) failed\n", failures); return 1; }
    puts("PASS: run and assertion unit tests"); return 0;
}
