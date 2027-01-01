#include "semantic.h"
#include "evaluator.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

typedef struct { Token name; ValueType type; int64_t value; } Constant;
typedef struct {
    const char *source; SemanticProgram *program; SemanticError *error; int failed;
    Constant *constants; size_t constant_count;
} Check;

static Token location(const AstNode *n)
{
    if (n->kind == AST_NAME || n->kind == AST_ENUM_VALUE || n->kind == AST_NUMBER || n->kind == AST_BOOLEAN ||
        n->kind == AST_PATTERN || n->kind == AST_STRING) return n->as.text;
    if (n->kind == AST_BINARY || n->kind == AST_UNARY) return n->as.op;
    if (n->kind == AST_REGISTER) return n->as.reg.location;
    return n->as.location;
}

static int fail(Check *c, const AstNode *n, const char *message)
{
    Token t = location(n);
    if (!c->failed) { c->error->line = t.line; c->error->column = t.column; c->error->message = message; }
    c->failed = 1;
    return 0;
}

static int number(Check *c, const AstNode *n, int64_t *value)
{
    size_t i; uint64_t result = 0; Token t = n->as.text;
    for (i = 0; i < t.length; i++) {
        unsigned digit = (unsigned)(c->source[t.offset + i] - '0');
        if (result > ((uint64_t)INT64_MAX - digit) / 10)
            return fail(c, n, "integer literal is too large");
        result = result * 10 + digit;
    }
    *value = (int64_t)result;
    return 1;
}

static int same_name(Check *c, Token a, Token b)
{
    return a.length == b.length && memcmp(c->source + a.offset, c->source + b.offset, a.length) == 0;
}

static Constant *find_constant(Check *c, Token name)
{
    size_t i;
    for (i = 0; i < c->constant_count; i++)
        if (same_name(c, name, c->constants[i].name)) return &c->constants[i];
    return NULL;
}

static int resolve(Check *c, AstNode *n)
{
    size_t i;
    for (i = 0; i < c->program->count; i++) {
        if (same_name(c, n->as.text, c->program->registers[i].name)) {
            n->register_id = i; n->value_type = c->program->registers[i].type; return 1;
        }
    }
    return fail(c, n, "undeclared register");
}

/* An enum register gives an adjacent equality operand its domain. */
static size_t enum_register(Check *c, AstNode *n)
{
    size_t i;
    if (n->kind != AST_NAME) return SIZE_MAX;
    for (i = 0; i < c->program->count; i++)
        if (c->program->registers[i].type == VALUE_ENUM &&
            same_name(c, n->as.text, c->program->registers[i].name)) return i;
    return SIZE_MAX;
}

