#ifndef FSL_VERIFICATION_H
#define FSL_VERIFICATION_H

#include "fsm.h"
#include "evaluator.h"

typedef struct {
    int passed;
    size_t state; /* First satisfying/violating state, or SIZE_MAX. */
    size_t checked;
} VerificationResult;

/* Borrows all inputs. A false property is a successful evaluation with
 * passed=0; a zero return reports the evaluator's original error and sets
 * result->state to the failing configuration. */
int verification_check(const AstNode *statement, const SemanticProgram *program,
                       const Fsm *fsm, VerificationResult *result, EvalError *error);
/* Allocate a shortest path of exactly *length bytes, or NULL for state 0.
 * Caller frees *letters; failure leaves it NULL. */
int verification_witness(const Fsm *fsm, size_t state, char **letters, size_t *length);
#ifdef FSL_VERIFICATION_TESTING
void verification_test_fail_next_allocation(void);
#endif

#endif
