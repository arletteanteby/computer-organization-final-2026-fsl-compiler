#include "parser.h"
#include "run.h"
#include <stdio.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); return 0; } } while (0)

typedef struct { const Fsm *fsm; size_t steps; } Seen;
static int observe(void *context, const RunEvent *event)
{
    Seen *seen = context;
    size_t j;
    if (event->kind != RUN_STEP) return 1;
    for (j = 0; j < seen->fsm->transition_count; j++)
        if (seen->fsm->transitions[j].from == event->from &&
            seen->fsm->transitions[j].input == event->input) break;
    if (j == seen->fsm->transition_count || j != event->transition ||
        seen->fsm->transitions[j].to != event->to) return 0;
    seen->steps++; return 1;
}

static int check_fixture(const char *source, size_t expected_alphabet, size_t expected_steps)
{
    TokenList tokens; LexError lex; ParseError parse; SemanticError semantic;
    AstNode *tree; SemanticProgram program; Fsm fsm; FsmError error;
    RunResult run; RunError run_error; Seen seen; size_t state, letter, j, index;
    CHECK(lex_source(source, strlen(source), &tokens, &lex));
    CHECK(parse_program(&tokens, &tree, &parse)); token_list_free(&tokens);
    CHECK(semantic_analyze(tree, source, &program, &semantic));
    CHECK(fsm_generate(&program, tree, &fsm, &error));
    CHECK(fsm.alphabet_size == expected_alphabet);
    for (state = 0; state < fsm.states.count; state++) for (letter = 0; letter < 26; letter++) {
        int found = 0; size_t linear = 0;
        for (j = 0; j < fsm.transition_count; j++)
            if (fsm.transitions[j].from == state && fsm.transitions[j].input == (char)('a' + letter)) {
                CHECK(!found); found = 1; linear = j;
            }
        index = SIZE_MAX;
        CHECK(fsm_lookup_transition(&fsm, state, (char)('a' + letter), &index) == found);
        if (found) {
            CHECK(index == linear && fsm.transitions[index].to == fsm.transitions[linear].to);
            CHECK(index == state * expected_alphabet + fsm.alphabet_rank[letter]);
        } else CHECK(index == SIZE_MAX && fsm.alphabet_rank[letter] == 26);
    }
    index = SIZE_MAX;
    CHECK(!fsm_lookup_transition(&fsm, fsm.states.count, 'a', &index));
    CHECK(!fsm_lookup_transition(&fsm, SIZE_MAX, 'a', &index));
    CHECK(!fsm_lookup_transition(&fsm, 0, 'A', &index));
    CHECK(!fsm_lookup_transition(&fsm, 0, '{', &index));
    CHECK(!fsm_lookup_transition(&fsm, 0, (char)0xff, &index));
    CHECK(!fsm_lookup_transition(NULL, 0, 'a', &index));
    CHECK(!fsm_lookup_transition(&fsm, 0, 'a', NULL));
    CHECK(index == SIZE_MAX);
    seen.fsm = &fsm; seen.steps = 0;
    CHECK(run_evaluate_observed(tree, &program, &fsm, &run, &run_error, observe, &seen));
    CHECK(seen.steps == expected_steps); run_free(&run);
    fsm_free(&fsm); semantic_free(&program); ast_free(tree); return 1;
}

#if FSM_MAX_TRANSITIONS >= 4
static int invalid_tables(void)
{
    Fsm fsm = {0}; size_t index = 77;
    fsm.states.count = 2; fsm.alphabet_size = 2;
    fsm.alphabet[0] = fsm.alphabet[2] = 1;
    fsm.alphabet_rank[0] = 0; fsm.alphabet_rank[2] = 1;
    fsm.transition_count = 4;
    fsm.transitions[0] = (FsmTransition){0, 0, 'a'};
    fsm.transitions[1] = (FsmTransition){0, 1, 'c'};
    fsm.transitions[2] = (FsmTransition){1, 0, 'a'};
    fsm.transitions[3] = (FsmTransition){1, 1, 'c'};
    CHECK(fsm_lookup_transition(&fsm, 1, 'c', &index) && index == 3);
    index = 77; fsm.transition_count = 3;
    CHECK(!fsm_lookup_transition(&fsm, 0, 'a', &index) && index == 77);
    fsm.transition_count = FSM_MAX_TRANSITIONS + 1;
    CHECK(!fsm_lookup_transition(&fsm, 0, 'a', &index));
    fsm.transition_count = 4; fsm.states.count = SIZE_MAX;
    CHECK(!fsm_lookup_transition(&fsm, 0, 'a', &index));
    fsm.states.count = 2; fsm.alphabet_size = 27;
    CHECK(!fsm_lookup_transition(&fsm, 0, 'a', &index));
    fsm.alphabet_size = 2; fsm.alphabet_rank[0] = 2;
    CHECK(!fsm_lookup_transition(&fsm, 0, 'a', &index));
    fsm.alphabet_rank[0] = 1; /* A wrong rank must not select c. */
    CHECK(!fsm_lookup_transition(&fsm, 0, 'a', &index));
    fsm.alphabet_rank[0] = 0; fsm.transitions[0].from = 1;
    CHECK(!fsm_lookup_transition(&fsm, 0, 'a', &index));
    fsm.transitions[0].from = 0; fsm.transitions[0].input = 'c';
    CHECK(!fsm_lookup_transition(&fsm, 0, 'a', &index));
    fsm.transitions[0].input = 'a'; fsm.transitions[0].to = 2;
    CHECK(!fsm_lookup_transition(&fsm, 0, 'a', &index));
    return 1;
}
#endif
int main(void)
{
    if (!check_fixture("machine m\n", 0, 0) ||
        !check_fixture("machine m\nrun \"\"\n", 0, 0) ||
        !check_fixture("machine m\nrun repeat 4 { \"a\" }\n", 1, 4)) return 1;
#if FSM_MAX_TRANSITIONS >= 9
    if (!check_fixture("machine m\nreg x : 0..2 = 0\non a { x++ }\non c { x = 0 }\nrun repeat 2 { \"acz\" }\n", 3, 6)) return 1;
#endif
#if FSM_MAX_TRANSITIONS >= 8
    if (!check_fixture("machine m\nmatch seen /ab/\non b { }\nrun \"ab\"\n", 2, 2)) return 1;
#endif
#if FSM_MAX_TRANSITIONS >= 52
    if (!check_fixture("machine m\nmatch seen /.*/\nrun \"az\"\n", 26, 2)) return 1;
#endif
#if FSM_MAX_TRANSITIONS >= 120
    if (!check_fixture("machine m\nreg x : 0..119 = 0\non a { x++ }\nrun \"aaa\"\n", 1, 3)) return 1;
#endif
#if FSM_MAX_TRANSITIONS >= 4
    if (!invalid_tables()) return 1;
#endif
    puts("PASS: direct transition lookup and linear equivalence"); return 0;
}
