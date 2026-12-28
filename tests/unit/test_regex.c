#include "regex.h"
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static int matches(const Regex *r, const char *input)
{
    size_t state = 0;
    while (*input) state = r->transitions[state][(size_t)(*input++ - 'a')];
    return r->accepting[state];
}

static void check_pattern(const char *pattern, const char *yes, const char *no)
{
    Regex r; size_t offset; const char *message;
    CHECK(regex_compile(pattern, strlen(pattern), &r, &offset, &message));
    CHECK(matches(&r, yes)); CHECK(!matches(&r, no));
    regex_free(&r);
}

/* Visit every reachable pair, proving equal acceptance for every input. */
static void equivalent(const Regex *a, const Regex *b)
{
    size_t total = a->count * b->count, head = 0, tail = 0, letter;
    size_t *queue = malloc(total * sizeof(*queue));
    unsigned char *seen = calloc(total, 1);
    CHECK(queue && seen); queue[tail++] = 0; seen[0] = 1;
    while (head < tail) {
        size_t pair = queue[head++], x = pair / b->count, y = pair % b->count;
        CHECK(!!a->accepting[x] == !!b->accepting[y]);
        for (letter = 0; letter < 26; letter++) {
            size_t nx = a->transitions[x][letter], ny = b->transitions[y][letter];
            size_t next;
            CHECK(nx < a->count && ny < b->count);
            next = nx * b->count + ny;
            if (!seen[next]) { seen[next] = 1; queue[tail++] = next; }
        }
    }
    free(queue); free(seen);
}

static void minimize_patterns(void)
{
    const char *patterns[] = {"a|b", "a", "a*", "(ab|c)+", ".*", ".*(a|b)", ".*abc", "a.b?"};
    size_t i, offset; const char *message;
    for (i = 0; i < sizeof(patterns) / sizeof(patterns[0]); i++) {
        Regex original, result, again;
        CHECK(regex_compile(patterns[i], strlen(patterns[i]), &original, &offset, &message));
        CHECK(regex_minimize(&original, &result));
        CHECK(result.count <= original.count && result.accepting[0] == original.accepting[0]);
        CHECK(memcmp(original.alphabet, result.alphabet, 26) == 0);
        equivalent(&original, &result);
        CHECK(regex_minimize(&original, &again));
        CHECK(again.count == result.count);
        CHECK(memcmp(again.accepting, result.accepting, result.count) == 0);
        CHECK(memcmp(again.transitions, result.transitions, result.count * sizeof(*result.transitions)) == 0);
        if (i == 0) CHECK(result.count == 3 && result.count < original.count);
        if (i == 1) CHECK(result.count == 3 && result.count == original.count);
        if (i == 6) CHECK(result.count == 4);
        regex_free(&again); regex_free(&result); regex_free(&original);
    }
}

static void constructed_dfas(void)
{
    size_t transitions[5][26]; unsigned char accept[5];
    Regex input = {transitions, accept, 5, {0}}, result; size_t i, c;
    /* Two equivalent rejecting and two equivalent accepting reachable states;
     * state 4 is unreachable. */
    for (i = 0; i < 5; i++) for (c = 0; c < 26; c++) transitions[i][c] = i;
    accept[0] = accept[1] = accept[4] = 0; accept[2] = accept[3] = 1;
    transitions[0][0] = 1; transitions[0][1] = 2;
    transitions[1][0] = 0; transitions[1][1] = 3;
    transitions[2][0] = 3; transitions[3][0] = 2;
    CHECK(regex_minimize(&input, &result)); CHECK(result.count == 2); equivalent(&input, &result); regex_free(&result);
    for (i = 0; i < 5; i++) accept[i] = 1;
    CHECK(regex_minimize(&input, &result)); CHECK(result.count == 1 && result.accepting[0]); equivalent(&input, &result); regex_free(&result);
    for (i = 0; i < 5; i++) accept[i] = 0;
    CHECK(regex_minimize(&input, &result)); CHECK(result.count == 1 && !result.accepting[0]); equivalent(&input, &result); regex_free(&result);
    for (c = 0; c < 26; c++) transitions[0][c] = 0;
    input.count = 1; accept[0] = 1;
    CHECK(regex_minimize(&input, &result)); CHECK(result.count == 1 && result.accepting[0]); equivalent(&input, &result); regex_free(&result);
}

static void allocation_failures(void)
{
    Regex input, output; size_t i, offset; const char *message;
    CHECK(regex_compile("a|b", 3, &input, &offset, &message));
    for (i = 0; i < 7; i++) {
        regex_minimize_fail_after(i);
        CHECK(!regex_minimize(&input, &output));
        CHECK(output.count == 0 && !output.transitions && !output.accepting);
        CHECK(matches(&input, "a") && !matches(&input, "c"));
        regex_free(&output);
    }
    regex_minimize_fail_after(SIZE_MAX);
    CHECK(regex_minimize(&input, &output)); equivalent(&input, &output);
    regex_free(&output); regex_free(&input);
}

int main(void)
{
    const char *invalid[] = {"", "(", ")", "a|", "|a", "a**", "()", "A", "a b"};
    Regex r; size_t i, offset; const char *message;
    check_pattern("a", "a", "aa");
    check_pattern("a*", "", "b");
    check_pattern("a+", "aaa", "");
    check_pattern("ab?", "a", "abb");
    check_pattern("(ab|c)+", "abcab", "ac");
    check_pattern(".*abc", "zzabc", "abcz");
    CHECK(regex_compile("a.b", 3, &r, &offset, &message));
    for (i = 0; i < 26; i++) CHECK(r.alphabet[i]);
    CHECK(matches(&r, "azb")); regex_free(&r);
    CHECK(regex_compile("ab", 2, &r, &offset, &message));
    CHECK(r.alphabet[0] && r.alphabet[1] && !r.alphabet[2]); regex_free(&r);
    for (i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        CHECK(!regex_compile(invalid[i], strlen(invalid[i]), &r, &offset, &message));
        CHECK(message != NULL && offset <= strlen(invalid[i]));
        regex_free(&r);
    }
    minimize_patterns(); constructed_dfas(); allocation_failures();
    puts("PASS: regex unit tests");
    return 0;
}
