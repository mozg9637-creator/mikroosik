/* manjo.h - единый заголовок языка Manjo
 * Минималистичный интерпретируемый язык на чистом C (C99),
 * без внешних зависимостей кроме нескольких функций platform.c,
 * которые нужно переопределить под свою ОС/ядро.
 */
#ifndef MANJO_H
#define MANJO_H

#include <stddef.h>

/* ===================== Лексер ===================== */

typedef enum {
    TOK_EOF, TOK_NUMBER, TOK_STRING, TOK_IDENT,
    TOK_TRUE, TOK_FALSE, TOK_NIL,
    TOK_LET, TOK_FN, TOK_IF, TOK_ELSE, TOK_WHILE, TOK_FOR,
    TOK_RETURN, TOK_BREAK, TOK_CONTINUE, TOK_AND, TOK_OR, TOK_NOT,
    TOK_PLUS, TOK_MINUS, TOK_STAR, TOK_SLASH, TOK_PERCENT,
    TOK_ASSIGN, TOK_EQ, TOK_NEQ, TOK_LT, TOK_LE, TOK_GT, TOK_GE,
    TOK_LPAREN, TOK_RPAREN, TOK_LBRACE, TOK_RBRACE,
    TOK_LBRACKET, TOK_RBRACKET,
    TOK_COMMA, TOK_SEMI, TOK_DOT,
} TokenType;

typedef struct {
    TokenType type;
    const char *start;
    int length;
    int line;
    double num;
} Token;

typedef struct {
    const char *src;
    const char *cur;
    int line;
} Lexer;

void lexer_init(Lexer *lx, const char *src);
Token lexer_next(Lexer *lx);

/* ===================== AST ===================== */

typedef enum {
    EXPR_NUMBER, EXPR_STRING, EXPR_BOOL, EXPR_NIL, EXPR_IDENT,
    EXPR_ARRAY, EXPR_INDEX, EXPR_BINARY, EXPR_UNARY, EXPR_ASSIGN,
    EXPR_INDEX_ASSIGN, EXPR_CALL, EXPR_LOGICAL,
} ExprType;

typedef enum {
    STMT_EXPR, STMT_LET, STMT_BLOCK, STMT_IF, STMT_WHILE, STMT_FOR,
    STMT_FN, STMT_RETURN, STMT_BREAK, STMT_CONTINUE,
} StmtType;

typedef struct Expr Expr;
typedef struct Stmt Stmt;

struct Expr {
    ExprType type;
    int line;
    union {
        double number;
        struct { char *str; int len; } string;
        int boolean;
        char *ident;
        struct { Expr **items; int count; } array;
        struct { Expr *target; Expr *index; } index;
        struct { TokenType op; Expr *left; Expr *right; } binary;
        struct { TokenType op; Expr *right; } unary;
        struct { char *name; Expr *value; } assign;
        struct { Expr *target; Expr *index; Expr *value; } index_assign;
        struct { Expr *callee; Expr **args; int argc; } call;
        struct { TokenType op; Expr *left; Expr *right; } logical;
    } as;
};

struct Stmt {
    StmtType type;
    int line;
    union {
        Expr *expr;
        struct { char *name; Expr *init; } let;
        struct { Stmt **stmts; int count; } block;
        struct { Expr *cond; Stmt *then_b; Stmt *else_b; } if_s;
        struct { Expr *cond; Stmt *body; } while_s;
        struct { Stmt *init; Expr *cond; Expr *step; Stmt *body; } for_s;
        struct { char *name; char **params; int param_count; Stmt *body; } fn;
        Expr *ret;
    } as;
};

typedef struct {
    Lexer lx;
    Token cur;
    Token prev;
    int had_error;
} Parser;

void parser_init(Parser *p, const char *src);
Stmt **parser_parse_program(Parser *p, int *count);

/* ===================== Значения / окружение ===================== */

typedef enum { VAL_NIL, VAL_BOOL, VAL_NUM, VAL_STR, VAL_ARRAY, VAL_FUNC, VAL_NATIVE } ValueType;

typedef struct Value Value;
typedef struct Env Env;

typedef struct {
    char **params;
    int param_count;
    Stmt *body;
    Env *closure;
} FuncObj;

typedef Value (*NativeFn)(Value *args, int argc, int line);

typedef struct {
    Value *items;
    int count;
    int cap;
} ArrayObj;

struct Value {
    ValueType type;
    union {
        int boolean;
        double num;
        char *str;          /* nul-terminated, owned */
        ArrayObj *array;
        FuncObj *func;
        NativeFn native;
    } as;
};

typedef struct EnvEntry {
    char *name;
    Value value;
    struct EnvEntry *next;
} EnvEntry;

struct Env {
    EnvEntry *entries;
    Env *parent;
};

Env *env_new(Env *parent);
void env_define(Env *env, const char *name, Value v);
int  env_assign(Env *env, const char *name, Value v);
int  env_get(Env *env, const char *name, Value *out);

/* ===================== Интерпретатор ===================== */

typedef struct {
    Env *globals;
    int had_runtime_error;
    char error_msg[256];
} Interp;

void interp_init(Interp *it);
void interp_run(Interp *it, Stmt **program, int count);

/* ===================== Платформенный слой ===================== */
/* Эти функции реализованы в platform.c поверх libc по умолчанию.
 * Для своей ОС/ядра замени platform.c на обёртки над своими syscall'ами
 * (см. README.md, раздел "Портирование под свою ОС"). */

void   mj_write(const char *s, size_t len);   /* вывод строки        */
char  *mj_read_file(const char *path, size_t *out_len); /* чтение файла целиком, malloc */
void  *mj_alloc(size_t n);
void  *mj_realloc(void *p, size_t n);
void   mj_free(void *p);
double mj_time_seconds(void);                 /* монотонное время, сек */

#endif /* MANJO_H */
