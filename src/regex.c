#include "regex.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Thompson states have at most two outgoing edges. Symbol -1 means epsilon,
 * 0..25 a letter, and 26 any letter. State indices survive reallocations. */
typedef struct { size_t to[2]; int symbol[2]; unsigned count; } NfaState;
typedef struct { size_t start, end; } Fragment;
typedef struct {
    const char *text; size_t length, pos, error_pos;
    NfaState *states; size_t count, capacity;
    const char *error; unsigned char alphabet[26]; int memory_error;
} Parser;

static void fail(Parser *p, const char *message)
{
    if (!p->error) { p->error = message; p->error_pos = p->pos; }
}

static size_t state(Parser *p)
{
    NfaState *grown; size_t capacity;
    if (p->error) return 0;
    if (p->count == p->capacity) {
        if (p->capacity > SIZE_MAX / 2) { fail(p, "pattern is too large"); return 0; }
        capacity = p->capacity ? p->capacity * 2 : 16;
        if (capacity > SIZE_MAX / sizeof(*grown) ||
            !(grown = realloc(p->states, capacity * sizeof(*grown)))) {
            p->memory_error = 1; fail(p, "out of memory compiling pattern"); return 0;
        }
        p->states = grown; p->capacity = capacity;
    }
    memset(&p->states[p->count], 0, sizeof(*p->states));
    return p->count++;
}

static void edge(Parser *p, size_t from, size_t to, int symbol)
{
    NfaState *s;
    if (p->error) return;
    s = &p->states[from];
    if (s->count == 2) { fail(p, "invalid pattern construction"); return; }
    s->to[s->count] = to; s->symbol[s->count++] = symbol;
}

static Fragment alternate(Parser *p);

static Fragment atom(Parser *p)
{
    Fragment f = {0, 0}; char c;
    if (p->pos == p->length) { fail(p, "expected pattern atom"); return f; }
    c = p->text[p->pos];
    if (c == '(') {
        p->pos++; f = alternate(p);
        if (p->pos == p->length || p->text[p->pos] != ')') fail(p, "expected ')' in pattern");
        else p->pos++;
        return f;
    }
    if (!((c >= 'a' && c <= 'z') || c == '.')) {
        fail(p, "expected pattern atom"); return f;
    }
    p->pos++;
    if (c == '.') memset(p->alphabet, 1, sizeof(p->alphabet));
    else p->alphabet[(size_t)(c - 'a')] = 1;
    f.start = state(p); f.end = state(p);
    edge(p, f.start, f.end, c == '.' ? 26 : c - 'a');
    return f;
}

static Fragment repeated(Parser *p)
{
    Fragment f = atom(p); char op;
    if (p->error || p->pos == p->length) return f;
    op = p->text[p->pos];
    if (op == '*' || op == '+' || op == '?') {
        Fragment wrapped; p->pos++;
        wrapped.start = state(p); wrapped.end = state(p);
        edge(p, wrapped.start, f.start, -1);
        if (op != '+') edge(p, wrapped.start, wrapped.end, -1);
        edge(p, f.end, wrapped.end, -1);
        if (op != '?') edge(p, f.end, f.start, -1);
        f = wrapped;
    }
    return f;
}

static Fragment concatenated(Parser *p)
{
    Fragment f = repeated(p);
    while (!p->error && p->pos < p->length && p->text[p->pos] != ')' && p->text[p->pos] != '|') {
        Fragment next = repeated(p);
        edge(p, f.end, next.start, -1); f.end = next.end;
    }
    return f;
}

static Fragment alternate(Parser *p)
{
    Fragment f = concatenated(p);
    while (!p->error && p->pos < p->length && p->text[p->pos] == '|') {
        Fragment right, joined; p->pos++; right = concatenated(p);
        joined.start = state(p); joined.end = state(p);
        edge(p, joined.start, f.start, -1); edge(p, joined.start, right.start, -1);
        edge(p, f.end, joined.end, -1); edge(p, right.end, joined.end, -1);
        f = joined;
    }
    return f;
}

static void closure(const Parser *p, unsigned char *set)
{
    int changed; size_t i; unsigned j;
    do {
        changed = 0;
        for (i = 0; i < p->count; i++) if (set[i])
            for (j = 0; j < p->states[i].count; j++)
                if (p->states[i].symbol[j] == -1 && !set[p->states[i].to[j]]) {
                    set[p->states[i].to[j]] = 1; changed = 1;
                }
    } while (changed);
}

typedef struct {
    size_t *slots; /* Zero means empty; other values are DFA IDs plus one. */
    size_t capacity, count;
} SubsetTable;

#ifdef FSL_REGEX_TESTING
static size_t subset_test_allocations_before_failure = SIZE_MAX;
static int subset_test_force_collision;
#endif

