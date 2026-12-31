#include "state_store.h"
#include <stdlib.h>
#include <string.h>

void state_store_init(StateStore *store, size_t value_count)
{
    memset(store, 0, sizeof(*store));
    store->value_count = value_count;
}

void state_store_free(StateStore *store)
{
    size_t i;
    for (i = 0; i < store->count; i++) free(store->states[i].values);
    free(store->states);
    memset(store, 0, sizeof(*store));
}

int state_store_find_or_add(StateStore *store, const int64_t *values,
                            size_t parent, char incoming, size_t *id, int *added)
{
    size_t i, j;
    int64_t *copy = NULL;
    for (i = 0; i < store->count; i++) {
        for (j = 0; j < store->value_count; j++)
            if (store->states[i].values[j] != values[j]) break;
        if (j == store->value_count) { *id = i; *added = 0; return 1; }
    }
    if (store->value_count) {
        if (store->value_count > SIZE_MAX / sizeof(*copy)) return 0;
        copy = malloc(store->value_count * sizeof(*copy));
        if (!copy) return 0;
        memcpy(copy, values, store->value_count * sizeof(*copy));
    }
    if (store->count == store->capacity) {
        size_t next;
        StoredState *grown;
        if (store->capacity > SIZE_MAX / 2) { free(copy); return 0; }
        next = store->capacity ? store->capacity * 2 : 8;
        if (next > SIZE_MAX / sizeof(*grown)) { free(copy); return 0; }
        grown = realloc(store->states, next * sizeof(*grown));
        if (!grown) { free(copy); return 0; }
        store->states = grown; store->capacity = next;
    }
    *id = store->count++;
    store->states[*id] = (StoredState){copy, parent, incoming};
    *added = 1;
    return 1;
}

#ifdef FSL_STATE_STORE_TESTING
static int fail_next_allocation;
void state_store_test_fail_next_witness_allocation(void) { fail_next_allocation = 1; }
#endif

int state_store_witness(const StateStore *store, size_t state, char append, char **letters, size_t *length)
{
    size_t cursor = state, n = 0, i;
    char *path = NULL;
    *letters = NULL; *length = 0;
    if (cursor >= store->count) return 0;
    while (store->states[cursor].parent != SIZE_MAX) {
        if (++n >= store->count) return 0;
        cursor = store->states[cursor].parent;
        if (cursor >= store->count) return 0;
    }
    if (cursor != 0) return 0;
    if (append && n == SIZE_MAX) return 0;
    if (n || append) {
#ifdef FSL_STATE_STORE_TESTING
        if (fail_next_allocation || getenv("FSL_TEST_FAIL_WITNESS_ALLOC")) {
            fail_next_allocation = 0; return 0;
        }
#endif
        if (!(path = malloc(n + (append != 0)))) return 0;
    }
    cursor = state;
    for (i = n; i > 0; i--) {
        path[i - 1] = store->states[cursor].incoming;
        cursor = store->states[cursor].parent;
    }
    if (append) path[n++] = append;
    *letters = path; *length = n; return 1;
}
