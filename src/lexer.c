#include "lexer.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *source;
    size_t length, pos, line, column;
    TokenList *tokens;
    LexError *error;
    /* 1: after match, 2: after its identifier. */
    int match_context;
} Lexer;

typedef struct { const char *word; TokenKind kind; } Keyword;

static const Keyword keywords[] = {
    {"machine", TOK_MACHINE}, {"reg", TOK_REG}, {"bool", TOK_BOOL},
    {"match", TOK_MATCH}, {"on", TOK_ON}, {"if", TOK_IF},
    {"else", TOK_ELSE}, {"run", TOK_RUN}, {"repeat", TOK_REPEAT},
    {"assert", TOK_ASSERT}, {"final", TOK_FINAL}, {"true", TOK_TRUE},
    {"false", TOK_FALSE}, {"const", TOK_CONST}
};

static int letter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static int digit(char c) { return c >= '0' && c <= '9'; }

static int horizontal_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\v' || c == '\f';
}

/* Called only where the lexer has already identified an actual comment.
 * Malformed comments and later duplicates remain ordinary comments. */
static void record_input_comment(Lexer *lexer)
{
    size_t start = lexer->pos, p = start + 1, end, description, index;
    const char *s = lexer->source;
    InputAnnotations *inputs = &lexer->tokens->inputs;
    while (p < lexer->length && horizontal_space(s[p])) p++;
    if (lexer->length - p < 6 || memcmp(s + p, "@input", 6) != 0) return;
    p += 6;
    if (p >= lexer->length || !horizontal_space(s[p])) return;
    while (p < lexer->length && horizontal_space(s[p])) p++;
    if (p >= lexer->length || s[p] < 'a' || s[p] > 'z') return;
    index = (size_t)(s[p++] - 'a');
    if (p >= lexer->length || !horizontal_space(s[p])) return;
    while (p < lexer->length && horizontal_space(s[p])) p++;
    description = p;
    while (p < lexer->length && s[p] != '\n') p++;
    end = p;
    while (end > description && horizontal_space(s[end - 1])) end--;
    if (end == description || inputs->descriptions[index].length) return;
    inputs->descriptions[index] = (Token){TOK_IDENTIFIER, description, end - description,
                                           lexer->line, lexer->column + description - start};
    inputs->order[inputs->count++] = (unsigned char)index;
}

static void advance(Lexer *lexer)
{
    char c = lexer->source[lexer->pos++];
    if (c == '\n') { lexer->line++; lexer->column = 1; }
    else if (c != '\r' || lexer->pos == lexer->length || lexer->source[lexer->pos] != '\n') { lexer->column++; }
}

static int fail(Lexer *lexer, size_t offset, size_t line, size_t column,
                const char *message)
{
    lexer->error->offset = offset;
    lexer->error->line = line;
    lexer->error->column = column;
    lexer->error->message = message;
    return 0;
}

static int append(Lexer *lexer, Token token)
{
    TokenList *list = lexer->tokens;
    if (list->count == list->capacity) {
        size_t capacity;
        Token *items;
        /* Grow geometrically, checking overflow before reallocating. */
        if (list->capacity > SIZE_MAX / 2) return 0;
        capacity = list->capacity ? list->capacity * 2 : 16;
        if (capacity > SIZE_MAX / sizeof(*items)) return 0;
        items = realloc(list->items, capacity * sizeof(*items));
        if (!items) return 0;
        list->items = items;
        list->capacity = capacity;
    }
    list->items[list->count++] = token;
    return 1;
}

static TokenKind identifier_kind(const char *source, size_t length)
{
    size_t i;
    for (i = 0; i < sizeof(keywords) / sizeof(keywords[0]); i++) {
        if (strlen(keywords[i].word) == length &&
            memcmp(source, keywords[i].word, length) == 0) return keywords[i].kind;
    }
    return TOK_IDENTIFIER;
}

