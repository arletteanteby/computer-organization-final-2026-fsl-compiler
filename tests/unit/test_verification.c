#include "parser.h"
#include "verification.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

int main(void)
{
    const char *source = "machine m\nreg x : 0..2 = 0\n"
        "on a { if x == 0 { x = 1 } }\non b { if x == 0 { x = 1 } }\n"
        "on c { if x == 1 { x = 2 } }\n"
        "verify reachable x == 2\nverify always x < 2\n"
        "verify reachable x == 0 || 10 / (x - 1) > 0\n"
        "verify always x != 0 && 10 / (x - 1) > 0\n";
    TokenList tokens; LexError lex; ParseError parse; SemanticError semantic;
    FsmError fsm_error; AstNode *tree, *item; SemanticProgram program; Fsm fsm;
    VerificationResult result; EvalError error; char *path; size_t length;
    CHECK(lex_source(source, strlen(source), &tokens, &lex));
    CHECK(parse_program(&tokens, &tree, &parse)); token_list_free(&tokens);
    CHECK(semantic_analyze(tree, source, &program, &semantic));
    CHECK(fsm_generate(&program, tree, &fsm, &fsm_error));
    item = tree->first_child;
    while (item && item->kind != AST_VERIFY_REACHABLE) item = item->next_sibling;
    CHECK(item && verification_check(item, &program, &fsm, &result, &error));
    CHECK(result.passed && result.checked == 3 && result.state == 2);
    state_store_test_fail_next_witness_allocation();
    CHECK(!verification_witness(&fsm, result.state, &path, &length) && !path && length == 0);
    CHECK(verification_witness(&fsm, result.state, &path, &length));
    CHECK(length == 2 && memcmp(path, "ac", 2) == 0); free(path);
    item = item->next_sibling;
    CHECK(verification_check(item, &program, &fsm, &result, &error));
    CHECK(!result.passed && result.checked == 3 && result.state == 2);
    CHECK(verification_witness(&fsm, 0, &path, &length) && !path && length == 0);
    CHECK(!verification_witness(&fsm, fsm.states.count, &path, &length) && !path);
    item = item->next_sibling;
    CHECK(!verification_check(item, &program, &fsm, &result, &error));
    CHECK(strcmp(error.message, "division by zero") == 0 && result.checked == 1);
    item = item->next_sibling;
    CHECK(!verification_check(item, &program, &fsm, &result, &error));
    CHECK(strcmp(error.message, "division by zero") == 0 && result.state == 1);
    fsm_free(&fsm); semantic_free(&program); ast_free(tree);
    puts("PASS: reachability verification unit tests"); return 0;
}
