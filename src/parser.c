#include "parser.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    const TokenList *tokens;
    size_t pos;
    ParseError *error;
    AstNode *allocated;
    int failed;
    unsigned parentheses;
} Parser;

static const Token *current(const Parser *p) { return &p->tokens->items[p->pos]; }
static int is(const Parser *p, TokenKind kind) { return current(p)->kind == kind; }
static Token take(Parser *p) { return p->tokens->items[p->pos++]; }

static int contextual(const Parser *p, const char *word)
{
    const Token *t = current(p); size_t n = strlen(word);
    return t->kind == TOK_IDENTIFIER && t->length == n &&
           memcmp(p->tokens->source + t->offset, word, n) == 0;
}

static void fail(Parser *p, const char *message)
{
    const Token *t = current(p);
    if (p->failed) return;
    p->failed = 1;
    p->error->offset = t->offset;
    p->error->line = t->line;
    p->error->column = t->column;
    p->error->message = message;
}

static Token expect(Parser *p, TokenKind kind, const char *message)
{
    Token t = *current(p);
    if (is(p, kind) || (kind == TOK_IDENTIFIER && is(p, TOK_CONST))) return take(p);
    fail(p, message);
    return t;
}

static void newlines(Parser *p) { while (is(p, TOK_NEWLINE)) take(p); }

static void require_item_gap(Parser *p, size_t previous_end)
{
    if ((is(p, TOK_STRING) || is(p, TOK_REPEAT)) && current(p)->offset == previous_end)
        fail(p, "expected whitespace between run items");
}

static AstNode *node(Parser *p, AstKind kind, Token token)
{
    AstNode *n = calloc(1, sizeof(*n));
    if (!n) { if (!p->failed) p->error->category = DIAG_MEMORY; fail(p, "out of memory while building syntax tree"); return NULL; }
    n->kind = kind;
    if (kind == AST_UNARY || kind == AST_BINARY) n->as.op = token;
    else if (kind == AST_NAME || kind == AST_NUMBER || kind == AST_BOOLEAN ||
             kind == AST_STRING || kind == AST_PATTERN) n->as.text = token;
    else if (kind == AST_REGISTER) n->as.reg.location = token;
    else n->as.location = token;
    n->allocation_next = p->allocated;
    p->allocated = n;
    return n;
}

static void add(AstNode *parent, AstNode *child)
{
    if (!parent || !child) return;
    if (parent->last_child) parent->last_child->next_sibling = child;
    else parent->first_child = child;
    parent->last_child = child;
}

static AstNode *atom(Parser *p, AstKind kind, TokenKind expected, const char *message)
{
    Token t = expect(p, expected, message);
    return p->failed ? NULL : node(p, kind, t);
}

static AstNode *expression(Parser *p, int min_precedence);

static int precedence(TokenKind kind)
{
    switch (kind) {
    case TOK_OR: return 1;
    case TOK_AND: return 2;
    case TOK_EQUAL: case TOK_NOT_EQUAL: return 3;
    case TOK_LESS: case TOK_LESS_EQUAL: case TOK_GREATER: case TOK_GREATER_EQUAL: return 4;
    case TOK_PLUS: case TOK_MINUS: return 5;
    case TOK_STAR: case TOK_SLASH: case TOK_PERCENT: return 6;
    default: return 0;
    }
}

static AstNode *primary(Parser *p)
{
    Token t = *current(p);
    AstNode *n;
    if (is(p, TOK_NOT)) {
        take(p); newlines(p);
        n = node(p, AST_UNARY, t);
        add(n, primary(p));
        return n;
    }
    if (is(p, TOK_LPAREN)) {
        take(p); p->parentheses++; newlines(p);
        n = expression(p, 1);
        newlines(p);
        expect(p, TOK_RPAREN, "expected ')' after expression");
        p->parentheses--;
        return n;
    }
    if (is(p, TOK_IDENTIFIER) || is(p, TOK_CONST)) { take(p); return node(p, AST_NAME, t); }
    if (is(p, TOK_NUMBER)) { take(p); return node(p, AST_NUMBER, t); }
    if (is(p, TOK_TRUE) || is(p, TOK_FALSE)) { take(p); return node(p, AST_BOOLEAN, t); }
    fail(p, "expected expression");
    return NULL;
}

static AstNode *expression(Parser *p, int min_precedence)
{
    AstNode *left = primary(p);
    while (!p->failed) {
        int level;
        Token op;
        AstNode *binary;
        if (p->parentheses) newlines(p);
        level = precedence(current(p)->kind);
        if (level < min_precedence) break;
        op = take(p);
        newlines(p);
        binary = node(p, AST_BINARY, op);
        add(binary, left);
        add(binary, expression(p, level + 1));
        left = binary;
    }
    return left;
}