static int scan_one(Lexer *lexer)
{
    Token token = {TOK_EOF, lexer->pos, 0, lexer->line, lexer->column};
    char c = lexer->source[lexer->pos];
    int previous_context = lexer->match_context;

    if (letter(c) || c == '_') {
        do { advance(lexer); }
        while (lexer->pos < lexer->length &&
               (letter(lexer->source[lexer->pos]) || digit(lexer->source[lexer->pos]) ||
                lexer->source[lexer->pos] == '_'));
        token.kind = identifier_kind(lexer->source + token.offset, lexer->pos - token.offset);
    } else if (digit(c)) {
        do { advance(lexer); } while (lexer->pos < lexer->length && digit(lexer->source[lexer->pos]));
        token.kind = TOK_NUMBER;
    } else if (c == '"' || (c == '/' && previous_context == 2)) {
        /* A slash begins a pattern only after `match` and its name. */
        char delimiter = c;
        advance(lexer);
        while (lexer->pos < lexer->length && lexer->source[lexer->pos] != delimiter &&
               lexer->source[lexer->pos] != '\n' && lexer->source[lexer->pos] != '\r') {
            if (delimiter == '"' && (lexer->source[lexer->pos] < 'a' || lexer->source[lexer->pos] > 'z'))
                return fail(lexer, lexer->pos, lexer->line, lexer->column,
                            "run strings may contain only lowercase letters");
            advance(lexer);
        }
        if (lexer->pos == lexer->length || lexer->source[lexer->pos] != delimiter)
            return fail(lexer, token.offset, token.line, token.column,
                        delimiter == '"' ? "unterminated string" : "unterminated pattern");
        advance(lexer);
        token.kind = delimiter == '"' ? TOK_STRING : TOK_PATTERN;
    } else {
        advance(lexer);
        switch (c) {
        case '\n': token.kind = TOK_NEWLINE; break;
        case ':': token.kind = TOK_COLON; break;
        case '{': token.kind = TOK_LBRACE; break;
        case '}': token.kind = TOK_RBRACE; break;
        case '(': token.kind = TOK_LPAREN; break;
        case ')': token.kind = TOK_RPAREN; break;
        case ';': token.kind = TOK_SEMICOLON; break;
        case ',': token.kind = TOK_COMMA; break;
        case '+': case '-':
            if (lexer->pos < lexer->length && lexer->source[lexer->pos] == '=') {
                advance(lexer); token.kind = c == '+' ? TOK_PLUS_ASSIGN : TOK_MINUS_ASSIGN;
            } else if (lexer->pos < lexer->length && lexer->source[lexer->pos] == c) {
                advance(lexer); token.kind = c == '+' ? TOK_INCREMENT : TOK_DECREMENT;
            } else token.kind = c == '+' ? TOK_PLUS : TOK_MINUS;
            break;
        case '*': case '/': case '%':
            if (lexer->pos < lexer->length && lexer->source[lexer->pos] == '=') {
                advance(lexer);
                token.kind = c == '*' ? TOK_STAR_ASSIGN : c == '/' ? TOK_SLASH_ASSIGN : TOK_PERCENT_ASSIGN;
            } else token.kind = c == '*' ? TOK_STAR : c == '/' ? TOK_SLASH : TOK_PERCENT;
            break;
        case '.':
            if (lexer->pos == lexer->length || lexer->source[lexer->pos] != '.')
                return fail(lexer, token.offset, token.line, token.column, "expected '.' after '.'");
            advance(lexer); token.kind = TOK_RANGE; break;
        case '=': case '!': case '<': case '>':
            if (lexer->pos < lexer->length && lexer->source[lexer->pos] == '=') {
                advance(lexer);
                token.kind = c == '=' ? TOK_EQUAL : c == '!' ? TOK_NOT_EQUAL :
                             c == '<' ? TOK_LESS_EQUAL : TOK_GREATER_EQUAL;
            } else token.kind = c == '=' ? TOK_ASSIGN : c == '!' ? TOK_NOT :
                                c == '<' ? TOK_LESS : TOK_GREATER;
            break;
        case '&': case '|':
            if (lexer->pos == lexer->length || lexer->source[lexer->pos] != c)
                return fail(lexer, token.offset, token.line, token.column,
                            c == '&' ? "expected '&&'" : "expected '||'");
            advance(lexer); token.kind = c == '&' ? TOK_AND : TOK_OR; break;
        default: return fail(lexer, token.offset, token.line, token.column, "unexpected character");
        }
    }

    token.length = lexer->pos - token.offset;
    lexer->match_context = token.kind == TOK_MATCH ? 1 :
                           previous_context == 1 && (token.kind == TOK_IDENTIFIER || token.kind == TOK_CONST) ? 2 : 0;
    if (!append(lexer, token))
        { lexer->error->category = DIAG_MEMORY; return fail(lexer, token.offset, token.line, token.column, "out of memory while storing tokens"); }
    return 1;
}

void token_list_free(TokenList *tokens)
{
    free(tokens->items);
    tokens->items = NULL;
    tokens->count = tokens->capacity = 0;
}

int lex_source(const char *source, size_t length, TokenList *tokens, LexError *error)
{
    Lexer lexer = {source, length, 0, 1, 1, tokens, error, 0};
    Token end;
    tokens->items = NULL; tokens->count = tokens->capacity = 0;
    tokens->source = source;
    memset(&tokens->inputs, 0, sizeof(tokens->inputs));
    error->message = NULL; error->offset = 0; error->line = error->column = 1; error->category = DIAG_LEXICAL;
    while (lexer.pos < length) {
        char c = source[lexer.pos];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\v' || c == '\f') {
            advance(&lexer);
        } else if (c == '#') {
            record_input_comment(&lexer);
            while (lexer.pos < length && source[lexer.pos] != '\n') advance(&lexer);
        } else if (!scan_one(&lexer)) {
            /* No partial token list escapes on error. */
            token_list_free(tokens);
            return 0;
        }
    }
    end = (Token){TOK_EOF, lexer.pos, 0, lexer.line, lexer.column};
    if (!append(&lexer, end)) {
        error->category = DIAG_MEMORY;
        fail(&lexer, lexer.pos, lexer.line, lexer.column, "out of memory while storing tokens");
        token_list_free(tokens);
        return 0;
    }
    return 1;
}
