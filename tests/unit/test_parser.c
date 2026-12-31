#include "parser.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); failures++; return; } } while (0)

static AstNode *parse(const char *source, ParseError *error)
{
    TokenList tokens; LexError lex_error; AstNode *root = NULL;
    if (!lex_source(source, strlen(source), &tokens, &lex_error)) {
        fprintf(stderr, "lex error at %zu:%zu: %s\n", lex_error.line, lex_error.column, lex_error.message);
        failures++; return NULL;
    }
    parse_program(&tokens, &root, error);
    token_list_free(&tokens);
    return root;
}

static void valid_turnstile(void)
{
    const char *source =
        "machine turnstile\n\nreg credit : 0..1 = 0\nreg locked : bool = true\n"
        "on c {\n if credit == 1 { locked = false; credit = 0 }\n"
        " else { credit = credit + 1 }\n}\non p { locked = true }\nrun \"ccp\"\n";
    ParseError error; AstNode *root = parse(source, &error);
    const AstNode *name, *reg, *handler;
    CHECK(root != NULL);
    name = root->first_child; reg = name->next_sibling;
    handler = reg->next_sibling->next_sibling;
    CHECK(root->kind == AST_PROGRAM && name->kind == AST_NAME);
    CHECK(reg->kind == AST_REGISTER && !reg->as.reg.is_boolean);
    CHECK(reg->next_sibling->as.reg.is_boolean);
    CHECK(handler->kind == AST_HANDLER && handler->first_child->next_sibling->kind == AST_BLOCK);
    CHECK(handler->first_child->next_sibling->first_child->kind == AST_IF);
    CHECK(handler->next_sibling->next_sibling->kind == AST_RUN);
    ast_free(root);
}

static void expressions_and_print(void)
{
    const char *source = "machine m\non a { x = 1 + 2 - 3 == 0 || !false && true }\n";
    const char *expected =
        "program\n  name: m\n  handler\n    name: a\n    block\n      assignment\n"
        "        name: x\n        binary: ||\n          binary: ==\n"
        "            binary: -\n              binary: +\n                number: 1\n"
        "                number: 2\n              number: 3\n            number: 0\n"
        "          binary: &&\n            unary: !\n              boolean: false\n"
        "            boolean: true\n";
    ParseError error; AstNode *root = parse(source, &error);
    FILE *f; char buffer[2048]; size_t n;
    CHECK(root != NULL);
    f = tmpfile(); CHECK(f != NULL);
    CHECK(ast_print(f, root, source));
    rewind(f); n = fread(buffer, 1, sizeof(buffer)-1, f); buffer[n] = '\0';
    CHECK(strcmp(buffer, expected) == 0);
    fclose(f); ast_free(root);
}

static void nested_and_multiline(void)
{
    const char *source = "\n # introduction\n\n machine m\nmatch code /a(b|c)*/\non a { ;; if (\n"
        " x +\n 1 == 2 &&\n true\n ) { }\n else { x = 1;;; }\n}\n"
        "reg x : 0..9 = 0\nrun \"\"\n repeat 0 { \"a\" repeat 2 { \"bc\" } }\n"
        "assert final x == 0\n";
    ParseError error; AstNode *root = parse(source, &error);
    CHECK(root != NULL);
    CHECK(root->first_child->next_sibling->kind == AST_MATCH);
    CHECK(root->last_child->kind == AST_ASSERT);
    ast_free(root);
}

static void expect_failure(const char *source, const char *message, size_t line)
{
    ParseError error; AstNode *root = parse(source, &error);
    if (root) { ast_free(root); fprintf(stderr, "unexpected parse success\n"); failures++; return; }
    CHECK(error.message != NULL && strcmp(error.message, message) == 0 && error.line == line);
}

static void invalid(void)
{
    expect_failure("machine m\nreg x : {} = A\n", "enum domain requires at least one member", 2);
    expect_failure("machine m\nreg x : {A B} = A\n", "expected ',' or '}' after enum member", 2);
    expect_failure("\n# introduction\nreg x : 0..1 = 0\nmachine m\n", "expected 'machine' as the first declaration", 3);
    expect_failure("machine m\non a { x = }\n", "expected expression", 2);
    expect_failure("machine m\non a { x += }\n", "expected expression", 2);
    expect_failure("machine m\non a { x = x++ }\n", "expected statement separator or '}'", 2);
    expect_failure("machine m\non a { ++x }\n", "expected assignment or 'if'", 2);
    expect_failure("machine m\non a { x++ + 1 }\n", "expected statement separator or '}'", 2);
    expect_failure("machine m\non a { x++ x-- }\n", "expected statement separator or '}'", 2);
    expect_failure("machine m\non a { x = 1 += 2 }\n", "expected statement separator or '}'", 2);
    expect_failure("machine m\non a { x = 1 y = 2 }\n", "expected statement separator or '}'", 2);
    expect_failure("machine m\non a { x = 1\n", "expected '}' to close block", 3);
    expect_failure("machine m\nrun repeat 2 { }\n", "repeat requires at least one item", 2);
    expect_failure("machine m\nrun \"a\"; \"b\"\n", "expected newline after run", 2);
    expect_failure("machine m\nrun \"a\"\"b\"\n", "expected whitespace between run items", 2);
    expect_failure("machine m\nrun repeat 1 { \"a\"\"b\" }\n", "expected whitespace between run items", 2);
    expect_failure("machine m\nrun\n", "run requires at least one item", 3);
    expect_failure("machine m\nrun \"a\"\nrun \"b\"\n", "expected assertion, verification, or end of file", 3);
}

