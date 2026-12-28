#include "parser.h"
#include "evaluator.h"
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); failures++; return; } } while (0)

static AstNode *parse(const char *source)
{
    TokenList tokens; LexError lex; ParseError error; AstNode *tree;
    if (!lex_source(source, strlen(source), &tokens, &lex)) { fprintf(stderr, "lex: %s\n", lex.message); return NULL; }
    if (!parse_program(&tokens, &tree, &error)) { fprintf(stderr, "parse: %s\n", error.message); tree = NULL; }
    token_list_free(&tokens);
    return tree;
}

static void transition(void)
{
    const char *source = "machine counter\nreg count : 2..4 = 4\nreg flag : bool = false\n"
        "on a { count = count + 1; flag = count == 2; if flag { count = count - 1 } }\n";
    AstNode *tree = parse(source); SemanticProgram p; SemanticError s; EvalError e;
    int64_t input[2], output[2];
    CHECK(tree != NULL); CHECK(semantic_analyze(tree, source, &p, &s));
    CHECK(p.count == 2 && p.registers[0].initial == 4 && p.registers[1].initial == 0);
    input[0] = 4; input[1] = 0;
    CHECK(evaluate_handler(&p, input, 'a', output, &e));
    CHECK(input[0] == 4 && input[1] == 0 && output[0] == 4 && output[1] == 1);
    CHECK(evaluate_handler(&p, input, 'z', output, &e));
    CHECK(output[0] == 4 && output[1] == 0);
    semantic_free(&p); ast_free(tree);
}

static void boundary_and_short_circuit(void)
{
    const char *source = "machine m\nreg x : 0..9223372036854775807 = 0\n"
        "reg flag : bool = false && (9223372036854775807 + 1 == 0)\n"
        "on a { x = x - 1; if true || (9223372036854775807 + 1 == 0) { flag = true } }\n"
        "on b { x = 9223372036854775807 + 1 }\n";
    AstNode *tree = parse(source); SemanticProgram p; SemanticError s; EvalError e;
    int64_t input[2] = {0, 0}, output[2];
    CHECK(tree != NULL); CHECK(semantic_analyze(tree, source, &p, &s));
    CHECK(evaluate_handler(&p, input, 'a', output, &e));
    CHECK(output[0] == INT64_MAX && output[1] == 1);
    CHECK(!evaluate_handler(&p, input, 'b', output, &e));
    CHECK(strcmp(e.message, "integer overflow in addition") == 0 && e.line == 5);
    semantic_free(&p); ast_free(tree);
}

static void invalid(const char *source, const char *message, size_t line)
{
    AstNode *tree = parse(source); SemanticProgram p; SemanticError e;
    CHECK(tree != NULL);
    if (semantic_analyze(tree, source, &p, &e)) {
        fprintf(stderr, "unexpected semantic success\n"); failures++; semantic_free(&p); ast_free(tree); return;
    }
    if (!e.message || strcmp(e.message, message) || e.line != line) {
        fprintf(stderr, "unexpected error at %zu: %s (expected %zu: %s)\n", e.line, e.message, line, message);
        failures++;
    }
    ast_free(tree);
}

static void errors(void)
{
    invalid("machine m\nreg x : 0..2 = 0\nreg x : bool = true\n", "duplicate register name", 3);
    invalid("machine m\non a { x = 1 }\n", "undeclared register", 2);
    invalid("machine m\nreg x : 3..2 = 3\n", "register lower bound exceeds upper bound", 2);
    invalid("machine m\nreg x : 0..2 = 3\n", "initial value is outside register bounds", 2);
    invalid("machine m\nreg x : bool = 1\n", "initial value has the wrong type", 2);
    invalid("machine m\nreg x : bool = false\non a { x = 1 }\n", "assignment has the wrong type", 3);
    invalid("machine m\non a { }\non a { }\n", "duplicate handler", 3);
    invalid("machine m\non AB { }\n", "handler must be one lowercase letter", 2);
    invalid("machine m\nassert final true\n", "assert final requires a run", 2);
    invalid("machine m\nmatch x /a|/\n", "expected pattern atom", 2);
    invalid("machine m\nmatch x /a/\non a { x = true }\n", "cannot assign to a match register", 3);
    invalid("machine m\nreg x : 0..9223372036854775808 = 0\n", "integer literal is too large", 2);
    invalid("machine m\nreg x : 0..3 = 0\non a { if x { x = 1 } }\n", "if condition must be Boolean", 3);
    invalid("machine m\nreg x : 0..3 = 0\nreg y : 0..3 = x\n", "initial value must not depend on a register", 3);
    invalid("machine m\nreg x : 0..3 = 0\nrun \"\"\nassert final x\n", "assertion must be Boolean", 4);
}

