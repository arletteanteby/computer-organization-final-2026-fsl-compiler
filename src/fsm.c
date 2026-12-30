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

void fsm_error_free(FsmError *error)
{
    free(error->witness); free(error->values);
    error->witness = NULL; error->values = NULL;
}

int fsm_generate(const SemanticProgram *program, const AstNode *tree,
                 Fsm *result, FsmError *error)
{
    const AstNode *item;
    int64_t *initial = NULL, *next = NULL, *updated = NULL;
    size_t state, id, i, j, value_count;
    int added;
    memset(result, 0, sizeof(*result));
    memset(error, 0, sizeof(*error));
    error->category = DIAG_FSM;
    if (program->matcher_count > SIZE_MAX - program->count) goto memory_error;
    /* Visible registers come first; hidden DFA IDs make matcher progress
     * part of state equality even when visible match values are the same. */
    value_count = program->count + program->matcher_count;
    state_store_init(&result->states, value_count);
    for (i = 0; i < program->count; i++) if (program->registers[i].readonly)
        for (j = 0; j < 26; j++)
            if (program->registers[i].matcher.alphabet[j]) result->alphabet[j] = 1;
    for (i = 0; i < 26; i++) if (program->handlers[i]) result->alphabet[i] = 1;
    for (item = tree->first_child->next_sibling; item; item = item->next_sibling)
        if (item->kind == AST_RUN) collect_run_letters(item, program->source, result->alphabet);
    if (value_count) {
        if (value_count > SIZE_MAX / sizeof(*initial)) goto memory_error;
        initial = calloc(value_count, sizeof(*initial));
        next = malloc(value_count * sizeof(*next));
        updated = malloc(value_count * sizeof(*updated));
        if (!initial || !next || !updated) goto memory_error;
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
            /* Update every matcher before the handler reads visible values. */
            if (value_count) memcpy(updated, result->states.states[state].values, value_count * sizeof(*updated));
            for (j = 0; j < program->count; j++) {
                const Register *reg = &program->registers[j];
                if (reg->readonly) {
                    size_t slot = program->count + reg->matcher_index;
                    size_t current = (size_t)updated[slot];
                    size_t target = reg->matcher.transitions[current][i];
                    if (target > INT64_MAX) goto memory_error;
                    updated[slot] = (int64_t)target;
                    updated[j] = reg->matcher.accepting[target];
                }
            }
            if (!evaluate_handler(program, updated, letter, next, &eval)) {
                error->line = eval.line; error->column = eval.column; error->message = eval.message;
                error->category = DIAG_EVALUATION; error->handler = letter;
                error->has_witness = state_store_witness(&result->states, state, letter,
                                                         &error->witness, &error->witness_length);
                error->values = next; next = NULL;
                goto fail;
            }
            if (program->matcher_count)
                memcpy(next + program->count, updated + program->count, program->matcher_count * sizeof(*next));
            if (!state_store_find_or_add(&result->states, next, state, letter, &id, &added)) goto memory_error;
            result->transitions[result->transition_count++] = (FsmTransition){state, id, letter};
        }
    }
    free(next); free(updated);
    return 1;

memory_error:
    error->category = DIAG_MEMORY; error->message = "out of memory while generating states";
fail:
    free(initial); free(next); free(updated); fsm_free(result); return 0;
}