/* Capture the last consumed non-newline token before normalization. */
static void statement_span(Parser *p, AstNode *n, Token start)
{
    size_t pos = p->pos;
    if (!n || p->failed) return;
    while (pos && p->tokens->items[pos - 1].kind == TOK_NEWLINE) pos--;
    if (pos) {
        Token end = p->tokens->items[pos - 1];
        n->source_offset = start.offset;
        n->source_length = end.offset + end.length - start.offset;
    }
}

static AstNode *block(Parser *p);

static AstNode *statement(Parser *p)
{
    Token start = *current(p);
    AstNode *n;
    if (is(p, TOK_IF)) {
        size_t saved;
        take(p);
        n = node(p, AST_IF, start);
        add(n, expression(p, 1));
        statement_span(p, n, start);
        add(n, block(p));
        saved = p->pos;
        newlines(p);
        if (is(p, TOK_ELSE)) {
            Token otherwise = take(p);
            AstNode *e = node(p, AST_ELSE, otherwise);
            add(e, block(p));
            add(n, e);
        } else p->pos = saved;
        return n;
    }
    if (is(p, TOK_IDENTIFIER) || is(p, TOK_CONST)) {
        n = node(p, AST_ASSIGN, start);
        add(n, atom(p, AST_NAME, TOK_IDENTIFIER, "expected assignment target"));
        if (is(p, TOK_INCREMENT) || is(p, TOK_DECREMENT)) {
            Token op = take(p);
            AstNode *one = node(p, AST_INTEGER_VALUE, op);
            if (n) n->update_operator = op;
            if (one) one->constant_value = 1;
            add(n, one);
        } else {
            if (is(p, TOK_ASSIGN) || is(p, TOK_PLUS_ASSIGN) || is(p, TOK_MINUS_ASSIGN) ||
                is(p, TOK_STAR_ASSIGN) || is(p, TOK_SLASH_ASSIGN) || is(p, TOK_PERCENT_ASSIGN)) {
                Token op = take(p);
                if (n) n->update_operator = op;
            } else fail(p, "expected assignment operator");
            if (!p->failed) add(n, expression(p, 1));
        }
        statement_span(p, n, start);
        return n;
    }
    fail(p, "expected assignment or 'if'");
    return NULL;
}

static AstNode *block(Parser *p)
{
    Token start = expect(p, TOK_LBRACE, "expected '{' to start block");
    AstNode *n = p->failed ? NULL : node(p, AST_BLOCK, start);
    while (!p->failed && !is(p, TOK_RBRACE) && !is(p, TOK_EOF)) {
        while (is(p, TOK_NEWLINE) || is(p, TOK_SEMICOLON)) take(p);
        if (is(p, TOK_RBRACE) || is(p, TOK_EOF)) break;
        add(n, statement(p));
        if (!p->failed && !is(p, TOK_NEWLINE) && !is(p, TOK_SEMICOLON) && !is(p, TOK_RBRACE))
            fail(p, "expected statement separator or '}'");
    }
    if (!p->failed) expect(p, TOK_RBRACE, "expected '}' to close block");
    return n;
}

static AstNode *register_decl(Parser *p)
{
    Token start = take(p);
    AstNode *n = node(p, AST_REGISTER, start);
    add(n, atom(p, AST_NAME, TOK_IDENTIFIER, "expected register name"));
    expect(p, TOK_COLON, "expected ':' after register name");
    if (is(p, TOK_BOOL)) {
        take(p);
        if (n) n->as.reg.is_boolean = 1;
    } else if (is(p, TOK_LBRACE)) {
        AstNode *domain = node(p, AST_ENUM_DOMAIN, take(p));
        if (n) n->as.reg.is_enum = 1;
        add(n, domain);
        newlines(p);
        if (is(p, TOK_RBRACE)) fail(p, "enum domain requires at least one member");
        while (!p->failed) {
            add(domain, atom(p, AST_NAME, TOK_IDENTIFIER, "expected enum member"));
            newlines(p);
            if (!is(p, TOK_COMMA)) break;
            take(p); newlines(p);
            if (is(p, TOK_RBRACE)) break;
        }
        if (!p->failed) expect(p, TOK_RBRACE, "expected ',' or '}' after enum member");
    } else {
        add(n, atom(p, AST_NUMBER, TOK_NUMBER, "expected lower bound"));
        expect(p, TOK_RANGE, "expected '..' in register range");
        add(n, atom(p, AST_NUMBER, TOK_NUMBER, "expected upper bound"));
    }
    expect(p, TOK_ASSIGN, "expected '=' before initial value");
    if (!p->failed) add(n, expression(p, 1));
    return n;
}

