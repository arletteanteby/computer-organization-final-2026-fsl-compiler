#include "lexer.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
        failures++; \
        return; \
    } \
} while (0)

typedef struct { TokenKind kind; const char *text; } Expected;

static void expect_tokens(const char *source, const Expected *expected, size_t count)
{
    TokenList tokens;
    LexError error;
    size_t i;
    CHECK(lex_source(source, strlen(source), &tokens, &error));
    if (tokens.count != count) {
        fprintf(stderr, "expected %zu tokens, got %zu\n", count, tokens.count);
        failures++;
        token_list_free(&tokens);
        return;
    }
    for (i = 0; i < count; i++) {
        size_t n = strlen(expected[i].text);
        if (tokens.items[i].kind != expected[i].kind || tokens.items[i].length != n ||
            memcmp(source + tokens.items[i].offset, expected[i].text, n) != 0) {
            fprintf(stderr, "token %zu differs (kind %d, offset %zu, length %zu)\n",
                    i, (int)tokens.items[i].kind, tokens.items[i].offset, tokens.items[i].length);
            failures++;
            break;
        }
    }
    token_list_free(&tokens);
}

static void turnstile(void)
{
    const char *source =
        "machine turnstile\nreg credit : 0..1 = 0\nreg locked : bool = true\n"
        "on c {\nif credit == 1 { locked = false; credit = 0 }\n"
        "else { credit = credit + 1 }\n}\non p {\nlocked = true\n}\nrun \"ccp\"\n";
    const Expected expected[] = {
        {TOK_MACHINE,"machine"},{TOK_IDENTIFIER,"turnstile"},{TOK_NEWLINE,"\n"},
        {TOK_REG,"reg"},{TOK_IDENTIFIER,"credit"},{TOK_COLON,":"},{TOK_NUMBER,"0"},
        {TOK_RANGE,".."},{TOK_NUMBER,"1"},{TOK_ASSIGN,"="},{TOK_NUMBER,"0"},{TOK_NEWLINE,"\n"},
        {TOK_REG,"reg"},{TOK_IDENTIFIER,"locked"},{TOK_COLON,":"},{TOK_BOOL,"bool"},
        {TOK_ASSIGN,"="},{TOK_TRUE,"true"},{TOK_NEWLINE,"\n"},
        {TOK_ON,"on"},{TOK_IDENTIFIER,"c"},{TOK_LBRACE,"{"},{TOK_NEWLINE,"\n"},
        {TOK_IF,"if"},{TOK_IDENTIFIER,"credit"},{TOK_EQUAL,"=="},{TOK_NUMBER,"1"},
        {TOK_LBRACE,"{"},{TOK_IDENTIFIER,"locked"},{TOK_ASSIGN,"="},{TOK_FALSE,"false"},
        {TOK_SEMICOLON,";"},{TOK_IDENTIFIER,"credit"},{TOK_ASSIGN,"="},{TOK_NUMBER,"0"},
        {TOK_RBRACE,"}"},{TOK_NEWLINE,"\n"},{TOK_ELSE,"else"},{TOK_LBRACE,"{"},
        {TOK_IDENTIFIER,"credit"},{TOK_ASSIGN,"="},{TOK_IDENTIFIER,"credit"},
        {TOK_PLUS,"+"},{TOK_NUMBER,"1"},{TOK_RBRACE,"}"},{TOK_NEWLINE,"\n"},
        {TOK_RBRACE,"}"},{TOK_NEWLINE,"\n"},{TOK_ON,"on"},{TOK_IDENTIFIER,"p"},
        {TOK_LBRACE,"{"},{TOK_NEWLINE,"\n"},{TOK_IDENTIFIER,"locked"},{TOK_ASSIGN,"="},
        {TOK_TRUE,"true"},{TOK_NEWLINE,"\n"},{TOK_RBRACE,"}"},{TOK_NEWLINE,"\n"},
        {TOK_RUN,"run"},{TOK_STRING,"\"ccp\""},{TOK_NEWLINE,"\n"},{TOK_EOF,""}
    };
    expect_tokens(source, expected, sizeof(expected) / sizeof(expected[0]));
}