static int check_expr_expected(Check *c, AstNode *n, size_t expected)
{
    AstNode *left = n->first_child, *right;
    TokenKind op;
    int64_t ignored;
    /* A tree may be analyzed again; resolve substituted names afresh. */
    if (n->kind == AST_CONST_VALUE || n->kind == AST_ENUM_VALUE) n->kind = AST_NAME;
    if (n->kind == AST_NAME) {
        Constant *constant = find_constant(c, n->as.text);
        if (constant) {
            n->kind = AST_CONST_VALUE;
            n->value_type = constant->type;
            n->constant_value = constant->value;
            return 1;
        }
        if (expected != SIZE_MAX) {
            Register *reg = &c->program->registers[expected];
            size_t i;
            for (i = 0; i < reg->enum_count; i++) {
                if (same_name(c, n->as.text, reg->enum_members[i])) {
                    n->kind = AST_ENUM_VALUE; n->value_type = VALUE_ENUM;
                    n->enum_domain = expected; n->constant_value = (int64_t)i;
                    return 1;
                }
            }
        }
        {
            size_t i, j;
            for (i = 0; i < c->program->count; i++) {
                Register *reg = &c->program->registers[i];
                for (j = 0; j < reg->enum_count; j++)
                    if (same_name(c, n->as.text, reg->enum_members[j]))
                        return fail(c, n, "enum member requires a matching domain context");
            }
        }
        if (!resolve(c, n)) return 0;
        if (n->value_type == VALUE_ENUM) n->enum_domain = n->register_id;
        return 1;
    }
    if (n->kind == AST_INTEGER_VALUE) { n->value_type = VALUE_INTEGER; return 1; }
    if (n->kind == AST_NUMBER) { n->value_type = VALUE_INTEGER; return number(c, n, &ignored); }
    if (n->kind == AST_BOOLEAN) { n->value_type = VALUE_BOOLEAN; return 1; }
    if (n->kind == AST_UNARY) {
        if (!check_expr_expected(c, left, SIZE_MAX)) return 0;
        if (left->value_type != VALUE_BOOLEAN) return fail(c, n, "'!' requires a Boolean operand");
        n->value_type = VALUE_BOOLEAN; return 1;
    }
    if (n->kind != AST_BINARY) return fail(c, n, "expected expression");
    right = left->next_sibling;
    op = n->as.op.kind;
    if (op == TOK_EQUAL || op == TOK_NOT_EQUAL) {
        size_t left_domain = enum_register(c, left), right_domain = enum_register(c, right);
        if (!check_expr_expected(c, left, right_domain) ||
            !check_expr_expected(c, right, left_domain)) return 0;
    } else if (!check_expr_expected(c, left, SIZE_MAX) ||
               !check_expr_expected(c, right, SIZE_MAX)) return 0;
    if (op == TOK_AND || op == TOK_OR) {
        if (left->value_type != VALUE_BOOLEAN || right->value_type != VALUE_BOOLEAN)
            return fail(c, n, "logical operators require Boolean operands");
        n->value_type = VALUE_BOOLEAN;
    } else if (op == TOK_EQUAL || op == TOK_NOT_EQUAL) {
        if (left->value_type != right->value_type) return fail(c, n, "equality operands must have the same type");
        if (left->value_type == VALUE_ENUM && left->enum_domain != right->enum_domain)
            return fail(c, n, "enum operands belong to different domains");
        n->value_type = VALUE_BOOLEAN;
    } else {
        if (left->value_type != VALUE_INTEGER || right->value_type != VALUE_INTEGER)
            return fail(c, n, "arithmetic and ordering require integer operands");
        n->value_type = (op == TOK_PLUS || op == TOK_MINUS || op == TOK_STAR ||
                         op == TOK_SLASH || op == TOK_PERCENT) ? VALUE_INTEGER : VALUE_BOOLEAN;
    }
    return 1;
}

static int check_expr(Check *c, AstNode *n)
{
    return check_expr_expected(c, n, SIZE_MAX);
}

static int constant_expr(const AstNode *n)
{
    const AstNode *child;
    if (n->kind == AST_NAME) return 0;
    for (child = n->first_child; child; child = child->next_sibling)
        if (!constant_expr(child)) return 0;
    return 1;
}

/* Replace x += e or x++ with an ordinary assignment after checking types.
 * The assignment owns both new nodes; on failure the original tree is intact. */
