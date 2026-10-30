#include "manjo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void advance_p(Parser *p) {
    p->prev = p->cur;
    p->cur = lexer_next(&p->lx);
}

static int check(Parser *p, TokenType t) { return p->cur.type == t; }

static int match_p(Parser *p, TokenType t) {
    if (!check(p, t)) return 0;
    advance_p(p);
    return 1;
}

static void error_at(Parser *p, const char *msg) {
    if (p->had_error) return;
    p->had_error = 1;
    fprintf(stderr, "[строка %d] Ошибка разбора: %s\n", p->cur.line, msg);
}

static void expect(Parser *p, TokenType t, const char *msg) {
    if (check(p, t)) { advance_p(p); return; }
    error_at(p, msg);
}

void parser_init(Parser *p, const char *src) {
    lexer_init(&p->lx, src);
    p->had_error = 0;
    advance_p(p); /* prime p->cur, p->prev stays garbage-ok */
}

static char *dup_tok(Token t) {
    char *s = (char *)malloc((size_t)t.length + 1);
    memcpy(s, t.start, (size_t)t.length);
    s[t.length] = '\0';
    return s;
}

/* строковый литерал с обработкой \n \t \" \\ */
static void unescape(char *out, const char *in, int len) {
    int j = 0;
    for (int i = 0; i < len; i++) {
        char c = in[i];
        if (c == '\\' && i + 1 < len) {
            char n = in[++i];
            switch (n) {
                case 'n': out[j++] = '\n'; break;
                case 't': out[j++] = '\t'; break;
                case '"': out[j++] = '"'; break;
                case '\\': out[j++] = '\\'; break;
                default: out[j++] = n; break;
            }
        } else out[j++] = c;
    }
    out[j] = '\0';
}

static Expr *new_expr(ExprType t, int line) {
    Expr *e = (Expr *)calloc(1, sizeof(Expr));
    e->type = t; e->line = line;
    return e;
}
static Stmt *new_stmt(StmtType t, int line) {
    Stmt *s = (Stmt *)calloc(1, sizeof(Stmt));
    s->type = t; s->line = line;
    return s;
}

static Expr *parse_expr(Parser *p);
static Stmt *parse_stmt(Parser *p);
static Stmt *parse_block(Parser *p);

static Expr **parse_arg_list(Parser *p, TokenType close, int *count) {
    int cap = 4, n = 0;
    Expr **items = (Expr **)malloc(sizeof(Expr *) * (size_t)cap);
    if (!check(p, close)) {
        do {
            if (n == cap) { cap *= 2; items = (Expr **)realloc(items, sizeof(Expr *) * (size_t)cap); }
            items[n++] = parse_expr(p);
        } while (match_p(p, TOK_COMMA));
    }
    expect(p, close, "ожидалась закрывающая скобка");
    *count = n;
    return items;
}

static Expr *parse_primary(Parser *p) {
    int line = p->cur.line;
    if (match_p(p, TOK_NUMBER)) {
        Expr *e = new_expr(EXPR_NUMBER, line);
        e->as.number = p->prev.num;
        return e;
    }
    if (match_p(p, TOK_STRING)) {
        Expr *e = new_expr(EXPR_STRING, line);
        int raw_len = p->prev.length - 2; /* без кавычек */
        char *buf = (char *)malloc((size_t)raw_len + 1);
        unescape(buf, p->prev.start + 1, raw_len < 0 ? 0 : raw_len);
        e->as.string.str = buf;
        e->as.string.len = (int)strlen(buf);
        return e;
    }
    if (match_p(p, TOK_TRUE)) { Expr *e = new_expr(EXPR_BOOL, line); e->as.boolean = 1; return e; }
    if (match_p(p, TOK_FALSE)) { Expr *e = new_expr(EXPR_BOOL, line); e->as.boolean = 0; return e; }
    if (match_p(p, TOK_NIL)) { return new_expr(EXPR_NIL, line); }
    if (match_p(p, TOK_LBRACKET)) {
        Expr *e = new_expr(EXPR_ARRAY, line);
        e->as.array.items = parse_arg_list(p, TOK_RBRACKET, &e->as.array.count);
        return e;
    }
    if (match_p(p, TOK_IDENT)) {
        Expr *e = new_expr(EXPR_IDENT, line);
        e->as.ident = dup_tok(p->prev);
        return e;
    }
    if (match_p(p, TOK_LPAREN)) {
        Expr *e = parse_expr(p);
        expect(p, TOK_RPAREN, "ожидалась ')'");
        return e;
    }
    error_at(p, "ожидалось выражение");
    advance_p(p);
    return new_expr(EXPR_NIL, line);
}

