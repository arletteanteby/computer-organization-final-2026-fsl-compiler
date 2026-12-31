#include "parser.h"
#include "fsm.h"
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); failures++; return; } } while (0)

static int generate(const char *source, Fsm *fsm, FsmError *error)
{
    TokenList tokens; LexError lex; ParseError parse; SemanticError sem;
    SemanticProgram program; AstNode *tree; int ok;
    if (!lex_source(source, strlen(source), &tokens, &lex)) { fprintf(stderr, "lex: %s\n", lex.message); return 0; }
    if (!parse_program(&tokens, &tree, &parse)) {
        fprintf(stderr, "parse: %s\n", parse.message); token_list_free(&tokens); return 0;
    }
    token_list_free(&tokens);
    if (!semantic_analyze(tree, source, &program, &sem)) {
        fprintf(stderr, "semantic: %s\n", sem.message); ast_free(tree); return 0;
    }
    ok = fsm_generate(&program, tree, fsm, error);
    semantic_free(&program); ast_free(tree);
    return ok;
}

static void turnstile(void)
{
    const char *source = "machine turnstile\nreg credit : 0..1 = 0\nreg locked : bool = true\n"
        "on c { if credit == 1 { locked = false; credit = 0 } else { credit = credit + 1 } }\n"
        "on p { locked = true }\nrun \"ccp\"\n";
    const FsmTransition expected[] = {{0,1,'c'},{0,0,'p'},{1,2,'c'},{1,1,'p'},
                                      {2,3,'c'},{2,0,'p'},{3,2,'c'},{3,1,'p'}};
    const int64_t values[][2] = {{0,1},{1,1},{0,0},{1,0}};
    Fsm fsm; FsmError error; size_t i;
    CHECK(generate(source, &fsm, &error));
    CHECK(fsm.states.count == 4 && fsm.transition_count == 8);
    for (i = 0; i < 8; i++)
        CHECK(fsm.transitions[i].from == expected[i].from && fsm.transitions[i].to == expected[i].to &&
              fsm.transitions[i].input == expected[i].input);
    for (i = 0; i < 4; i++)
        CHECK(fsm.states.states[i].values[0] == values[i][0] && fsm.states.states[i].values[1] == values[i][1]);
    CHECK(fsm.states.states[0].parent == SIZE_MAX);
    CHECK(fsm.states.states[1].parent == 0 && fsm.states.states[1].incoming == 'c');
    CHECK(fsm.states.states[2].parent == 1 && fsm.states.states[3].parent == 2);
    fsm_free(&fsm);
}

static void limits(void)
{
    const char *hundred = "machine m\nreg x : 0..99 = 0\non a { x = x + 1 }\n";
    const char *overflow = "machine m\nreg x : 0..100 = 0\non a { x = x + 1 }\n";
    Fsm fsm; FsmError error;
    CHECK(generate(hundred, &fsm, &error));
    CHECK(fsm.states.count == 100 && fsm.transition_count == 100);
    CHECK(fsm.transitions[99].from == 99 && fsm.transitions[99].to == 0);
    fsm_free(&fsm);
    CHECK(!generate(overflow, &fsm, &error));
    CHECK(strcmp(error.message, "machine needs more than 100 transitions") == 0);
    CHECK(error.limit_exceeded && error.configured_limit == 100 && error.alphabet_size == 1);
    CHECK(error.discovered_states == 101 && error.minimum_available && error.minimum_transitions == 101);
    CHECK(fsm.states.states == NULL && fsm.states.count == 0);
}

