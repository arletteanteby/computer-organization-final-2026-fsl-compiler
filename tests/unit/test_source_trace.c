#include "parser.h"
#include "source_trace.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

typedef struct { int events, fail, saw_zero, saw_match; } Capture;
static int capture(void *context, const EvalEvent *event)
{
    Capture *c = context;
    c->events++;
    if (event->kind == EVAL_MATCH && event->after == 1) c->saw_match = 1;
    if (event->kind == EVAL_ASSIGNMENT && event->before == 1 && event->after == 0) c->saw_zero = 1;
    return !c->fail;
}
int main(void)
{
    const char *source = "machine m\nreg x : 0..1 = 1\nmatch seen /a/\non a { x++; if seen { x = 1 } }\nrun \"a\"\n";
    TokenList tokens; LexError lex; ParseError parse; SemanticError sem; FsmError ferr;
    AstNode *tree; SemanticProgram program; Fsm fsm; EvalError eval; Capture seen = {0};
    int64_t updated[3], next[3], original[3]; int failed = 0;
    SourceTrace trace; RunEvent event = {0}; FILE *file;
    CHECK(lex_source(source, strlen(source), &tokens, &lex));
    CHECK(parse_program(&tokens, &tree, &parse)); token_list_free(&tokens);
    CHECK(semantic_analyze(tree, source, &program, &sem));
    CHECK(fsm_generate(&program, tree, &fsm, &ferr));
    memcpy(original, fsm.states.states[0].values, sizeof(original));
    CHECK(fsm_evaluate_transition(&program, original, 'a', updated, next, &eval, capture, &seen, &failed) == 1);
    CHECK(!failed && seen.saw_match && seen.saw_zero && seen.events == 5);
    CHECK(!memcmp(original, fsm.states.states[0].values, sizeof(original)));
    {
        size_t initial_target = program.registers[1].matcher.transitions[0][0];
        original[2] = -1;
        CHECK(fsm_evaluate_transition(&program, original, 'a', updated, next, &eval, NULL, NULL, &failed) == -1);
        original[2] = (int64_t)program.registers[1].matcher.count;
        CHECK(fsm_evaluate_transition(&program, original, 'a', updated, next, &eval, NULL, NULL, &failed) == -1);
        original[2] = 0;
        program.registers[1].matcher.transitions[0][0] = program.registers[1].matcher.count;
        CHECK(fsm_evaluate_transition(&program, original, 'a', updated, next, &eval, NULL, NULL, &failed) == -1);
        program.registers[1].matcher.transitions[0][0] = initial_target;
    }
    seen.fail = 1; failed = 0;
    CHECK(fsm_evaluate_transition(&program, original, 'a', updated, next, &eval, capture, &seen, &failed) == 1 && failed);
    file = tmpfile(); CHECK(file);
    CHECK(source_trace_init(&trace, file, &program, &fsm, strlen(source)));
    event.kind = RUN_STEP; event.step = 1; event.input = 'a'; event.from = 0; event.to = fsm.transitions[0].to;
    CHECK(source_trace_step(&trace, &event));
    fsm.states.states[event.to].values[0] ^= 1;
    CHECK(!source_trace_step(&trace, &event) && trace.error == SOURCE_TRACE_MISMATCH);
    fsm.states.states[event.to].values[0] ^= 1;
    fsm.states.states[event.to].values[2] ^= 1; /* Hidden matcher progress also matters. */
    CHECK(!source_trace_step(&trace, &event) && trace.error == SOURCE_TRACE_MISMATCH);
    fsm.states.states[event.to].values[2] ^= 1;
    source_trace_free(&trace); fclose(file);
    fsm_free(&fsm); semantic_free(&program); ast_free(tree);
    {
        const char *bad = "machine m\nreg x : 0..1 = 0\non a { x = 1; x = 1 / 0 }\n";
        int64_t input[1] = {0}, output[1];
        CHECK(lex_source(bad, strlen(bad), &tokens, &lex));
        CHECK(parse_program(&tokens, &tree, &parse)); token_list_free(&tokens);
        CHECK(semantic_analyze(tree, bad, &program, &sem));
        failed = 0; seen.fail = 1;
        CHECK(!evaluate_handler_observed(&program, input, 'a', output, &eval, capture, &seen, &failed));
        CHECK(failed && strcmp(eval.message, "division by zero") == 0 && output[0] == 1);
        semantic_free(&program); ast_free(tree);
    }
    puts("PASS: source trace events and replay consistency"); return 0;
}