static uint64_t subset_hash(const unsigned char *set, size_t length)
{
    uint64_t hash = UINT64_C(14695981039346656037);
    size_t i;
#ifdef FSL_REGEX_TESTING
    if (subset_test_force_collision) return UINT64_C(15);
#endif
    for (i = 0; i < length; i++) {
        hash ^= set[i];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

static int subset_find(const SubsetTable *table, unsigned char *const *sets,
                       const unsigned char *candidate, size_t length, size_t *id)
{
    size_t pos, probes;
    if (!table->capacity) return 0;
    pos = (size_t)(subset_hash(candidate, length) % table->capacity);
    for (probes = 0; probes < table->capacity; probes++) {
        size_t entry = table->slots[pos];
        if (!entry) return 0;
        if (memcmp(sets[entry - 1], candidate, length) == 0) { *id = entry - 1; return 1; }
        pos = (pos + 1) % table->capacity;
    }
    return 0;
}

/* The old table remains valid until all IDs have been rehashed. */
static int subset_grow(SubsetTable *table, unsigned char *const *sets, size_t length)
{
    size_t capacity, *slots, i;
    if (table->capacity > SIZE_MAX / 2) return 0;
    capacity = table->capacity ? table->capacity * 2 : 16;
    if (capacity > SIZE_MAX / sizeof(*slots)) return 0;
#ifdef FSL_REGEX_TESTING
    if (subset_test_allocations_before_failure == 0) return 0;
    if (subset_test_allocations_before_failure != SIZE_MAX) subset_test_allocations_before_failure--;
#endif
    slots = calloc(capacity, sizeof(*slots));
    if (!slots) return 0;
    for (i = 0; i < table->capacity; i++) if (table->slots[i]) {
        size_t entry = table->slots[i];
        size_t pos = (size_t)(subset_hash(sets[entry - 1], length) % capacity);
        while (slots[pos]) pos = (pos + 1) % capacity;
        slots[pos] = entry;
    }
    free(table->slots);
    table->slots = slots;
    table->capacity = capacity;
    return 1;
}

/* The caller has already established that this subset is new. */
static int subset_insert(SubsetTable *table, unsigned char *const *sets, size_t length, size_t id)
{
    size_t pos, probes;
    if (id == SIZE_MAX) return 0;
    if (!table->capacity || table->count >= table->capacity - table->capacity / 4)
        if (!subset_grow(table, sets, length)) return 0;
    pos = (size_t)(subset_hash(sets[id], length) % table->capacity);
    for (probes = 0; probes < table->capacity; probes++) {
        if (!table->slots[pos]) { table->slots[pos] = id + 1; table->count++; return 1; }
        pos = (pos + 1) % table->capacity;
    }
    return 0;
}

void regex_free(Regex *regex)
{
    free(regex->transitions); free(regex->accepting); memset(regex, 0, sizeof(*regex));
}

int regex_compile_detailed(const char *pattern, size_t length, Regex *result,
                           size_t *offset, const char **message, int *memory_error)
{
    Parser p = {0}; Fragment f; unsigned char **sets = NULL, *next = NULL;
    SubsetTable table = {0};
    size_t count = 0, capacity = 0, i, j, k; unsigned e; int letter;
    memset(result, 0, sizeof(*result)); *offset = 0; *message = NULL; *memory_error = 0;
    p.text = pattern; p.length = length; f = alternate(&p);
    if (!p.error && p.pos != length) fail(&p, "unexpected character in pattern");
    if (p.error) goto failure;
    next = calloc(p.count, 1);
    if (!next) goto memory;
    next[f.start] = 1; closure(&p, next);
    /* Each subset is independently allocated, so reallocating the pointer
     * array never invalidates the subset currently being expanded. */
    capacity = 8;
    sets = malloc(capacity * sizeof(*sets));
    if (!sets) goto memory;
    sets[0] = next;
    if (!subset_insert(&table, sets, p.count, 0)) goto memory;
    count++; next = NULL;
    for (i = 0; i < count; i++) {
        size_t (*transitions)[26]; unsigned char *accepting;
        if (count > SIZE_MAX / sizeof(*transitions)) goto memory;
        transitions = realloc(result->transitions, count * sizeof(*transitions));
        if (!transitions) goto memory;
        result->transitions = transitions;
        accepting = realloc(result->accepting, count);
        if (!accepting) goto memory;
        result->accepting = accepting; result->accepting[i] = sets[i][f.end];
        for (letter = 0; letter < 26; letter++) {
            next = calloc(p.count, 1); if (!next) goto memory;
            for (j = 0; j < p.count; j++) if (sets[i][j])
                for (e = 0; e < p.states[j].count; e++)
                    if (p.states[j].symbol[e] == letter || p.states[j].symbol[e] == 26)
                        next[p.states[j].to[e]] = 1;
            closure(&p, next);
            if (!subset_find(&table, sets, next, p.count, &k)) {
                k = count;
                if (count == capacity) {
                    unsigned char **grown; size_t n = capacity * 2;
                    if (n < capacity || n > SIZE_MAX / sizeof(*grown) ||
                        !(grown = realloc(sets, n * sizeof(*grown)))) goto memory;
                    sets = grown; capacity = n;
                }
                sets[count] = next;
                if (!subset_insert(&table, sets, p.count, count)) goto memory;
                count++; next = NULL;
            }
            free(next); next = NULL; result->transitions[i][letter] = k;
        }
    }
    result->count = count; memcpy(result->alphabet, p.alphabet, 26);
    for (i = 0; i < count; i++) free(sets[i]);
    free(table.slots);
    free(sets);
    free(p.states);
    return 1;
memory:
    p.memory_error = 1; fail(&p, "out of memory compiling pattern");
failure:
    *offset = p.error_pos; *message = p.error; *memory_error = p.memory_error;
    free(next);
    for (i = 0; i < count; i++) free(sets[i]);
    free(table.slots);
    free(sets);
    free(p.states);
    regex_free(result);
    return 0;
}

int regex_compile(const char *pattern, size_t length, Regex *result,
                  size_t *offset, const char **message)
{
    int memory_error;
    return regex_compile_detailed(pattern, length, result, offset, message, &memory_error);
}
