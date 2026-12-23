#include "parser.h"
#include "fsm.h"
#include <stdio.h>
#include <string.h>

/* Test-only adapter: serialize the generated machine to stdout. */
int main(void)
{
    const char *source = "machine turnstile\nreg credit : 0..1 = 0\nreg locked : bool = true\n"
        "on c { if credit == 1 { locked = false; credit = 0 } else { credit = credit + 1 } }\n"
        "on p { locked = true }\nrun \"ccp\"\n";
    TokenList tokens; LexError lex; ParseError parse; SemanticError semantic; FsmError error;
    AstNode *tree; SemanticProgram program; Fsm machine; size_t i, state = 0, j;
    if (!lex_source(source, strlen(source), &tokens, &lex)) return 1;
    if (!parse_program(&tokens, &tree, &parse)) { token_list_free(&tokens); return 1; }
    token_list_free(&tokens);
    if (!semantic_analyze(tree, source, &program, &semantic)) { ast_free(tree); return 1; }
    if (!fsm_generate(&program, tree, &machine, &error)) { semantic_free(&program); ast_free(tree); return 1; }
    for (i = 0; i < machine.transition_count; i++)
        printf("%zu:%c>%zu\n", machine.transitions[i].from, machine.transitions[i].input, machine.transitions[i].to);
    for (i = 0; i < 3; i++) {
        const char letter = "ccp"[i];
        for (j = 0; j < machine.transition_count; j++)
            if (machine.transitions[j].from == state && machine.transitions[j].input == letter) break;
        if (j == machine.transition_count) { fsm_free(&machine); semantic_free(&program); ast_free(tree); return 1; }
        state = machine.transitions[j].to;
    }
    fprintf(stderr, "%zu %lld %lld\n", state, (long long)machine.states.states[state].values[0],
            (long long)machine.states.states[state].values[1]);
    fsm_free(&machine); semantic_free(&program); ast_free(tree);
    return ferror(stdout) || ferror(stderr) ? 1 : 0;
}