static Expr *parse_call(Parser *p) {
    Expr *e = parse_primary(p);
    for (;;) {
        if (match_p(p, TOK_LPAREN)) {
            Expr *call = new_expr(EXPR_CALL, p->prev.line);
            call->as.call.callee = e;
            call->as.call.args = parse_arg_list(p, TOK_RPAREN, &call->as.call.argc);
            e = call;
        } else if (match_p(p, TOK_LBRACKET)) {
            Expr *idx = new_expr(EXPR_INDEX, p->prev.line);
            idx->as.index.target = e;
            idx->as.index.index = parse_expr(p);
            expect(p, TOK_RBRACKET, "ожидалась ']'");
            e = idx;
        } else break;
    }
    return e;
}

static Expr *parse_unary(Parser *p) {
    if (check(p, TOK_MINUS) || check(p, TOK_NOT)) {
        Token op = p->cur; advance_p(p);
        Expr *e = new_expr(EXPR_UNARY, op.line);
        e->as.unary.op = op.type;
        e->as.unary.right = parse_unary(p);
        return e;
    }
    return parse_call(p);
}

static Expr *parse_binop(Parser *p, Expr *(*sub)(Parser *), const TokenType *ops, int nops) {
    Expr *e = sub(p);
    for (;;) {
        int matched = 0;
        for (int i = 0; i < nops; i++) {
            if (check(p, ops[i])) {
                Token op = p->cur; advance_p(p);
                Expr *bin = new_expr(EXPR_BINARY, op.line);
                bin->as.binary.op = op.type;
                bin->as.binary.left = e;
                bin->as.binary.right = sub(p);
                e = bin;
                matched = 1;
                break;
            }
        }
        if (!matched) break;
    }
    return e;
}

static Expr *parse_factor(Parser *p) {
    TokenType ops[] = { TOK_STAR, TOK_SLASH, TOK_PERCENT };
    return parse_binop(p, parse_unary, ops, 3);
}
static Expr *parse_term(Parser *p) {
    TokenType ops[] = { TOK_PLUS, TOK_MINUS };
    return parse_binop(p, parse_factor, ops, 2);
}
static Expr *parse_comparison(Parser *p) {
    TokenType ops[] = { TOK_LT, TOK_LE, TOK_GT, TOK_GE };
    return parse_binop(p, parse_term, ops, 4);
}
static Expr *parse_equality(Parser *p) {
    TokenType ops[] = { TOK_EQ, TOK_NEQ };
    return parse_binop(p, parse_comparison, ops, 2);
}
static Expr *parse_and(Parser *p) {
    Expr *e = parse_equality(p);
    while (check(p, TOK_AND)) {
        Token op = p->cur; advance_p(p);
        Expr *l = new_expr(EXPR_LOGICAL, op.line);
        l->as.logical.op = TOK_AND; l->as.logical.left = e; l->as.logical.right = parse_equality(p);
        e = l;
    }
    return e;
}
static Expr *parse_or(Parser *p) {
    Expr *e = parse_and(p);
    while (check(p, TOK_OR)) {
        Token op = p->cur; advance_p(p);
        Expr *l = new_expr(EXPR_LOGICAL, op.line);
        l->as.logical.op = TOK_OR; l->as.logical.left = e; l->as.logical.right = parse_and(p);
        e = l;
    }
    return e;
}

