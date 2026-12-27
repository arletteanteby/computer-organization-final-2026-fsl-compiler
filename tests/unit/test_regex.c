#include "regex.h"
#include <stdio.h>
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
    puts("PASS: regex unit tests");
    return 0;
}