static void enum_declarations(void)
{
    const char *source = "machine m\nreg light : {RED,\n # comment\n GREEN,} = RED\n";
    ParseError error; AstNode *root = parse(source, &error);
    const AstNode *reg, *domain;
    CHECK(root != NULL);
    reg = root->first_child->next_sibling;
    domain = reg->first_child->next_sibling;
    CHECK(reg->as.reg.is_enum && domain->kind == AST_ENUM_DOMAIN);
    CHECK(domain->first_child && domain->first_child->next_sibling);
    CHECK(domain->first_child->next_sibling->as.text.line == 4);
    CHECK(domain->next_sibling->kind == AST_NAME);
    ast_free(root);
}

static void run_boundaries(void)
{
    const char *valid[] = {
        "machine m\nrun \"a\"\nassert final true\n",
        "machine m\r\nrun \"\" repeat 0 { \"a\" repeat 2 { \"b\" } }\r\n# comment\r\nverify always true",
        "machine m\nrun\n \"a\" # note\n repeat 2 { \"b\" }\n\nassert final true",
        "machine m\nrun \"a\" \"b\"",
        "machine m\nrun repeat 1 { \"a\" }\nverify reachable true"
    };
    const char *invalid[] = {
        "machine m\nrun \"a\"assert final true",
        "machine m\nrun \"a\" verify always true",
        "machine m\r\nrun repeat 1 { \"a\" } assert final true\r\n"
    };
    const size_t columns[] = {8, 9, 22};
    size_t i; ParseError error; AstNode *root;
    for (i = 0; i < sizeof(valid) / sizeof(valid[0]); i++) {
        root = parse(valid[i], &error); CHECK(root != NULL); ast_free(root);
    }
    for (i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        root = parse(invalid[i], &error);
        CHECK(root == NULL && error.line == 2 && error.column == columns[i]);
        CHECK(strcmp(error.message, "expected newline after run") == 0);
    }
}

static void verification_statements(void)
{
    const char *source = "machine reachable\nreg always : bool = true\n"
        "verify reachable always\nverify always always\n";
    ParseError error; AstNode *root = parse(source, &error);
    const AstNode *first;
    CHECK(root != NULL);
    first = root->first_child->next_sibling->next_sibling;
    CHECK(first->kind == AST_VERIFY_REACHABLE && first->next_sibling->kind == AST_VERIFY_ALWAYS);
    CHECK(first->as.location.line == 3 && first->first_child->as.text.line == 3);
    ast_free(root);
    expect_failure("machine m\nassert sometimes true\n", "expected 'final' after 'assert'", 2);
    {
        const char *inputs[] = {"assert reachable true", "assert always true", "verify final true", "verify", "verify reachable", "verfy always true"};
        const char *messages[] = {"expected 'final' after 'assert'", "expected 'final' after 'assert'", "expected 'reachable' or 'always' after 'verify'", "expected 'reachable' or 'always' after 'verify'", "expected expression", "expected register, constant, match, handler, run, assertion, or verification"};
        size_t columns[] = {8, 8, 8, 7, 17, 1};
        size_t i; char text[128];
        for (i = 0; i < sizeof(inputs) / sizeof(inputs[0]); i++) {
            snprintf(text, sizeof(text), "machine m\n%s\n", inputs[i]);
            root = parse(text, &error);
            CHECK(root == NULL && error.line == 2 && error.column == columns[i]);
            CHECK(strcmp(error.message, messages[i]) == 0);
        }
    }
}

int main(void)
{
    valid_turnstile(); expressions_and_print(); nested_and_multiline(); enum_declarations(); verification_statements(); run_boundaries(); invalid();
    if (failures) { fprintf(stderr, "%d parser test group(s) failed\n", failures); return 1; }
    puts("PASS: parser unit tests");
    return 0;
}
