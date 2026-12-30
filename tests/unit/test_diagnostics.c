#include "diagnostics.h"
#include <stdio.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

static int check(const char *source, size_t length, size_t line, size_t column, const char *expected)
{
    FILE *file = tmpfile(); char actual[2048]; size_t n;
    if (!file) return 0;
    diagnostic_render(file, "m.fsl", source, length, line, column, DIAG_SYNTAX, "bad");
    rewind(file); n = fread(actual, 1, sizeof(actual) - 1, file); actual[n] = '\0'; fclose(file);
    return strcmp(actual, expected) == 0;
}
int main(void)
{
    CHECK(check("\ta\r\n", 4, 1, 2, "m.fsl:1:2: syntax error: bad\n\n  1 |         a\n    |         ^\n"));
    CHECK(check("\n", 1, 2, 1, "m.fsl:2:1: syntax error: bad\n\n  2 | \n    | ^\n"));
    CHECK(check("abc", 3, 1, 4, "m.fsl:1:4: syntax error: bad\n\n  1 | abc\n    |    ^\n"));
    CHECK(check("a", 1, 2, 1, "m.fsl:2:1: syntax error: bad\n"));
    CHECK(check(NULL, 0, 0, 0, "m.fsl: syntax error: bad\n"));
    {
        char source[101], expected[300];
        memset(source, 'x', 100); source[100] = '\0';
        snprintf(expected, sizeof(expected), "m.fsl:1:51: syntax error: bad\n\n  1 | ...%.*s...\n    | %*s^\n", 64, source, 35, "");
        CHECK(check(source, 100, 1, 51, expected));
    }
    puts("PASS: diagnostic rendering unit tests"); return 0;
}
