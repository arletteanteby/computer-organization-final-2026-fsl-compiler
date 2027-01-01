#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "diagnostics.h"

static int fail_allocation;
static DiagnosticCategory reported_category;
static const char *reported_message;
static void *test_realloc(void *ptr, size_t size);
static int test_fclose(FILE *file);
static void test_diagnostic(FILE *out, const char *path, const char *source,
                            size_t length, size_t line, size_t column,
                            DiagnosticCategory category, const char *message);

#define realloc test_realloc
#define fclose test_fclose
#define diagnostic_render test_diagnostic
#define main compiler_main
#include "../../src/main.c"
#undef main
#undef diagnostic_render
#undef fclose
#undef realloc

static void *test_realloc(void *ptr, size_t size)
{
    return fail_allocation ? NULL : realloc(ptr, size);
}

static int test_fclose(FILE *file)
{
    (void)fclose(file);
    return EOF;
}

static void test_diagnostic(FILE *out, const char *path, const char *source,
                            size_t length, size_t line, size_t column,
                            DiagnosticCategory category, const char *message)
{
    (void)out; (void)path; (void)source; (void)length; (void)line; (void)column;
    reported_category = category;
    reported_message = message;
}

int main(void)
{
    char *args[] = {"fslc", "examples/desert.fsl", NULL};
    fail_allocation = 1;
    if (compiler_main(2, args) == 0 || reported_category != DIAG_MEMORY ||
        strcmp(reported_message, "out of memory while reading source") != 0)
        return 1;
    fail_allocation = 0;
    if (compiler_main(2, args) == 0 || reported_category != DIAG_FILE ||
        strcmp(reported_message, "cannot read source") != 0)
        return 1;
    puts("PASS: primary source failure preserved on close failure");
    return 0;
}