static void alphabet_and_reachability(void)
{
    const char *source = "machine m\nreg x : 0..3 = 0\non z { x = x + 2 }\n"
                         "run repeat 0 { \"b\" repeat 2 { \"a\" } }\n";
    Fsm fsm; FsmError error;
    CHECK(generate(source, &fsm, &error));
    CHECK(fsm.states.count == 2 && fsm.transition_count == 6);
    CHECK(fsm.states.states[1].values[0] == 2);
    CHECK(fsm.transitions[0].input == 'a' && fsm.transitions[0].to == 0);
    CHECK(fsm.transitions[1].input == 'b' && fsm.transitions[1].to == 0);
    CHECK(fsm.transitions[2].input == 'z' && fsm.transitions[2].to == 1);
    fsm_free(&fsm);
    CHECK(generate("machine empty\n", &fsm, &error));
    CHECK(fsm.states.count == 1 && fsm.transition_count == 0 && fsm.states.states[0].values == NULL);
    fsm_free(&fsm);
}

static void match_states(void)
{
    Fsm fsm; FsmError error; size_t i;
    const char *source = "machine m\nmatch seen /ab/\nreg flag : bool = false\n"
                         "on b { if seen { flag = true } }\n";
    CHECK(generate(source, &fsm, &error));
    /* State 0 and the state after 'a' both show seen=false, but differ in progress. */
    CHECK(fsm.transitions[0].input == 'a' && fsm.transitions[0].to != 0);
    i = fsm.transitions[0].to;
    CHECK(fsm.states.states[0].values[0] == 0 && fsm.states.states[i].values[0] == 0);
    CHECK(fsm.transitions[i * 2 + 1].input == 'b');
    i = fsm.transitions[i * 2 + 1].to;
    CHECK(fsm.states.states[i].values[0] == 1 && fsm.states.states[i].values[1] == 1);
    fsm_free(&fsm);
    CHECK(generate("machine m\nmatch empty /a*/\n", &fsm, &error));
    CHECK(fsm.states.states[0].values[0] == 1);
    fsm_free(&fsm);
    CHECK(generate("machine m\nmatch everything /.*/\n", &fsm, &error));
    CHECK(fsm.states.count > 0 && fsm.transition_count == fsm.states.count * 26);
    for (i = 0; i < 26; i++) CHECK(fsm.alphabet[i] && fsm.transitions[i].input == (char)('a' + i) && fsm.states.states[fsm.transitions[i].to].values[0]);
    fsm_free(&fsm);
    CHECK(!generate("machine m\nmatch x /./\nmatch y /a/\n", &fsm, &error));
    CHECK(strcmp(error.message, "machine needs more than 100 transitions") == 0);
    CHECK(generate("machine m\nmatch x /a/\nmatch y /b/\n", &fsm, &error));
    CHECK(fsm.transitions[0].to != fsm.transitions[1].to);
    fsm_free(&fsm);
}

static void failures_and_store(void)
{
    Fsm fsm; FsmError error; StateStore store; size_t id, i; int added;
    int64_t value[1];
    CHECK(!generate("machine m\nreg x : 0..2 = 0\non a { x = 9223372036854775807 + 1 }\n", &fsm, &error));
    CHECK(strcmp(error.message, "integer overflow in addition") == 0 && error.line == 3);
    CHECK(error.category == DIAG_EVALUATION && error.has_witness && error.witness_length == 1 && error.witness[0] == 'a');
    fsm_error_free(&error);
    state_store_init(&store, 1);
    for (i = 0; i < 40; i++) {
        value[0] = (int64_t)i;
        CHECK(state_store_find_or_add(&store, value, i ? i-1 : SIZE_MAX, 'a', &id, &added));
        CHECK(id == i && added);
    }
    value[0] = 3;
    CHECK(state_store_find_or_add(&store, value, 39, 'z', &id, &added));
    CHECK(id == 3 && !added && store.states[3].parent == 2 && store.states[3].incoming == 'a');
    state_store_free(&store);
}

int main(void)
{
    turnstile(); limits(); alphabet_and_reachability(); match_states(); failures_and_store();
    if (failures) { fprintf(stderr, "%d state generation test group(s) failed\n", failures); return 1; }
    puts("PASS: state store and BFS unit tests"); return 0;
}