static AstNode *declaration(Parser *p)
{
    Token start = *current(p);
    AstNode *n;
    if (is(p, TOK_REG)) return register_decl(p);
    if (is(p, TOK_CONST)) {
        take(p); n = node(p, AST_CONST_DECL, start);
        add(n, atom(p, AST_NAME, TOK_IDENTIFIER, "expected constant name"));
        expect(p, TOK_ASSIGN, "expected '=' before constant value");
        if (!p->failed) add(n, expression(p, 1));
        return n;
    }
    if (is(p, TOK_MATCH)) {
        take(p); n = node(p, AST_MATCH, start);
        add(n, atom(p, AST_NAME, TOK_IDENTIFIER, "expected match name"));
        add(n, atom(p, AST_PATTERN, TOK_PATTERN, "expected match pattern"));
        return n;
    }
    if (is(p, TOK_ON)) {
        take(p); n = node(p, AST_HANDLER, start);
        add(n, atom(p, AST_NAME, TOK_IDENTIFIER, "expected handler letter"));
        if (!p->failed) add(n, block(p));
        return n;
    }
    fail(p, "expected register, constant, match, handler, run, assertion, or verification");
    return NULL;
}

static AstNode *run_item(Parser *p)
{
    Token start = *current(p);
    AstNode *n;
    if (is(p, TOK_STRING)) { take(p); return node(p, AST_STRING, start); }
    if (!is(p, TOK_REPEAT)) { fail(p, "expected run item"); return NULL; }
    take(p); n = node(p, AST_REPEAT, start);
    add(n, atom(p, AST_NUMBER, TOK_NUMBER, "expected repeat count"));
    expect(p, TOK_LBRACE, "expected '{' after repeat count");
    newlines(p);
    if (is(p, TOK_RBRACE)) fail(p, "repeat requires at least one item");
    while (!p->failed && (is(p, TOK_STRING) || is(p, TOK_REPEAT))) {
        size_t end;
        add(n, run_item(p));
        end = p->tokens->items[p->pos - 1].offset + p->tokens->items[p->pos - 1].length;
        newlines(p);
        if (!p->failed) require_item_gap(p, end);
    }
    if (!p->failed) expect(p, TOK_RBRACE, "expected '}' after repeat items");
    return n;
}

int parse_program(const TokenList *tokens, AstNode **root, ParseError *error)
{
    Parser p = {tokens, 0, error, NULL, 0, 0};
    AstNode *program;
    Token start;
    int phase = 0;
    *root = NULL;
    error->message = NULL; error->offset = 0; error->line = error->column = 1; error->category = DIAG_SYNTAX;
    newlines(&p);
    start = expect(&p, TOK_MACHINE, "expected 'machine' as the first declaration");
    program = node(&p, AST_PROGRAM, start);
    add(program, atom(&p, AST_NAME, TOK_IDENTIFIER, "expected machine name"));
    if (!p.failed && !is(&p, TOK_NEWLINE) && !is(&p, TOK_EOF))
        fail(&p, "expected end of machine declaration line");
    newlines(&p);
    while (!p.failed && !is(&p, TOK_EOF)) {
        if (is(&p, TOK_RUN) && phase == 0) {
            AstNode *run = node(&p, AST_RUN, take(&p));
            add(program, run); phase = 1; newlines(&p);
            if (!is(&p, TOK_STRING) && !is(&p, TOK_REPEAT)) fail(&p, "run requires at least one item");
            while (!p.failed && (is(&p, TOK_STRING) || is(&p, TOK_REPEAT))) {
                size_t end, before_newlines;
                add(run, run_item(&p));
                end = p.tokens->items[p.pos - 1].offset + p.tokens->items[p.pos - 1].length;
                before_newlines = p.pos;
                newlines(&p);
                if (!p.failed) require_item_gap(&p, end);
                if (!p.failed && p.pos == before_newlines && !is(&p, TOK_STRING) &&
                    !is(&p, TOK_REPEAT) && !is(&p, TOK_EOF))
                    fail(&p, "expected newline after run");
            }
            continue;
        }
        if (is(&p, TOK_ASSERT)) {
            AstNode *assertion = node(&p, AST_ASSERT, take(&p));
            add(program, assertion); phase = 2;
            if (is(&p, TOK_FINAL)) take(&p);
            else fail(&p, "expected 'final' after 'assert'");
            if (!p.failed) add(assertion, expression(&p, 1));
            if (assertion) statement_span(&p, assertion, assertion->as.location);
        } else if (contextual(&p, "verify")) {
            AstNode *verification = node(&p, AST_VERIFY_REACHABLE, take(&p));
            add(program, verification); phase = 2;
            if (contextual(&p, "reachable")) take(&p);
            else if (contextual(&p, "always")) { if (verification) verification->kind = AST_VERIFY_ALWAYS; take(&p); }
            else fail(&p, "expected 'reachable' or 'always' after 'verify'");
            if (!p.failed) add(verification, expression(&p, 1));
        } else if (phase == 0) add(program, declaration(&p));
        else fail(&p, "expected assertion, verification, or end of file");
        if (!p.failed && !is(&p, TOK_NEWLINE) && !is(&p, TOK_EOF))
            fail(&p, "expected newline after declaration, assertion, or verification");
        newlines(&p);
    }
    if (p.failed) {
        while (p.allocated) {
            AstNode *next = p.allocated->allocation_next;
            free(p.allocated);
            p.allocated = next;
        }
        return 0;
    }
    *root = program;
    return 1;
}
