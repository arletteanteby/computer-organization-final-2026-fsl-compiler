#ifndef FSL_REGEX_H
#define FSL_REGEX_H

#include <stddef.h>

/* An eager DFA for one whole-input pattern. The caller owns a successful
 * result and releases it with regex_free. No source text is retained. */
typedef struct {
    size_t (*transitions)[26];
    unsigned char *accepting;
    size_t count;
    unsigned char alphabet[26];
} Regex;

/* Pattern excludes slash delimiters. On failure, result is empty and message
 * is static text; offset identifies the offending byte in the pattern. */
int regex_compile(const char *pattern, size_t length, Regex *result,
                  size_t *offset, const char **message);
/* Detailed variant distinguishes resource exhaustion from malformed patterns. */
int regex_compile_detailed(const char *pattern, size_t length, Regex *result,
                           size_t *offset, const char **message, int *memory_error);
/* Borrow original; caller owns a successful, distinct minimized result.
 * Failure leaves result empty and original unchanged. */
int regex_minimize(const Regex *original, Regex *minimized);
#ifdef FSL_REGEX_MINIMIZE_TESTING
/* Fail an allocation after count successful allocations; SIZE_MAX disables. */
void regex_minimize_fail_after(size_t count);
#endif
void regex_free(Regex *regex);

#endif
