#ifndef FSL_STATE_STORE_H
#define FSL_STATE_STORE_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    int64_t *values; /* Owned by the store; visible registers followed by matcher IDs. */
    size_t parent;   /* SIZE_MAX for the initial state. */
    char incoming;
} StoredState;

typedef struct {
    StoredState *states;
    size_t count, capacity, value_count;
} StateStore;

/* Caller frees letters. Append is zero or one triggering letter. */
int state_store_witness(const StateStore *store, size_t state, char append,
                        char **letters, size_t *length);
#ifdef FSL_STATE_STORE_TESTING
void state_store_test_fail_next_witness_allocation(void);
#endif
void state_store_init(StateStore *store, size_t value_count);
void state_store_free(StateStore *store);
/* Finds a matching state or copies values into a new one. IDs remain stable;
 * pointers into the states array must not be kept across insertion. Returns
 * zero on allocation failure, leaving the store unchanged. */
int state_store_find_or_add(StateStore *store, const int64_t *values,
                            size_t parent, char incoming, size_t *id, int *added);

#endif
