#include "verification.h"
#include <stdint.h>
#include <stdlib.h>

#ifdef FSL_VERIFICATION_TESTING
static int fail_next_allocation;
void verification_test_fail_next_allocation(void) { fail_next_allocation = 1; }
#endif

int verification_check(const AstNode *statement, const SemanticProgram *program,
                       const Fsm *fsm, VerificationResult *result, EvalError *error)
{
    size_t i;
    result->state = SIZE_MAX; result->checked = 0; result->passed = 0;
    for (i = 0; i < fsm->states.count; i++) {
        int64_t value;
        if (!evaluate_expression(statement->first_child, program->source,
                                 fsm->states.states[i].values, &value, error)) return 0;
        result->checked++;
        if (result->state == SIZE_MAX &&
            ((statement->kind == AST_VERIFY_REACHABLE && value) ||
             (statement->kind == AST_VERIFY_ALWAYS && !value))) result->state = i;
    }
    result->passed = statement->kind == AST_VERIFY_REACHABLE ?
                     result->state != SIZE_MAX : result->state == SIZE_MAX;
    return 1;
}

int verification_witness(const Fsm *fsm, size_t state, char **letters, size_t *length)
{
    size_t cursor = state, n = 0, i;
    char *path = NULL;
    *letters = NULL; *length = 0;
    if (cursor >= fsm->states.count) return 0;
    while (fsm->states.states[cursor].parent != SIZE_MAX) {
        if (++n >= fsm->states.count) return 0;
        cursor = fsm->states.states[cursor].parent;
        if (cursor >= fsm->states.count) return 0;
    }
    if (cursor != 0) return 0;
    if (n) {
#ifdef FSL_VERIFICATION_TESTING
        if (fail_next_allocation || getenv("FSL_TEST_FAIL_WITNESS_ALLOC")) {
            fail_next_allocation = 0; return 0;
        }
#endif
        if (!(path = malloc(n))) return 0;
    }
    cursor = state;
    for (i = n; i > 0; i--) {
        path[i - 1] = fsm->states.states[cursor].incoming;
        cursor = fsm->states.states[cursor].parent;
    }
    *letters = path; *length = n; return 1;
}
