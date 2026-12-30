#include "verification.h"
#include <stdint.h>
#include <stdlib.h>

int verification_check(const AstNode *statement, const SemanticProgram *program,
                       const Fsm *fsm, VerificationResult *result, EvalError *error)
{
    size_t i;
    result->state = SIZE_MAX; result->checked = 0; result->passed = 0;
    for (i = 0; i < fsm->states.count; i++) {
        int64_t value;
        if (!evaluate_expression(statement->first_child, program->source,
                                 fsm->states.states[i].values, &value, error)) { result->state = i; return 0; }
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
    return state_store_witness(&fsm->states, state, 0, letters, length);
}
