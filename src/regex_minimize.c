#include "regex.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef FSL_REGEX_MINIMIZE_TESTING
static size_t allocations_before_failure = SIZE_MAX;
void regex_minimize_fail_after(size_t count) { allocations_before_failure = count; }
#endif

static void *allocate(size_t count, size_t size)
{
    if (size && count > SIZE_MAX / size) return NULL;
#ifdef FSL_REGEX_MINIMIZE_TESTING
    if (allocations_before_failure == 0) return NULL;
    if (allocations_before_failure != SIZE_MAX) allocations_before_failure--;
#endif
    return malloc(count * size);
}

/* Two states stay together only if their old blocks and all 26 destination
 * blocks agree. Comparing the old block prevents a split from being undone. */
static int same_signature(const Regex *r, size_t a, size_t b, const size_t *blocks)
{
    size_t letter;
    if (blocks[a] != blocks[b]) return 0;
    for (letter = 0; letter < 26; letter++)
        if (blocks[r->transitions[a][letter]] != blocks[r->transitions[b][letter]]) return 0;
    return 1;
}

int regex_minimize(const Regex *original, Regex *minimized)
{
    size_t *queue = NULL, *blocks = NULL, *next = NULL, *representative = NULL, *ids = NULL;
    size_t n = original->count, reachable = 0, i, j, letter, block_count, new_count, head;
    int have_accepting = 0, have_rejecting = 0;
    memset(minimized, 0, sizeof(*minimized));
    if (!n || !original->transitions || !original->accepting) return 0;
    queue = allocate(n, sizeof(*queue));
    blocks = allocate(n, sizeof(*blocks));
    next = allocate(n, sizeof(*next));
    representative = allocate(n, sizeof(*representative));
    ids = allocate(n, sizeof(*ids));
    if (!queue || !blocks || !next || !representative || !ids) goto fail;
    for (i = 0; i < n; i++) blocks[i] = SIZE_MAX;
    queue[reachable++] = 0; blocks[0] = 0;
    for (head = 0; head < reachable; head++) {
        size_t s = queue[head];
        for (letter = 0; letter < 26; letter++) {
            size_t target = original->transitions[s][letter];
            if (target >= n) goto fail;
            if (blocks[target] == SIZE_MAX) { blocks[target] = 0; queue[reachable++] = target; }
        }
    }
    for (i = 0; i < reachable; i++) {
        size_t s = queue[i];
        if (original->accepting[s]) { blocks[s] = 1; have_accepting = 1; }
        else { blocks[s] = 0; have_rejecting = 1; }
    }
    block_count = (size_t)have_accepting + (size_t)have_rejecting;
    /* Labels are arbitrary, so accepting-only DFAs may initially use 1. */
    do {
        new_count = 0;
        for (i = 0; i < reachable; i++) {
            size_t s = queue[i];
            for (j = 0; j < new_count; j++)
                if (same_signature(original, s, representative[j], blocks)) break;
            if (j == new_count) representative[new_count++] = s;
            next[s] = j;
        }
        for (i = 0; i < reachable; i++) blocks[queue[i]] = next[queue[i]];
        if (new_count == block_count) break;
        block_count = new_count;
    } while (1);
    block_count = new_count;
    for (i = 0; i < block_count; i++) ids[i] = SIZE_MAX;
    /* Representatives are from the last refinement. BFS numbers quotient
     * states deterministically, starting with the original start block. */
    head = 0; new_count = 1; queue[0] = blocks[0]; ids[blocks[0]] = 0;
    while (head < new_count) {
        size_t block = queue[head++], s = representative[block];
        for (letter = 0; letter < 26; letter++) {
            size_t target = blocks[original->transitions[s][letter]];
            if (ids[target] == SIZE_MAX) { ids[target] = new_count; queue[new_count++] = target; }
        }
    }
    minimized->transitions = allocate(block_count, sizeof(*minimized->transitions));
    minimized->accepting = allocate(block_count, sizeof(*minimized->accepting));
    if (!minimized->transitions || !minimized->accepting) goto fail;
    minimized->count = block_count;
    memcpy(minimized->alphabet, original->alphabet, sizeof(minimized->alphabet));
    for (i = 0; i < block_count; i++) {
        size_t block = queue[i], s = representative[block];
        minimized->accepting[i] = original->accepting[s];
        for (letter = 0; letter < 26; letter++)
            minimized->transitions[i][letter] = ids[blocks[original->transitions[s][letter]]];
    }
    free(queue);
    free(blocks);
    free(next);
    free(representative);
    free(ids);
    return 1;
fail:
    free(queue);
    free(blocks);
    free(next);
    free(representative);
    free(ids);
    regex_free(minimized);
    return 0;
}
