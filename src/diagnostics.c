#include "diagnostics.h"
#include <stdint.h>

static const char *category_name(DiagnosticCategory category)
{
    static const char *const names[] = {"lexical error", "syntax error", "semantic error",
        "regex error", "evaluation error", "FSM generation error", "run error",
        "assertion failure", "verification failure", "memory allocation failure",
        "file error", "output error"};
    return (unsigned)category < sizeof(names) / sizeof(names[0]) ? names[category] : "error";
}

void diagnostic_render(FILE *out, const char *path, const char *source, size_t length,
                       size_t line, size_t column, DiagnosticCategory category, const char *message)
{
    size_t start = 0, end, current = 1, target, from, to, i, visual = 0, caret = 0, total, width;
    int left, right;
    if (line && column) fprintf(out, "%s:%zu:%zu: %s: %s\n", path, line, column, category_name(category), message);
    else fprintf(out, "%s: %s: %s\n", path, category_name(category), message);
    if (!source || !line || !column) return;
    while (current < line && start < length) {
        if (source[start++] == '\n') current++;
    }
    if (current != line) return;
    end = start;
    while (end < length && source[end] != '\n') end++;
    if (end < length && end > start && source[end - 1] == '\r') end--;
    if (column - 1 > end - start) return;
    target = start + column - 1;
    /* Calculate display columns before clipping, so tabs retain their source
     * alignment even when the excerpt begins in the middle of a long line. */
    for (i = start; i < end; i++) {
        if (i == target) caret = visual;
        width = source[i] == '\t' ? 8 - visual % 8 : 1;
        if (visual > SIZE_MAX - width) return;
        visual += width;
    }
    total = visual;
    if (target == end) caret = total;
    from = caret > 32 ? caret - 32 : 0;
    to = total - from > 64 ? from + 64 : total;
    left = from != 0; right = to != total;
    fprintf(out, "\n  %zu | ", line);
    if (left) fputs("...", out);
    visual = 0;
    for (i = start; i < end && visual < to; i++) {
        unsigned char c = (unsigned char)source[i];
        size_t j;
        width = c == '\t' ? 8 - visual % 8 : 1;
        for (j = 0; j < width; j++)
            if (visual + j >= from && visual + j < to)
                fputc(c == '\t' ? ' ' : c >= 32 && c < 127 ? c : '?', out);
        visual += width;
    }
    caret = caret - from + (left ? 3 : 0);
    if (right) fputs("...", out);
    fputc('\n', out);
    /* Match the decimal width without storing a formatted copy. */
    { size_t digits = 1, n = line; while (n >= 10) { n /= 10; digits++; }
      fputs("  ", out); while (digits--) fputc(' ', out); fputs(" | ", out); }
    while (caret--) fputc(' ', out);
    fputs("^\n", out);
}