static int normalize_update(Check *c, AstNode *assignment)
{
    AstNode *target = assignment->first_child;
    AstNode *expr = target->next_sibling;
    AstNode *binary = calloc(1, sizeof(*binary));
    AstNode *read = calloc(1, sizeof(*read));
    if (!binary || !read) {
        free(binary);
        free(read);
        c->error->category = DIAG_MEMORY;
        return fail(c, assignment, "out of memory while normalizing assignment");
    }
    read->kind = AST_NAME; read->as.text = target->as.text;
    read->register_id = target->register_id; read->value_type = VALUE_INTEGER;
    binary->kind = AST_BINARY; binary->as.op = assignment->update_operator;
    switch (binary->as.op.kind) {
    case TOK_PLUS_ASSIGN: case TOK_INCREMENT: binary->as.op.kind = TOK_PLUS; break;
    case TOK_MINUS_ASSIGN: case TOK_DECREMENT: binary->as.op.kind = TOK_MINUS; break;
    case TOK_STAR_ASSIGN: binary->as.op.kind = TOK_STAR; break;
    case TOK_SLASH_ASSIGN: binary->as.op.kind = TOK_SLASH; break;
    case TOK_PERCENT_ASSIGN: binary->as.op.kind = TOK_PERCENT; break;
    default: free(binary); free(read); return fail(c, assignment, "unknown update operator");
    }
    binary->value_type = VALUE_INTEGER;
    binary->first_child = read; binary->last_child = expr; read->next_sibling = expr;
    target->next_sibling = binary; assignment->last_child = binary;
    assignment->update_operator.kind = TOK_ASSIGN;
    return 1;
}

static int check_block(Check *c, AstNode *block)
{
    AstNode *s;
    for (s = block->first_child; s; s = s->next_sibling) {
        AstNode *first = s->first_child;
        if (s->kind == AST_ASSIGN) {
            AstNode *expr = first->next_sibling;
            if (find_constant(c, first->as.text)) return fail(c, first, "cannot assign to a constant");
            if (!resolve(c, first)) return 0;
            if (c->program->registers[first->register_id].readonly)
                return fail(c, first, "cannot assign to a match register");
            if (!check_expr_expected(c, expr, first->value_type == VALUE_ENUM ? first->register_id : SIZE_MAX)) return 0;
            if (s->update_operator.kind != TOK_ASSIGN) {
                if (first->value_type != VALUE_INTEGER || expr->value_type != VALUE_INTEGER)
                    return fail(c, s, "compound assignment requires integer operands");
                if (!normalize_update(c, s)) return 0;
            } else if (first->value_type != expr->value_type)
                return fail(c, s, "assignment has the wrong type");
            else if (first->value_type == VALUE_ENUM && first->register_id != expr->enum_domain)
                return fail(c, s, "enum assignment has a different domain");
        } else {
            AstNode *body = first->next_sibling, *otherwise = body->next_sibling;
            if (!check_expr(c, first)) return 0;
            if (first->value_type != VALUE_BOOLEAN) return fail(c, first, "if condition must be Boolean");
            if (!check_block(c, body)) return 0;
            if (otherwise && !check_block(c, otherwise->first_child)) return 0;
        }
    }
    return 1;
}

void semantic_free(SemanticProgram *program)
{
    size_t i;
    for (i = 0; i < program->count; i++) {
        regex_free(&program->registers[i].matcher);
        free(program->registers[i].enum_members);
    }
    free(program->registers);
    memset(program, 0, sizeof(*program));
}