static void constants(void)
{
    const char *source = "machine m\nconst STEP = 1 + 1\nconst ENABLED = STEP == 2\n"
                         "const SKIP = false && (9223372036854775807 + 1 == 0)\n"
                         "reg count : 0..3 = STEP\nreg flag : bool = ENABLED\n"
                         "on a { count = count + STEP; flag = !SKIP }\n";
    AstNode *tree = parse(source); SemanticProgram p; SemanticError s; EvalError e;
    int64_t input[] = {2, 1}, output[2];
    CHECK(tree != NULL); CHECK(semantic_analyze(tree, source, &p, &s));
    CHECK(p.count == 2 && p.registers[0].initial == 2 && p.registers[1].initial == 1);
    CHECK(evaluate_handler(&p, input, 'a', output, &e));
    CHECK(output[0] == 0 && output[1] == 1);
    semantic_free(&p); ast_free(tree);
    invalid("machine m\nconst X = Y\nconst Y = 1\n", "undeclared register", 2);
    invalid("machine m\nreg x : 0..1 = 0\nconst X = x\n", "constant value must not depend on a register", 3);
    invalid("machine m\nconst X = 1\nconst X = 2\n", "duplicate constant or register name", 3);
    invalid("machine m\nconst X = 1\nreg X : bool = true\n", "duplicate constant or register name", 3);
    invalid("machine m\nreg X : bool = true\nconst X = 1\n", "duplicate constant or register name", 3);
    invalid("machine m\nconst X = 1\non a { X = 2 }\n", "cannot assign to a constant", 3);
    invalid("machine m\nconst X = true + 1\n", "arithmetic and ordering require integer operands", 2);
    invalid("machine m\nconst X = 9223372036854775807 + 1\n", "integer overflow in addition", 2);
    invalid("machine m\nreg x : 0..2 = X\nconst X = 1\n", "undeclared register", 2);
}

static void compound_assignment(void)
{
    const char *source = "machine m\nconst STEP = 1\nreg x : 2..4 = 4\n"
                         "on a { x += STEP }\non b { x -= 1 }\non c { x += x }\n";
    AstNode *tree = parse(source); SemanticProgram p; SemanticError s; EvalError e;
    int64_t input[] = {4}, output[1];
    CHECK(tree != NULL); CHECK(semantic_analyze(tree, source, &p, &s));
    CHECK(evaluate_handler(&p, input, 'a', output, &e) && output[0] == 2);
    input[0] = 2;
    CHECK(evaluate_handler(&p, input, 'b', output, &e) && output[0] == 4);
    CHECK(evaluate_handler(&p, input, 'c', output, &e) && output[0] == 4);
    semantic_free(&p); ast_free(tree);
    invalid("machine m\nreg x : bool = true\non a { x += 1 }\n", "compound assignment requires integer operands", 3);
    invalid("machine m\nreg x : 0..3 = 0\non a { x -= true }\n", "compound assignment requires integer operands", 3);
    invalid("machine m\nmatch x /a/\non a { x += 1 }\n", "cannot assign to a match register", 3);
    invalid("machine m\nconst X = 1\non a { X -= 1 }\n", "cannot assign to a constant", 3);
    invalid("machine m\non a { x += 1 }\n", "undeclared register", 2);
    {
        const char *overflow = "machine m\nreg x : 0..9223372036854775807 = 1\non a { x += 9223372036854775807 }\n";
        AstNode *t = parse(overflow); SemanticProgram program; SemanticError error; EvalError eval;
        int64_t in[] = {1}, out[1];
        CHECK(t != NULL && semantic_analyze(t, overflow, &program, &error));
        CHECK(!evaluate_handler(&program, in, 'a', out, &eval));
        CHECK(strcmp(eval.message, "integer overflow in addition") == 0 && eval.line == 3 && eval.column == 10);
        semantic_free(&program); ast_free(t);
    }
}

