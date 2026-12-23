#include "fsm.h"
#include "evaluator.h"
#include <stdlib.h>
#include <string.h>

static void collect_run_letters(const AstNode *node, const char *source, unsigned char alphabet[26])
{
    const AstNode *child;
    if (node->kind == AST_STRING) {
        size_t i;
        Token t = node->as.text;
        for (i = 1; i + 1 < t.length; i++) alphabet[(size_t)(source[t.offset + i] - 'a')] = 1;
    }
    for (child = node->first_child; child; child = child->next_sibling)
        collect_run_letters(child, source, alphabet);
}

void fsm_free(Fsm *fsm)
{
    state_store_free(&fsm->states);
    memset(fsm, 0, sizeof(*fsm));
}

int fsm_generate(const SemanticProgram *program, const AstNode *tree,
                 Fsm *result, FsmError *error)
{
    const AstNode *item;
    int64_t *initial = NULL, *next = NULL;
    size_t state, id, i;
    int added;
    memset(result, 0, sizeof(*result));
    state_store_init(&result->states, program->count);
    error->line = error->column = 1; error->message = NULL;
    if (program->matcher_count) { error->message = "match state generation is not implemented yet"; goto fail; }
    for (i = 0; i < 26; i++) if (program->handlers[i]) result->alphabet[i] = 1;
    for (item = tree->first_child->next_sibling; item; item = item->next_sibling)
        if (item->kind == AST_RUN) collect_run_letters(item, program->source, result->alphabet);
    if (program->count) {
        if (program->count > SIZE_MAX / sizeof(*initial)) goto memory_error;
        initial = malloc(program->count * sizeof(*initial));
        next = malloc(program->count * sizeof(*next));
        if (!initial || !next) goto memory_error;
        for (i = 0; i < program->count; i++) initial[i] = program->registers[i].initial;
    }
    if (!state_store_find_or_add(&result->states, initial, SIZE_MAX, 0, &id, &added)) goto memory_error;
    free(initial); initial = NULL;
    for (state = 0; state < result->states.count; state++) {
        for (i = 0; i < 26; i++) {
            EvalError eval;
            char letter = (char)('a' + i);
            if (!result->alphabet[i]) continue;
            if (result->transition_count == FSM_MAX_TRANSITIONS) {
                error->message = "machine needs more than 100 transitions"; goto fail;
            }
            if (!evaluate_handler(program, result->states.states[state].values, letter, next, &eval)) {
                error->line = eval.line; error->column = eval.column; error->message = eval.message; goto fail;
            }
            if (!state_store_find_or_add(&result->states, next, state, letter, &id, &added)) goto memory_error;
            result->transitions[result->transition_count++] = (FsmTransition){state, id, letter};
        }
    }
    free(next);
    return 1;

memory_error:
    error->message = "out of memory while generating states";
fail:
    free(initial); free(next); fsm_free(result); return 0;
}