static Expr *parse_assignment(Parser *p) {
    Expr *e = parse_or(p);
    if (check(p, TOK_ASSIGN)) {
        Token eq = p->cur; advance_p(p);
        Expr *value = parse_assignment(p);
        if (e->type == EXPR_IDENT) {
            Expr *a = new_expr(EXPR_ASSIGN, eq.line);
            a->as.assign.name = e->as.ident;
            a->as.assign.value = value;
            return a;
        } else if (e->type == EXPR_INDEX) {
            Expr *a = new_expr(EXPR_INDEX_ASSIGN, eq.line);
            a->as.index_assign.target = e->as.index.target;
            a->as.index_assign.index = e->as.index.index;
            a->as.index_assign.value = value;
            return a;
        }
        error_at(p, "недопустимая цель присваивания");
    }
    return e;
}

static Expr *parse_expr(Parser *p) { return parse_assignment(p); }

static Stmt *parse_let(Parser *p) {
    int line = p->cur.line;
    expect(p, TOK_IDENT, "ожидалось имя переменной после 'let'");
    char *name = dup_tok(p->prev);
    Expr *init = NULL;
    if (match_p(p, TOK_ASSIGN)) init = parse_expr(p);
    expect(p, TOK_SEMI, "ожидалась ';' после объявления let");
    Stmt *s = new_stmt(STMT_LET, line);
    s->as.let.name = name;
    s->as.let.init = init;
    return s;
}

static Stmt *parse_block(Parser *p) {
    int line = p->cur.line;
    expect(p, TOK_LBRACE, "ожидалась '{'");
    int cap = 8, n = 0;
    Stmt **stmts = (Stmt **)malloc(sizeof(Stmt *) * (size_t)cap);
    while (!check(p, TOK_RBRACE) && !check(p, TOK_EOF)) {
        if (n == cap) { cap *= 2; stmts = (Stmt **)realloc(stmts, sizeof(Stmt *) * (size_t)cap); }
        stmts[n++] = parse_stmt(p);
    }
    expect(p, TOK_RBRACE, "ожидалась '}'");
    Stmt *s = new_stmt(STMT_BLOCK, line);
    s->as.block.stmts = stmts;
    s->as.block.count = n;
    return s;
}

static Stmt *parse_if(Parser *p) {
    int line = p->cur.line;
    expect(p, TOK_LPAREN, "ожидалась '(' после 'if'");
    Expr *cond = parse_expr(p);
    expect(p, TOK_RPAREN, "ожидалась ')' после условия");
    Stmt *then_b = parse_block(p);
    Stmt *else_b = NULL;
    if (match_p(p, TOK_ELSE)) {
        if (check(p, TOK_IF)) { advance_p(p); else_b = parse_if(p); }
        else else_b = parse_block(p);
    }
    Stmt *s = new_stmt(STMT_IF, line);
    s->as.if_s.cond = cond; s->as.if_s.then_b = then_b; s->as.if_s.else_b = else_b;
    return s;
}

static Stmt *parse_while(Parser *p) {
    int line = p->cur.line;
    expect(p, TOK_LPAREN, "ожидалась '(' после 'while'");
    Expr *cond = parse_expr(p);
    expect(p, TOK_RPAREN, "ожидалась ')'");
    Stmt *body = parse_block(p);
    Stmt *s = new_stmt(STMT_WHILE, line);
    s->as.while_s.cond = cond; s->as.while_s.body = body;
    return s;
}

