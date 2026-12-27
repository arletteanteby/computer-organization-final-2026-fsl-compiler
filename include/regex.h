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
void regex_free(Regex *regex);

#endif