static void increment_decrement(void)
{
    const char *source = "machine m\nreg x : 2..4 = 4\n"
                         "on a { x++ }\non b { x-- }\non c { x++; x++; x-- }\n";
    AstNode *tree = parse(source); SemanticProgram p; SemanticError s; EvalError e;
    int64_t input[] = {4}, output[1];
    CHECK(tree != NULL); CHECK(semantic_analyze(tree, source, &p, &s));
    CHECK(evaluate_handler(&p, input, 'a', output, &e) && output[0] == 2);
    input[0] = 2;
    CHECK(evaluate_handler(&p, input, 'b', output, &e) && output[0] == 4);
    CHECK(evaluate_handler(&p, input, 'c', output, &e) && output[0] == 3);
    semantic_free(&p); ast_free(tree);
    invalid("machine m\nreg x : bool = true\non a { x++ }\n", "compound assignment requires integer operands", 3);
    invalid("machine m\nmatch x /a/\non a { x-- }\n", "cannot assign to a match register", 3);
    invalid("machine m\nconst X = 1\non a { X++ }\n", "cannot assign to a constant", 3);
    invalid("machine m\non a { x-- }\n", "undeclared register", 2);
    {
        const char *source2 = "machine m\nreg x : 0..9223372036854775807 = 9223372036854775807\non a { x++ }\n";
        AstNode *t = parse(source2); SemanticProgram program; SemanticError error; EvalError eval;
        int64_t in[] = {INT64_MAX}, out[1];
        CHECK(t != NULL && semantic_analyze(t, source2, &program, &error));
        CHECK(!evaluate_handler(&program, in, 'a', out, &eval));
        CHECK(strcmp(eval.message, "integer overflow in addition") == 0 && eval.line == 3 && eval.column == 9);
        semantic_free(&program); ast_free(t);
    }
}

static void arithmetic(void)
{
    const char *source = "machine m\nconst NEG = 0 - 5\nconst REM = NEG % 3\n"
        "const HALF = (3 + 1) / 2\nreg x : 0..9 = HALF\n"
        "on a { x = 1 + 2 * 3 }\non b { x = (1 + 2) * 3 }\n"
        "on c { x = REM }\non d { x = NEG / 3 }\n"
        "on e { x = 8 / 2 / 2 }\non f { if false && (1 / 0 == 0) { x = 1 } }\n"
        "on g { x *= 3; x /= 2; x %= 4 }\non h { x = (3 + 1) / 2 }\n";
    AstNode *tree = parse(source); SemanticProgram p; SemanticError sem; EvalError eval;
    int64_t input[] = {4}, output[1];
    CHECK(tree && semantic_analyze(tree, source, &p, &sem));
    CHECK(p.registers[0].initial == 2);
    CHECK(evaluate_handler(&p, input, 'a', output, &eval) && output[0] == 7);
    CHECK(evaluate_handler(&p, input, 'b', output, &eval) && output[0] == 9);
    CHECK(evaluate_handler(&p, input, 'c', output, &eval) && output[0] == 8);
    CHECK(evaluate_handler(&p, input, 'd', output, &eval) && output[0] == 9);
    CHECK(evaluate_handler(&p, input, 'e', output, &eval) && output[0] == 2);
    CHECK(evaluate_handler(&p, input, 'f', output, &eval) && output[0] == 4);
    CHECK(evaluate_handler(&p, input, 'g', output, &eval) && output[0] == 1);
    CHECK(evaluate_handler(&p, input, 'h', output, &eval) && output[0] == 2);
    semantic_free(&p); ast_free(tree);
    invalid("machine m\nconst X = 1 / 0\n", "division by zero", 2);
    invalid("machine m\nconst X = 1 % 0\n", "remainder by zero", 2);
    invalid("machine m\nconst X = 9223372036854775807 * 2\n", "integer overflow in multiplication", 2);
    invalid("machine m\nconst X = (0 - 9223372036854775807) * 2\n", "integer overflow in multiplication", 2);
    invalid("machine m\nconst X = 2 * (0 - 9223372036854775807)\n", "integer overflow in multiplication", 2);
    invalid("machine m\nconst X = (0 - 3037000500) * (0 - 3037000500)\n", "integer overflow in multiplication", 2);
    invalid("machine m\nconst X = (0 - 9223372036854775807 - 1) * (0 - 1)\n", "integer overflow in multiplication", 2);
    invalid("machine m\nconst X = (0 - 9223372036854775807 - 1) / (0 - 1)\n", "integer overflow in division or remainder", 2);
    invalid("machine m\nconst X = (0 - 9223372036854775807 - 1) % (0 - 1)\n", "integer overflow in division or remainder", 2);
    invalid("machine m\nconst X = true * 2\n", "arithmetic and ordering require integer operands", 2);
    invalid("machine m\nreg x : bool = true\non a { x *= 2 }\n", "compound assignment requires integer operands", 3);
    invalid("machine m\nconst X = 2\non a { X /= 2 }\n", "cannot assign to a constant", 3);
    invalid("machine m\nmatch x /a/\non a { x %= 2 }\n", "cannot assign to a match register", 3);
    {
        const char *source2 = "machine m\nreg x : 0..2 = 0\non a { x /= 0 }\non b { x %= 0 }\n";
        AstNode *t = parse(source2); SemanticProgram program; SemanticError error; EvalError e;
        int64_t in[] = {1}, out[1];
        CHECK(t && semantic_analyze(t, source2, &program, &error));
        CHECK(!evaluate_handler(&program, in, 'a', out, &e) && strcmp(e.message, "division by zero") == 0 && e.line == 3 && e.column == 10);
        CHECK(!evaluate_handler(&program, in, 'b', out, &e) && strcmp(e.message, "remainder by zero") == 0 && e.line == 4 && e.column == 10);
        semantic_free(&program); ast_free(t);
    }
}

