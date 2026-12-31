/* Include the private table to test probing and failure paths directly. */
#include "../../src/regex.c"
#include <stdio.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

static int table_tests(void)
{
    SubsetTable table = {0};
    unsigned char keys[100][2];
    unsigned char *sets[100];
    size_t i, id;
    for (i = 0; i < 100; i++) {
        keys[i][0] = (unsigned char)i; keys[i][1] = (unsigned char)(i * 7);
        sets[i] = keys[i];
    }
    subset_test_force_collision = 1;
    subset_test_allocations_before_failure = 0;
    CHECK(!subset_insert(&table, sets, 2, 0));
    CHECK(!table.slots && table.capacity == 0 && table.count == 0);
    subset_test_allocations_before_failure = SIZE_MAX;
    CHECK(subset_insert(&table, sets, 2, 0)); /* Empty subset is DFA state 0. */
    CHECK(table.slots[15] == 1 && subset_find(&table, sets, keys[0], 2, &id) && id == 0);
    CHECK(subset_insert(&table, sets, 2, 1));
    CHECK(table.slots[0] == 2 && subset_find(&table, sets, keys[1], 2, &id) && id == 1);
    for (i = 2; i < 12; i++) CHECK(subset_insert(&table, sets, 2, i));
    CHECK(table.capacity == 16 && table.count == 12);
    subset_test_allocations_before_failure = 0;
    CHECK(!subset_insert(&table, sets, 2, 12));
    CHECK(table.capacity == 16 && table.count == 12);
    for (i = 0; i < 12; i++) CHECK(subset_find(&table, sets, keys[i], 2, &id) && id == i);
    CHECK(!subset_find(&table, sets, keys[12], 2, &id));
    subset_test_allocations_before_failure = SIZE_MAX;
    for (i = 12; i < 100; i++) CHECK(subset_insert(&table, sets, 2, i));
    CHECK(table.capacity >= 256 && table.count == 100);
    for (i = 0; i < 100; i++) {
        unsigned char duplicate[2] = {keys[i][0], keys[i][1]};
        CHECK(subset_find(&table, sets, duplicate, 2, &id) && id == i);
    }
    CHECK(!subset_insert(&table, sets, 2, SIZE_MAX));
    free(table.slots);
    {
        size_t full[16]; SubsetTable corrupt = {full, 16, 16};
        for (i = 0; i < 16; i++) full[i] = 1;
        CHECK(!subset_find(&corrupt, sets, keys[1], 2, &id));
    }
    {
        SubsetTable huge = {NULL, SIZE_MAX / 2 + 1, 0};
        CHECK(!subset_grow(&huge, sets, 2));
        CHECK(!huge.slots && huge.capacity == SIZE_MAX / 2 + 1);
    }
    subset_test_force_collision = 0;
    return 0;
}

static int construction_failures(void)
{
    const char *pattern = "(a|b)*a(a|b)(a|b)(a|b)(a|b)(a|b)(a|b)";
    size_t i, offset; const char *message; Regex result, normal; int memory_error;
    subset_test_force_collision = 1;
    for (i = 0; i < 4; i++) {
        subset_test_allocations_before_failure = i;
        CHECK(!regex_compile_detailed(pattern, strlen(pattern), &result, &offset, &message, &memory_error));
        CHECK(memory_error && message && strcmp(message, "out of memory compiling pattern") == 0);
        CHECK(!result.transitions && !result.accepting && result.count == 0);
        regex_free(&result);
    }
    subset_test_allocations_before_failure = SIZE_MAX;
    CHECK(regex_compile_detailed(pattern, strlen(pattern), &result, &offset, &message, &memory_error));
    CHECK(result.count > 48 && !memory_error);
    subset_test_force_collision = 0;
    CHECK(regex_compile(pattern, strlen(pattern), &normal, &offset, &message));
    CHECK(result.count == normal.count);
    CHECK(memcmp(result.accepting, normal.accepting, result.count) == 0);
    CHECK(memcmp(result.transitions, normal.transitions, result.count * sizeof(*result.transitions)) == 0);
    CHECK(memcmp(result.alphabet, normal.alphabet, sizeof(result.alphabet)) == 0);
    regex_free(&normal); regex_free(&result);
    return 0;
}

int main(void)
{
    CHECK(table_tests() == 0);
    CHECK(construction_failures() == 0);
    puts("PASS: regex subset hash table and allocation failures"); return 0;
}