static void operators_and_keywords(void)
{
    const char *source = "match code /a(b|c)*.?+/\nrun \"\" repeat 2 { \"ab\" }\n"
                         "assert final (If != false && x <= 3 || x >= 1) ! x < 2 > 0 - 1";
    const Expected e[] = {
        {TOK_MATCH,"match"},{TOK_IDENTIFIER,"code"},{TOK_PATTERN,"/a(b|c)*.?+/"},{TOK_NEWLINE,"\n"},
        {TOK_RUN,"run"},{TOK_STRING,"\"\""},{TOK_REPEAT,"repeat"},{TOK_NUMBER,"2"},
        {TOK_LBRACE,"{"},{TOK_STRING,"\"ab\""},{TOK_RBRACE,"}"},{TOK_NEWLINE,"\n"},
        {TOK_ASSERT,"assert"},{TOK_FINAL,"final"},{TOK_LPAREN,"("},{TOK_IDENTIFIER,"If"},
        {TOK_NOT_EQUAL,"!="},{TOK_FALSE,"false"},{TOK_AND,"&&"},{TOK_IDENTIFIER,"x"},
        {TOK_LESS_EQUAL,"<="},{TOK_NUMBER,"3"},{TOK_OR,"||"},{TOK_IDENTIFIER,"x"},
        {TOK_GREATER_EQUAL,">="},{TOK_NUMBER,"1"},{TOK_RPAREN,")"},{TOK_NOT,"!"},
        {TOK_IDENTIFIER,"x"},{TOK_LESS,"<"},{TOK_NUMBER,"2"},{TOK_GREATER,">"},
        {TOK_NUMBER,"0"},{TOK_MINUS,"-"},{TOK_NUMBER,"1"},{TOK_EOF,""}
    };
    expect_tokens(source, e, sizeof(e) / sizeof(e[0]));
}

static void positions_and_growth(void)
{
    const char *source = "  # comment\r\n\treg _n2 : 0..3\n";
    TokenList tokens; LexError error;
    CHECK(lex_source(source, strlen(source), &tokens, &error));
    CHECK(tokens.items[0].kind == TOK_NEWLINE && tokens.items[0].line == 1 && tokens.items[0].column == 12);
    CHECK(tokens.items[1].kind == TOK_REG && tokens.items[1].line == 2 && tokens.items[1].column == 2);
    CHECK(tokens.items[2].kind == TOK_IDENTIFIER && tokens.items[2].offset == 18 && tokens.items[2].column == 6);
    CHECK(tokens.items[tokens.count - 1].kind == TOK_EOF && tokens.items[tokens.count - 1].line == 3);
    token_list_free(&tokens);
    {
        char many[201]; size_t i;
        for (i = 0; i < 100; i++) { many[2*i] = 'x'; many[2*i+1] = ' '; }
        many[200] = '\0';
        CHECK(lex_source(many, 200, &tokens, &error));
        CHECK(tokens.count == 101 && tokens.capacity >= 101);
        token_list_free(&tokens);
    }
}

static void newline_positions(void)
{
    const char *source = "verify\r\n\nverify\nverify\r";
    TokenList tokens; LexError error;
    CHECK(lex_source(source, strlen(source), &tokens, &error));
    CHECK(tokens.items[1].kind == TOK_NEWLINE && tokens.items[1].offset == 7 &&
          tokens.items[1].line == 1 && tokens.items[1].column == 7);
    CHECK(tokens.items[2].kind == TOK_NEWLINE && tokens.items[2].offset == 8 &&
          tokens.items[2].line == 2 && tokens.items[2].column == 1);
    CHECK(tokens.items[3].offset == 9 && tokens.items[3].line == 3 && tokens.items[3].column == 1);
    CHECK(tokens.items[6].kind == TOK_EOF && tokens.items[6].offset == strlen(source) &&
          tokens.items[6].line == 4 && tokens.items[6].column == 8);
    token_list_free(&tokens);
}

static void expect_error(const char *source, const char *message, size_t line, size_t column)
{
    TokenList tokens; LexError error;
    CHECK(!lex_source(source, strlen(source), &tokens, &error));
    CHECK(tokens.items == NULL && tokens.count == 0 && tokens.capacity == 0);
    CHECK(strcmp(error.message, message) == 0 && error.line == line && error.column == column);
}

