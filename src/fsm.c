#include "fsm.h"
#include "evaluator.h"
#include <stdlib.h>
#include <string.h>

#define FSL_STRINGIFY_VALUE(x) #x
#define FSL_STRINGIFY(x) FSL_STRINGIFY_VALUE(x)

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
    free(error->witness);
    free(error->values);
    error->witness = NULL;
    error->values = NULL;
}

int fsm_evaluate_transition(const SemanticProgram *program, const int64_t *source,
                            char letter, int64_t *updated, int64_t *next,
                            EvalError *error, EvalObserver observer, void *context,
                            int *observer_failed)
{
    size_t j, count = program->count + program->matcher_count;
    EvalEvent event = {0};
    if (letter < 'a' || letter > 'z') return -1;
    if (count) memcpy(updated, source, count * sizeof(*updated));
    for (j = 0; j < program->count; j++) {
        const Register *reg = &program->registers[j];
        if (reg->readonly) {
            size_t slot = program->count + reg->matcher_index;
            size_t current, target;
            if (updated[slot] < 0 || (uint64_t)updated[slot] >= reg->matcher.count) return -1;
            current = (size_t)updated[slot];
            target = reg->matcher.transitions[current][(size_t)(letter - 'a')];
            if (target >= reg->matcher.count || target > INT64_MAX) return -1;
            updated[slot] = (int64_t)target;
            updated[j] = reg->matcher.accepting[target];
            event.kind = EVAL_MATCH;
            event.register_id = j;
            event.before = source[j];
            event.after = updated[j];
            event.hidden_changed = current != target;
            if (observer && !*observer_failed && !observer(context, &event)) *observer_failed = 1;
        }
    }
    memset(&event, 0, sizeof(event));
    event.kind = EVAL_HANDLER;
    event.letter = letter;
    event.statement = program->handlers[(size_t)(letter - 'a')];
    if (observer && !*observer_failed && !observer(context, &event)) *observer_failed = 1;
    if (!evaluate_handler_observed(program, updated, letter, next, error, observer, context, observer_failed)) return 0;
    if (program->matcher_count)
        memcpy(next + program->count, updated + program->count, program->matcher_count * sizeof(*next));
    return 1;
}

int fsm_lookup_transition(const Fsm *fsm, size_t state, char input, size_t *index)
{
    size_t alphabet_size, rank, position;
    const FsmTransition *transition;
    if (!fsm || !index || input < 'a' || input > 'z') return 0;
    alphabet_size = fsm->alphabet_size;
    if (!alphabet_size || alphabet_size > 26 || !fsm->alphabet[(size_t)(input - 'a')] ||
        state >= fsm->states.count || fsm->transition_count > FSM_MAX_TRANSITIONS) return 0;
    rank = fsm->alphabet_rank[(size_t)(input - 'a')];
    if (rank >= alphabet_size || fsm->states.count > SIZE_MAX / alphabet_size ||
        fsm->states.count * alphabet_size != fsm->transition_count ||
        state > (SIZE_MAX - rank) / alphabet_size) return 0;
    /* Complete BFS rows contain alphabet letters in rank order. */
    position = state * alphabet_size + rank;
    if (position >= fsm->transition_count || position >= FSM_MAX_TRANSITIONS) return 0;
    transition = &fsm->transitions[position];
    if (transition->from != state || transition->input != input || transition->to >= fsm->states.count) return 0;
    *index = position;
    return 1;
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
    for (i = 0; i < 26; i++) {
        result->alphabet_rank[i] = 26;
        if (result->alphabet[i]) result->alphabet_rank[i] = result->alphabet_size++;
    }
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
                error->message = "machine needs more than " FSL_STRINGIFY(FSM_MAX_TRANSITIONS) " transitions";
                error->limit_exceeded = 1; error->alphabet_size = result->alphabet_size;
                error->discovered_states = result->states.count;
                error->configured_limit = FSM_MAX_TRANSITIONS;
                if (!result->alphabet_size || result->states.count <= SIZE_MAX / result->alphabet_size) {
                    error->minimum_available = 1;
                    error->minimum_transitions = result->states.count * result->alphabet_size;
                }
                goto fail;
            }
            int observed_failed = 0;
            int transition = fsm_evaluate_transition(program, result->states.states[state].values,
                                                     letter, updated, next, &eval, NULL, NULL, &observed_failed);
            if (transition < 0) goto memory_error;
            if (!transition) {
                error->line = eval.line; error->column = eval.column; error->message = eval.message;
                error->category = DIAG_EVALUATION; error->handler = letter;
                error->has_witness = state_store_witness(&result->states, state, letter,
                                                         &error->witness, &error->witness_length);
                error->values = next; next = NULL;
                goto fail;
            }
            if (!state_store_find_or_add(&result->states, next, state, letter, &id, &added)) goto memory_error;
            result->transitions[result->transition_count++] = (FsmTransition){state, id, letter};
        }
    }
    free(next);
    free(updated);
    return 1;

memory_error:
    error->category = DIAG_MEMORY;
    error->message = "out of memory while generating states";
fail:
    free(initial);
    free(next);
    free(updated);
    fsm_free(result);
    return 0;
}
