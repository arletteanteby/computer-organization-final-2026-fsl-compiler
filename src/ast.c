#include "ast.h"
#include <stdlib.h>

void ast_free(AstNode *node)
{
    while (node) {
        AstNode *next = node->next_sibling;
        ast_free(node->first_child);
        free(node);
        node = next;
    }
}

static const char *kind_name(AstKind kind)
{
    static const char *const names[] = {
        "program", "register", "match", "handler", "run", "assert",
        "block", "else", "assignment", "if", "repeat", "string",
        "name", "number", "boolean", "pattern", "unary", "binary",
        "constant", "constant value", "integer value", "enum domain", "enum value",
        "verify reachable", "verify always"
    };
    return names[kind];
}

static int print_node(FILE *out, const AstNode *node, const char *source, size_t depth)
{
    const AstNode *child;
    const Token *text = node->kind == AST_UNARY || node->kind == AST_BINARY
                      ? &node->as.op : &node->as.text;
    size_t i;
    for (i = 0; i < depth; i++) if (fputs("  ", out) == EOF) return 0;
    if (fputs(kind_name(node->kind), out) == EOF) return 0;
    if (node->kind == AST_REGISTER &&
        fputs(node->as.reg.is_enum ? ": enum" : node->as.reg.is_boolean ? ": bool" : ": integer", out) == EOF) return 0;
    if ((node->kind == AST_NAME || node->kind == AST_ENUM_VALUE || node->kind == AST_NUMBER ||
        node->kind == AST_BOOLEAN || node->kind == AST_STRING || node->kind == AST_PATTERN ||
        node->kind == AST_UNARY || node->kind == AST_BINARY)) {
        if (fputs(": ", out) == EOF ||
            fwrite(source + text->offset, 1, text->length, out) != text->length)
            return 0;
    }
    if (fputc('\n', out) == EOF) return 0;
    for (child = node->first_child; child; child = child->next_sibling)
        if (!print_node(out, child, source, depth + 1)) return 0;
    return 1;
}

int ast_print(FILE *out, const AstNode *node, const char *source)
{
    return print_node(out, node, source, 0);
}
