#include "manjo.h"
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

void lexer_init(Lexer *lx, const char *src) {
    lx->src = src;
    lx->cur = src;
    lx->line = 1;
}

static int at_end(Lexer *lx) { return *lx->cur == '\0'; }
static char peek(Lexer *lx) { return *lx->cur; }
static char peek2(Lexer *lx) { return at_end(lx) ? '\0' : lx->cur[1]; }
static char advance(Lexer *lx) {
    char c = *lx->cur++;
    if (c == '\n') lx->line++;
    return c;
}
static int match(Lexer *lx, char expected) {
    if (at_end(lx) || *lx->cur != expected) return 0;
    lx->cur++;
    return 1;
}

static void skip_ws(Lexer *lx) {
    for (;;) {
        char c = peek(lx);
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { advance(lx); }
        else if (c == '/' && peek2(lx) == '/') {
            while (!at_end(lx) && peek(lx) != '\n') advance(lx);
        } else if (c == '/' && peek2(lx) == '*') {
            advance(lx); advance(lx);
            while (!at_end(lx) && !(peek(lx) == '*' && peek2(lx) == '/')) advance(lx);
            if (!at_end(lx)) { advance(lx); advance(lx); }
        } else break;
    }
}

static Token make(Lexer *lx, TokenType type, const char *start, int len) {
    Token t; t.type = type; t.start = start; t.length = len; t.line = lx->line; t.num = 0;
    return t;
}

static int is_ident_start(char c) { return isalpha((unsigned char)c) || c == '_'; }
static int is_ident_part(char c) { return isalnum((unsigned char)c) || c == '_'; }

typedef struct { const char *kw; int len; TokenType type; } Keyword;
static const Keyword keywords[] = {
    {"let",3,TOK_LET}, {"fn",2,TOK_FN}, {"if",2,TOK_IF}, {"else",4,TOK_ELSE},
    {"while",5,TOK_WHILE}, {"for",3,TOK_FOR}, {"return",6,TOK_RETURN},
    {"break",5,TOK_BREAK}, {"continue",8,TOK_CONTINUE},
    {"true",4,TOK_TRUE}, {"false",5,TOK_FALSE}, {"nil",3,TOK_NIL},
    {"and",3,TOK_AND}, {"or",2,TOK_OR}, {"not",3,TOK_NOT},
};

Token lexer_next(Lexer *lx) {
    skip_ws(lx);
    const char *start = lx->cur;
    if (at_end(lx)) return make(lx, TOK_EOF, start, 0);

    char c = advance(lx);

    if (is_ident_start(c)) {
        while (is_ident_part(peek(lx))) advance(lx);
        int len = (int)(lx->cur - start);
        for (size_t i = 0; i < sizeof(keywords)/sizeof(keywords[0]); i++) {
            if (keywords[i].len == len && strncmp(keywords[i].kw, start, (size_t)len) == 0)
                return make(lx, keywords[i].type, start, len);
        }
        return make(lx, TOK_IDENT, start, len);
    }

    if (isdigit((unsigned char)c)) {
        while (isdigit((unsigned char)peek(lx))) advance(lx);
        if (peek(lx) == '.' && isdigit((unsigned char)peek2(lx))) {
            advance(lx);
            while (isdigit((unsigned char)peek(lx))) advance(lx);
        }
        Token t = make(lx, TOK_NUMBER, start, (int)(lx->cur - start));
        char buf[64]; int n = t.length < 63 ? t.length : 63;
        memcpy(buf, start, (size_t)n); buf[n] = '\0';
        t.num = atof(buf);
        return t;
    }

    if (c == '"') {
        while (!at_end(lx) && peek(lx) != '"') {
            if (peek(lx) == '\\') advance(lx);
            advance(lx);
        }
        if (!at_end(lx)) advance(lx); /* closing quote */
        return make(lx, TOK_STRING, start, (int)(lx->cur - start));
    }

    switch (c) {
        case '+': return make(lx, TOK_PLUS, start, 1);
        case '-': return make(lx, TOK_MINUS, start, 1);
        case '*': return make(lx, TOK_STAR, start, 1);
        case '/': return make(lx, TOK_SLASH, start, 1);
        case '%': return make(lx, TOK_PERCENT, start, 1);
        case '(': return make(lx, TOK_LPAREN, start, 1);
        case ')': return make(lx, TOK_RPAREN, start, 1);
        case '{': return make(lx, TOK_LBRACE, start, 1);
        case '}': return make(lx, TOK_RBRACE, start, 1);
        case '[': return make(lx, TOK_LBRACKET, start, 1);
        case ']': return make(lx, TOK_RBRACKET, start, 1);
        case ',': return make(lx, TOK_COMMA, start, 1);
        case ';': return make(lx, TOK_SEMI, start, 1);
        case '.': return make(lx, TOK_DOT, start, 1);
        case '=':
            if (match(lx, '=')) return make(lx, TOK_EQ, start, 2);
            return make(lx, TOK_ASSIGN, start, 1);
        case '!':
            if (match(lx, '=')) return make(lx, TOK_NEQ, start, 2);
            return make(lx, TOK_NOT, start, 1);
        case '<':
            if (match(lx, '=')) return make(lx, TOK_LE, start, 2);
            return make(lx, TOK_LT, start, 1);
        case '>':
            if (match(lx, '=')) return make(lx, TOK_GE, start, 2);
            return make(lx, TOK_GT, start, 1);
    }

    /* неизвестный символ — пропускаем как EOF-подобный токен, парсер выдаст ошибку */
    return make(lx, TOK_EOF, start, 1);
}
