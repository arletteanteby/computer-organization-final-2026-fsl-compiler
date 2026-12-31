#include "evaluator.h"
#include <limits.h>
#include <string.h>

static int error_at(const AstNode *n, EvalError *error, const char *message)
{
    Token t = n->kind == AST_BINARY || n->kind == AST_UNARY ? n->as.op :
              n->kind == AST_NUMBER || n->kind == AST_NAME || n->kind == AST_BOOLEAN ? n->as.text : n->as.location;
    error->line = t.line;
    error->column = t.column;
    error->message = message;
    return 0;
}

int evaluate_expression(const AstNode *n, const char *source, const int64_t *values,
                        int64_t *result, EvalError *error)
{
    int64_t a, b;
    const AstNode *left;
    TokenKind op;
    size_t i;
    if (n->kind == AST_CONST_VALUE || n->kind == AST_INTEGER_VALUE || n->kind == AST_ENUM_VALUE) { *result = n->constant_value; return 1; }
    if (n->kind == AST_NUMBER) {
        uint64_t value = 0;
        for (i = 0; i < n->as.text.length; i++) {
            unsigned digit = (unsigned)(source[n->as.text.offset + i] - '0');
            if (value > ((uint64_t)INT64_MAX - digit) / 10)
                return error_at(n, error, "integer literal is too large");
            value = value * 10 + digit;
        }
        *result = (int64_t)value; return 1;
    }
    if (n->kind == AST_BOOLEAN) { *result = n->as.text.kind == TOK_TRUE; return 1; }
    if (n->kind == AST_NAME) {
        if (!values) return error_at(n, error, "register value is unavailable");
        *result = values[n->register_id]; return 1;
    }
    left = n->first_child;
    if (!evaluate_expression(left, source, values, &a, error)) return 0;
    if (n->kind == AST_UNARY) { *result = !a; return 1; }
    op = n->as.op.kind;
    if (op == TOK_AND && !a) { *result = 0; return 1; }
    if (op == TOK_OR && a) { *result = 1; return 1; }
    if (!evaluate_expression(left->next_sibling, source, values, &b, error)) return 0;
    switch (op) {
    case TOK_PLUS:
        if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b))
            return error_at(n, error, "integer overflow in addition");
        *result = a + b; return 1;
    case TOK_MINUS:
        if ((b < 0 && a > INT64_MAX + b) || (b > 0 && a < INT64_MIN + b))
            return error_at(n, error, "integer overflow in subtraction");
        *result = a - b; return 1;
    case TOK_STAR:
        if ((a > 0 && b > 0 && a > INT64_MAX / b) ||
            (a > 0 && b < 0 && b < INT64_MIN / a) ||
            (a < 0 && b > 0 && a < INT64_MIN / b) ||
            (a < 0 && b < 0 && a < INT64_MAX / b))
            return error_at(n, error, "integer overflow in multiplication");
        *result = a * b; return 1;
    case TOK_SLASH: case TOK_PERCENT:
        if (b == 0) return error_at(n, error, op == TOK_SLASH ? "division by zero" : "remainder by zero");
        if (a == INT64_MIN && b == -1) return error_at(n, error, "integer overflow in division or remainder");
        *result = op == TOK_SLASH ? a / b : a % b; return 1;
    case TOK_EQUAL: *result = a == b; return 1;
    case TOK_NOT_EQUAL: *result = a != b; return 1;
    case TOK_LESS: *result = a < b; return 1;
    case TOK_LESS_EQUAL: *result = a <= b; return 1;
    case TOK_GREATER: *result = a > b; return 1;
    case TOK_GREATER_EQUAL: *result = a >= b; return 1;
    case TOK_AND: *result = !!b; return 1;
    case TOK_OR: *result = !!b; return 1;
    default: return error_at(n, error, "unknown expression operator");
    }
}

/* Compute (value - low) modulo width without overflowing signed arithmetic. */
static int64_t wrap(int64_t value, int64_t low, int64_t high)
{
    uint64_t width = (uint64_t)high - (uint64_t)low + 1;
    uint64_t remainder;
    if (value >= low) remainder = ((uint64_t)value - (uint64_t)low) % width;
    else {
        uint64_t distance = value < 0 ? (uint64_t)(-(value + 1)) + 1 + (uint64_t)low
                                      : (uint64_t)low - (uint64_t)value;
        remainder = distance % width;
        if (remainder) remainder = width - remainder;
    }
    return (int64_t)((uint64_t)low + remainder);
}

static void emit(EvalObserver observer, void *context, int *failed, const EvalEvent *event)
{
    if (observer && !*failed && !observer(context, event)) *failed = 1;
}

static int execute_block(const SemanticProgram *p, const AstNode *block, int64_t *values, EvalError *error,
                         EvalObserver observer, void *context, int *failed, size_t depth)
{
    const AstNode *statement;
    for (statement = block->first_child; statement; statement = statement->next_sibling) {
        const AstNode *first = statement->first_child;
        int64_t value;
        if (statement->kind == AST_ASSIGN) {
            const Register *reg = &p->registers[first->register_id];
            int64_t before = values[first->register_id];
            EvalEvent event = {0};
            if (!evaluate_expression(first->next_sibling, p->source, values, &value, error)) return 0;
            values[first->register_id] = reg->type == VALUE_INTEGER ? wrap(value, reg->low, reg->high) : value;
            event.kind = EVAL_ASSIGNMENT;
            event.statement = statement;
            event.depth = depth;
            event.register_id = first->register_id;
            event.before = before;
            event.raw = value;
            event.after = values[first->register_id];
            emit(observer, context, failed, &event);
        } else {
            const AstNode *body = first->next_sibling;
            EvalEvent event = {0};
            if (!evaluate_expression(first, p->source, values, &value, error)) return 0;
            event.kind = EVAL_CONDITION;
            event.statement = statement;
            event.depth = depth;
            event.after = !!value;
            event.branch = value ? 1 : body->next_sibling ? 0 : -1;
            emit(observer, context, failed, &event);
            if (value) { if (!execute_block(p, body, values, error, observer, context, failed, depth + 1)) return 0; }
            else if (body->next_sibling && !execute_block(p, body->next_sibling->first_child, values, error, observer, context, failed, depth + 1)) return 0;
        }
    }
    return 1;
}

int evaluate_handler_observed(const SemanticProgram *p, const int64_t *input,
                              char letter, int64_t *output, EvalError *error,
                              EvalObserver observer, void *context, int *observer_failed)
{
    const AstNode *handler;
    error->line = error->column = 1;
    error->message = NULL;
    if (letter < 'a' || letter > 'z') { error->message = "input must be a lowercase letter"; return 0; }
    if (p->count) memcpy(output, input, p->count * sizeof(*output));
    handler = p->handlers[(size_t)(letter - 'a')];
    return !handler || execute_block(p, handler->first_child->next_sibling, output, error,
                                     observer, context, observer_failed, 0);
}

int evaluate_handler(const SemanticProgram *p, const int64_t *input,
                     char letter, int64_t *output, EvalError *error)
{
    int failed = 0;
    return evaluate_handler_observed(p, input, letter, output, error, NULL, NULL, &failed);
}