static void compound_tokens(void)
{
    const char *source = "x+=1 x-=2 x++ x-- x+1 x-1 match const /a/";
    const Expected expected[] = {
        {TOK_IDENTIFIER,"x"},{TOK_PLUS_ASSIGN,"+="},{TOK_NUMBER,"1"},
        {TOK_IDENTIFIER,"x"},{TOK_MINUS_ASSIGN,"-="},{TOK_NUMBER,"2"},
        {TOK_IDENTIFIER,"x"},{TOK_INCREMENT,"++"},
        {TOK_IDENTIFIER,"x"},{TOK_DECREMENT,"--"},
        {TOK_IDENTIFIER,"x"},{TOK_PLUS,"+"},{TOK_NUMBER,"1"},
        {TOK_IDENTIFIER,"x"},{TOK_MINUS,"-"},{TOK_NUMBER,"1"},
        {TOK_MATCH,"match"},{TOK_CONST,"const"},{TOK_PATTERN,"/a/"},{TOK_EOF,""}
    };
    expect_tokens(source, expected, sizeof(expected) / sizeof(expected[0]));
}

static void arithmetic_tokens(void)
{
    const char *source = "match x /a/ x*=2 x/=3 x%=4 x*2/3%4";
    const Expected e[] = {
        {TOK_MATCH,"match"},{TOK_IDENTIFIER,"x"},{TOK_PATTERN,"/a/"},
        {TOK_IDENTIFIER,"x"},{TOK_STAR_ASSIGN,"*="},{TOK_NUMBER,"2"},
        {TOK_IDENTIFIER,"x"},{TOK_SLASH_ASSIGN,"/="},{TOK_NUMBER,"3"},
        {TOK_IDENTIFIER,"x"},{TOK_PERCENT_ASSIGN,"%="},{TOK_NUMBER,"4"},
        {TOK_IDENTIFIER,"x"},{TOK_STAR,"*"},{TOK_NUMBER,"2"},{TOK_SLASH,"/"},
        {TOK_NUMBER,"3"},{TOK_PERCENT,"%"},{TOK_NUMBER,"4"},{TOK_EOF,""}
    };
    expect_tokens(source, e, sizeof(e) / sizeof(e[0]));
}

static void errors(void)
{
    expect_error("reg x\n@", "unexpected character", 2, 1);
    expect_error("run \"aB\"", "run strings may contain only lowercase letters", 1, 7);
    expect_error("run \"a\\n\"", "run strings may contain only lowercase letters", 1, 7);
    expect_error("run \"abc\n", "unterminated string", 1, 5);
    expect_error("match x /abc\n", "unterminated pattern", 1, 9);
    expect_error("&", "expected '&&'", 1, 1);
    expect_error("|", "expected '||'", 1, 1);
    expect_error(".", "expected '.' after '.'", 1, 1);

}

static void input_annotations(void)
{
    const char *source = "# @input b First & <second>\n# @input a Alpha\n"
        "# @input b Ignored duplicate\n# @input c   \n# @input ZZ malformed\n"
        "match x /# @input z not a comment/\n# @input d Quail (Slav)\n";
    TokenList tokens; LexError error; Token b;
    CHECK(lex_source(source, strlen(source), &tokens, &error));
    CHECK(tokens.inputs.count == 3 && tokens.inputs.order[0] == 1 &&
          tokens.inputs.order[1] == 0 && tokens.inputs.order[2] == 3);
    b = tokens.inputs.descriptions[1];
    CHECK(b.line == 1 && b.column == 12 && b.length == strlen("First & <second>"));
    CHECK(memcmp(source + b.offset, "First & <second>", b.length) == 0);
    CHECK(tokens.inputs.descriptions[2].length == 0 && tokens.inputs.descriptions[25].length == 0);
    token_list_free(&tokens);
}

int main(void)
{
    turnstile(); operators_and_keywords(); positions_and_growth(); newline_positions(); compound_tokens(); arithmetic_tokens(); errors(); input_annotations();
    if (failures) { fprintf(stderr, "%d lexer test group(s) failed\n", failures); return 1; }
    puts("PASS: lexer unit tests");
    return 0;
}