static void match_handler(void)
{
    const char *source = "machine m\nmatch seen /a/\non a { if seen { } }\n";
    AstNode *tree = parse(source); SemanticProgram p; SemanticError s; EvalError e;
    int64_t input[] = {1}, output[] = {0};
    CHECK(tree != NULL); CHECK(semantic_analyze(tree, source, &p, &s));
    CHECK(evaluate_handler(&p, input, 'a', output, &e));
    CHECK(output[0] == 1);
    semantic_free(&p); ast_free(tree);
}

static void enums(void)
{
    const char *source = "machine m\nreg engine : {OFF, ON} = OFF\n"
        "reg alarm : {OFF, ON} = OFF\nreg flag : bool = false\n"
        "on a { engine = ON; alarm = OFF; if ON == engine && alarm != ON { flag = true } }\n";
    AstNode *tree = parse(source); SemanticProgram p; SemanticError s; EvalError e;
    int64_t input[] = {0, 0, 0}, output[3];
    CHECK(tree && semantic_analyze(tree, source, &p, &s));
    CHECK(p.registers[0].type == VALUE_ENUM && p.registers[0].enum_count == 2);
    CHECK(evaluate_handler(&p, input, 'a', output, &e));
    CHECK(output[0] == 1 && output[1] == 0 && output[2] == 1);
    semantic_free(&p); ast_free(tree);
    {
        const char *single = "machine m\nreg x : {ONLY,} = ONLY\non a { x = x }\n";
        AstNode *t = parse(single); SemanticProgram program; SemanticError error;
        CHECK(t && semantic_analyze(t, single, &program, &error));
        CHECK(program.registers[0].initial == 0 && program.registers[0].enum_count == 1);
        semantic_free(&program); ast_free(t);
    }
    invalid("machine m\nreg x : {A, A} = A\n", "duplicate enum member", 2);
    invalid("machine m\nreg x : {A} = A\nreg y : {B, B} = B\n", "duplicate enum member", 3);
    invalid("machine m\nreg x : {A} = A\nconst A = 1\n", "enum member conflicts with register or constant", 2);
    invalid("machine m\nreg x : {A} = A\nreg A : bool = true\n", "enum member conflicts with register or constant", 2);
    invalid("machine m\nreg x : {A} = A\non a { x = 1 }\n", "assignment has the wrong type", 3);
    invalid("machine m\nreg x : {A} = A\non a { x = true }\n", "assignment has the wrong type", 3);
    invalid("machine m\nreg x : {A} = B\n", "undeclared register", 2);
    invalid("machine m\nreg x : {A} = A\non a { x = B }\n", "undeclared register", 3);
    invalid("machine m\nreg x : {A} = A\non a { x = x + 1 }\n", "arithmetic and ordering require integer operands", 3);
    invalid("machine m\nreg x : {A} = A\non a { x += 1 }\n", "compound assignment requires integer operands", 3);
    invalid("machine m\nreg x : {A} = A\non a { x-- }\n", "compound assignment requires integer operands", 3);
    invalid("machine m\nreg x : {A} = A\non a { if x == 2 { } }\n", "equality operands must have the same type", 3);
    invalid("machine m\nreg x : {A} = A\nreg y : 0..1 = 0\non a { y = x }\n", "assignment has the wrong type", 4);
    invalid("machine m\nreg x : {A} = A\nreg y : bool = false\non a { y = x }\n", "assignment has the wrong type", 4);
    invalid("machine m\nreg x : {A} = A\non a { x++ }\n", "compound assignment requires integer operands", 3);
    invalid("machine m\nreg x : {A} = A\non a { if x < A { } }\n", "enum member requires a matching domain context", 3);
    invalid("machine m\nreg x : {A} = A\non a { if A == A { } }\n", "enum member requires a matching domain context", 3);
    invalid("machine m\nreg x : {A} = A\nreg y : {A} = A\non a { x = y }\n", "enum assignment has a different domain", 4);
    invalid("machine m\nreg x : {A} = A\nreg y : {A} = A\non a { if x == y { } }\n", "enum operands belong to different domains", 4);
}

int main(void)
{
    transition(); boundary_and_short_circuit(); errors(); constants(); compound_assignment(); increment_decrement(); arithmetic(); match_handler(); enums();
    if (failures) { fprintf(stderr, "%d semantic/evaluator test group(s) failed\n", failures); return 1; }
    puts("PASS: semantic and evaluator unit tests"); return 0;
}