static Stmt *parse_for(Parser *p) {
    int line = p->cur.line;
    expect(p, TOK_LPAREN, "ожидалась '(' после 'for'");
    Stmt *init = NULL;
    if (!check(p, TOK_SEMI)) {
        if (check(p, TOK_LET)) { advance_p(p); init = parse_let(p); }
        else {
            Expr *e = parse_expr(p);
            expect(p, TOK_SEMI, "ожидалась ';'");
            Stmt *es = new_stmt(STMT_EXPR, line); es->as.expr = e; init = es;
        }
    } else advance_p(p);
    Expr *cond = check(p, TOK_SEMI) ? NULL : parse_expr(p);
    expect(p, TOK_SEMI, "ожидалась ';' после условия for");
    Expr *step = check(p, TOK_RPAREN) ? NULL : parse_expr(p);
    expect(p, TOK_RPAREN, "ожидалась ')'");
    Stmt *body = parse_block(p);
    Stmt *s = new_stmt(STMT_FOR, line);
    s->as.for_s.init = init; s->as.for_s.cond = cond; s->as.for_s.step = step; s->as.for_s.body = body;
    return s;
}

static Stmt *parse_fn(Parser *p) {
    int line = p->cur.line;
    expect(p, TOK_IDENT, "ожидалось имя функции");
    char *name = dup_tok(p->prev);
    expect(p, TOK_LPAREN, "ожидалась '(' после имени функции");
    int cap = 4, n = 0;
    char **params = (char **)malloc(sizeof(char *) * (size_t)cap);
    if (!check(p, TOK_RPAREN)) {
        do {
            expect(p, TOK_IDENT, "ожидалось имя параметра");
            if (n == cap) { cap *= 2; params = (char **)realloc(params, sizeof(char *) * (size_t)cap); }
            params[n++] = dup_tok(p->prev);
        } while (match_p(p, TOK_COMMA));
    }
    expect(p, TOK_RPAREN, "ожидалась ')'");
    Stmt *body = parse_block(p);
    Stmt *s = new_stmt(STMT_FN, line);
    s->as.fn.name = name; s->as.fn.params = params; s->as.fn.param_count = n; s->as.fn.body = body;
    return s;
}

static Stmt *parse_stmt(Parser *p) {
    if (check(p, TOK_LET)) { advance_p(p); return parse_let(p); }
    if (check(p, TOK_FN)) { advance_p(p); return parse_fn(p); }
    if (check(p, TOK_IF)) { advance_p(p); return parse_if(p); }
    if (check(p, TOK_WHILE)) { advance_p(p); return parse_while(p); }
    if (check(p, TOK_FOR)) { advance_p(p); return parse_for(p); }
    if (check(p, TOK_LBRACE)) { return parse_block(p); }
    if (check(p, TOK_RETURN)) {
        int line = p->cur.line; advance_p(p);
        Expr *val = check(p, TOK_SEMI) ? NULL : parse_expr(p);
        expect(p, TOK_SEMI, "ожидалась ';' после return");
        Stmt *s = new_stmt(STMT_RETURN, line); s->as.ret = val; return s;
    }
    if (check(p, TOK_BREAK)) { int line = p->cur.line; advance_p(p); expect(p, TOK_SEMI, "ожидалась ';'"); return new_stmt(STMT_BREAK, line); }
    if (check(p, TOK_CONTINUE)) { int line = p->cur.line; advance_p(p); expect(p, TOK_SEMI, "ожидалась ';'"); return new_stmt(STMT_CONTINUE, line); }

    int line = p->cur.line;
    Expr *e = parse_expr(p);
    expect(p, TOK_SEMI, "ожидалась ';' после выражения");
    Stmt *s = new_stmt(STMT_EXPR, line);
    s->as.expr = e;
    return s;
}

Stmt **parser_parse_program(Parser *p, int *count) {
    int cap = 16, n = 0;
    Stmt **stmts = (Stmt **)malloc(sizeof(Stmt *) * (size_t)cap);
    while (!check(p, TOK_EOF)) {
        if (n == cap) { cap *= 2; stmts = (Stmt **)realloc(stmts, sizeof(Stmt *) * (size_t)cap); }
        stmts[n++] = parse_stmt(p);
        if (p->had_error) break;
    }
    *count = n;
    return stmts;
}