int semantic_analyze_with_options(AstNode *tree, const char *source, SemanticProgram *program, SemanticError *error, int minimize)
{
    AstNode *item; size_t capacity = 0, constant_capacity = 0, i; int has_run = 0;
    Check c = {source, program, error, 0, NULL, 0};
    memset(program, 0, sizeof(*program));
    program->source = source;
    error->line = error->column = 1; error->message = NULL; error->category = DIAG_SEMANTIC;
    for (item = tree->first_child->next_sibling; item; item = item->next_sibling)
        if (item->kind == AST_REGISTER || item->kind == AST_MATCH) capacity++;
        else if (item->kind == AST_CONST_DECL) constant_capacity++;
    if (capacity) {
        if (capacity > SIZE_MAX / sizeof(*program->registers) ||
            !(program->registers = calloc(capacity, sizeof(*program->registers)))) {
            c.error->category = DIAG_MEMORY; fail(&c, tree, "out of memory while storing registers"); return 0;
        }
    }
    if (constant_capacity) {
        if (constant_capacity > SIZE_MAX / sizeof(*c.constants) ||
            !(c.constants = calloc(constant_capacity, sizeof(*c.constants)))) {
            c.error->category = DIAG_MEMORY; fail(&c, tree, "out of memory while storing constants");
            semantic_free(program); return 0;
        }
    }
    for (item = tree->first_child->next_sibling; item && !c.failed; item = item->next_sibling) {
        AstNode *name = item->first_child;
        if (item->kind == AST_REGISTER || item->kind == AST_MATCH || item->kind == AST_CONST_DECL) {
            AstNode *previous;
            for (previous = tree->first_child->next_sibling; previous != item; previous = previous->next_sibling) {
                if ((previous->kind == AST_REGISTER || previous->kind == AST_MATCH || previous->kind == AST_CONST_DECL) &&
                    same_name(&c, name->as.text, previous->first_child->as.text)) {
                    fail(&c, name, item->kind == AST_CONST_DECL || previous->kind == AST_CONST_DECL ?
                         "duplicate constant or register name" : "duplicate register name");
                    break;
                }
            }
            if (c.failed) break;
        }
        if (item->kind == AST_REGISTER || item->kind == AST_MATCH) {
            Register *r;
            r = &program->registers[program->count++];
            r->name = name->as.text;
            r->readonly = item->kind == AST_MATCH;
            r->type = r->readonly || item->as.reg.is_boolean ? VALUE_BOOLEAN :
                      item->as.reg.is_enum ? VALUE_ENUM : VALUE_INTEGER;
            name->register_id = program->count - 1; name->value_type = r->type;
            if (r->readonly) {
                Token pattern = name->next_sibling->as.text;
                size_t offset; const char *message; int regex_memory;
                r->high = 1;
                r->matcher_index = program->matcher_count++;
                if (!regex_compile_detailed(source + pattern.offset + 1, pattern.length - 2,
                                   &r->matcher, &offset, &message, &regex_memory)) {
                    c.failed = 1;
                    error->line = pattern.line; error->column = pattern.column + 1 + offset;
                    error->message = message; error->category = regex_memory ? DIAG_MEMORY : DIAG_REGEX; break;
                }
                r->original_matcher_count = r->matcher.count;
                if (minimize) {
                    Regex smaller;
                    if (!regex_minimize(&r->matcher, &smaller)) {
                        c.error->category = DIAG_MEMORY; fail(&c, name->next_sibling, "out of memory while minimizing pattern");
                        break;
                    }
                    regex_free(&r->matcher);
                    r->matcher = smaller;
                }
                r->initial = r->matcher.accepting[0];
            }
            else if (r->type == VALUE_BOOLEAN) r->high = 1;
            else if (r->type == VALUE_ENUM) {
                AstNode *domain = name->next_sibling, *member, *other, *decl;
                for (member = domain->first_child; member; member = member->next_sibling) r->enum_count++;
                if (r->enum_count > (size_t)INT64_MAX || r->enum_count > SIZE_MAX / sizeof(*r->enum_members) ||
                    !(r->enum_members = calloc(r->enum_count, sizeof(*r->enum_members)))) {
                    c.error->category = DIAG_MEMORY; fail(&c, domain, "out of memory while storing enum members"); break;
                }
                i = 0;
                for (member = domain->first_child; member && !c.failed; member = member->next_sibling) {
                    for (other = domain->first_child; other != member; other = other->next_sibling)
                        if (same_name(&c, member->as.text, other->as.text)) {
                            fail(&c, member, "duplicate enum member"); break;
                        }
                    for (decl = tree->first_child->next_sibling; decl && !c.failed; decl = decl->next_sibling)
                        if ((decl->kind == AST_REGISTER || decl->kind == AST_MATCH || decl->kind == AST_CONST_DECL) &&
                            same_name(&c, member->as.text, decl->first_child->as.text))
                            fail(&c, member, "enum member conflicts with register or constant");
                    r->enum_members[i++] = member->as.text;
                }
                r->high = (int64_t)r->enum_count - 1;
            }
            else {
                AstNode *low = name->next_sibling, *high = low->next_sibling;
                if (!number(&c, low, &r->low) || !number(&c, high, &r->high)) break;
                if (r->low > r->high) { fail(&c, low, "register lower bound exceeds upper bound"); break; }
            }
        } else if (item->kind == AST_HANDLER) {
            Token t = name->as.text;
            if (t.length != 1 || source[t.offset] < 'a' || source[t.offset] > 'z')
                { fail(&c, name, "handler must be one lowercase letter"); break; }
            i = (size_t)(source[t.offset] - 'a');
            if (program->handlers[i]) { fail(&c, name, "duplicate handler"); break; }
            program->handlers[i] = item;
        } else if (item->kind == AST_RUN) has_run = 1;
    }
    for (item = tree->first_child->next_sibling; item && !c.failed; item = item->next_sibling) {
        if (item->kind == AST_CONST_DECL) {
            AstNode *name = item->first_child, *init = name->next_sibling;
            EvalError e; int64_t value; Constant *constant;
            if (!check_expr(&c, init)) break;
            if (!constant_expr(init)) { fail(&c, init, "constant value must not depend on a register"); break; }
            if (!evaluate_expression(init, source, NULL, &value, &e)) {
                c.failed = 1;
                error->line = e.line;
                error->column = e.column;
                error->message = e.message;
                error->category = DIAG_EVALUATION;
                break;
            }
            constant = &c.constants[c.constant_count++];
            constant->name = name->as.text; constant->type = (ValueType)init->value_type; constant->value = value;
        } else if (item->kind == AST_REGISTER) {
            AstNode *name = item->first_child, *init = name->next_sibling;
            Register *r = &program->registers[name->register_id];
            EvalError e; int64_t value;
            if (r->type == VALUE_INTEGER) init = init->next_sibling->next_sibling;
            else if (r->type == VALUE_ENUM) init = init->next_sibling;
            if (r->type == VALUE_ENUM && init->kind != AST_NAME && init->kind != AST_ENUM_VALUE) {
                fail(&c, init, "enum initializer must be a member name"); break;
            }
            if (!check_expr_expected(&c, init, r->type == VALUE_ENUM ? name->register_id : SIZE_MAX)) break;
            if (init->value_type != (int)r->type) { fail(&c, init, "initial value has the wrong type"); break; }
            if (r->type == VALUE_ENUM && init->enum_domain != name->register_id) { fail(&c, init, "enum initializer has a different domain"); break; }
            if (!constant_expr(init)) { fail(&c, init, "initial value must not depend on a register"); break; }
            if (!evaluate_expression(init, source, NULL, &value, &e)) {
                c.failed = 1;
                error->line = e.line;
                error->column = e.column;
                error->message = e.message;
                error->category = DIAG_EVALUATION;
                break;
            }
            if (value < r->low || value > r->high) { fail(&c, init, "initial value is outside register bounds"); break; }
            r->initial = value;
        } else if (item->kind == AST_HANDLER) {
            if (!check_block(&c, item->first_child->next_sibling)) break;
        } else if (item->kind == AST_ASSERT || item->kind == AST_VERIFY_REACHABLE || item->kind == AST_VERIFY_ALWAYS) {
            if (item->kind == AST_ASSERT && !has_run) { fail(&c, item, "assert final requires a run"); break; }
            if (!check_expr(&c, item->first_child)) break;
            if (item->first_child->value_type != VALUE_BOOLEAN) {
                fail(&c, item, item->kind == AST_ASSERT ? "assertion must be Boolean" : "verification must be Boolean"); break;
            }
        }
    }
    free(c.constants);
    if (c.failed) { semantic_free(program); return 0; }
    return 1;
}

int semantic_analyze(AstNode *tree, const char *source, SemanticProgram *program, SemanticError *error)
{
    return semantic_analyze_with_options(tree, source, program, error, 0);
}
