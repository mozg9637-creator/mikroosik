#include "manjo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef enum { SIG_NONE, SIG_RETURN, SIG_BREAK, SIG_CONTINUE } Signal;

/* ===== конструкторы значений ===== */
static Value v_nil(void)      { Value v; v.type = VAL_NIL; return v; }
static Value v_bool(int b)    { Value v; v.type = VAL_BOOL; v.as.boolean = b; return v; }
static Value v_num(double n)  { Value v; v.type = VAL_NUM; v.as.num = n; return v; }
static Value v_str(const char *s) {
    Value v; v.type = VAL_STR;
    size_t len = strlen(s);
    v.as.str = (char *)mj_alloc(len + 1);
    memcpy(v.as.str, s, len + 1);
    return v;
}
static Value v_array_new(void) {
    Value v; v.type = VAL_ARRAY;
    v.as.array = (ArrayObj *)mj_alloc(sizeof(ArrayObj));
    v.as.array->items = NULL; v.as.array->count = 0; v.as.array->cap = 0;
    return v;
}
static void array_push(ArrayObj *a, Value item) {
    if (a->count == a->cap) {
        a->cap = a->cap ? a->cap * 2 : 4;
        a->items = (Value *)mj_realloc(a->items, sizeof(Value) * (size_t)a->cap);
    }
    a->items[a->count++] = item;
}

static int is_truthy(Value v) {
    switch (v.type) {
        case VAL_NIL: return 0;
        case VAL_BOOL: return v.as.boolean;
        case VAL_NUM: return v.as.num != 0.0;
        case VAL_STR: return v.as.str[0] != '\0';
        case VAL_ARRAY: return v.as.array->count != 0;
        default: return 1;
    }
}

static int values_equal(Value a, Value b) {
    if (a.type != b.type) return 0;
    switch (a.type) {
        case VAL_NIL: return 1;
        case VAL_BOOL: return a.as.boolean == b.as.boolean;
        case VAL_NUM: return a.as.num == b.as.num;
        case VAL_STR: return strcmp(a.as.str, b.as.str) == 0;
        default: return a.as.func == b.as.func; /* сравнение по адресу для array/func/native */
    }
}

/* форматирование числа без "лишних" .000000 */
static void num_to_buf(double n, char *buf, size_t bufsz) {
    if (n == (long long)n && fabs(n) < 1e15) {
        snprintf(buf, bufsz, "%lld", (long long)n);
    } else {
        snprintf(buf, bufsz, "%g", n);
    }
}

static void value_to_string(Value v, char *buf, size_t bufsz);

static void array_to_string(ArrayObj *a, char *buf, size_t bufsz) {
    size_t pos = 0;
    if (pos < bufsz) buf[pos++] = '[';
    for (int i = 0; i < a->count && pos < bufsz - 2; i++) {
        char item[256];
        value_to_string(a->items[i], item, sizeof(item));
        size_t l = strlen(item);
        if (pos + l >= bufsz - 2) break;
        memcpy(buf + pos, item, l); pos += l;
        if (i + 1 < a->count) { buf[pos++] = ','; buf[pos++] = ' '; }
    }
    if (pos < bufsz - 1) buf[pos++] = ']';
    buf[pos] = '\0';
}

static void value_to_string(Value v, char *buf, size_t bufsz) {
    switch (v.type) {
        case VAL_NIL: snprintf(buf, bufsz, "nil"); break;
        case VAL_BOOL: snprintf(buf, bufsz, v.as.boolean ? "true" : "false"); break;
        case VAL_NUM: num_to_buf(v.as.num, buf, bufsz); break;
        case VAL_STR: snprintf(buf, bufsz, "%s", v.as.str); break;
        case VAL_ARRAY: array_to_string(v.as.array, buf, bufsz); break;
        case VAL_FUNC: snprintf(buf, bufsz, "<fn>"); break;
        case VAL_NATIVE: snprintf(buf, bufsz, "<native fn>"); break;
    }
}

/* ===== ошибки времени выполнения ===== */
static Value runtime_error(Interp *it, int line, const char *msg) {
    if (!it->had_runtime_error) {
        it->had_runtime_error = 1;
        snprintf(it->error_msg, sizeof(it->error_msg), "[строка %d] Ошибка выполнения: %s", line, msg);
    }
    return v_nil();
}

/* ===== встроенные функции ===== */
static Value native_print(Value *args, int argc, int line) {
    (void)line;
    for (int i = 0; i < argc; i++) {
        char buf[1024];
        value_to_string(args[i], buf, sizeof(buf));
        mj_write(buf, strlen(buf));
        if (i + 1 < argc) mj_write(" ", 1);
    }
    mj_write("\n", 1);
    return v_nil();
}
static Value native_len(Value *args, int argc, int line) {
    if (argc != 1) return v_num(0);
    Value a = args[0];
    if (a.type == VAL_STR) return v_num((double)strlen(a.as.str));
    if (a.type == VAL_ARRAY) return v_num((double)a.as.array->count);
    (void)line;
    return v_num(0);
}
static Value native_push(Value *args, int argc, int line) {
    (void)line;
    if (argc != 2 || args[0].type != VAL_ARRAY) return v_nil();
    array_push(args[0].as.array, args[1]);
    return args[0];
}
static Value native_pop(Value *args, int argc, int line) {
    (void)line;
    if (argc != 1 || args[0].type != VAL_ARRAY || args[0].as.array->count == 0) return v_nil();
    ArrayObj *a = args[0].as.array;
    return a->items[--a->count];
}
static Value native_str(Value *args, int argc, int line) {
    (void)line;
    if (argc != 1) return v_str("");
    char buf[1024];
    value_to_string(args[0], buf, sizeof(buf));
    return v_str(buf);
}
static Value native_num(Value *args, int argc, int line) {
    (void)line;
    if (argc != 1) return v_num(0);
    if (args[0].type == VAL_NUM) return args[0];
    if (args[0].type == VAL_STR) return v_num(atof(args[0].as.str));
    if (args[0].type == VAL_BOOL) return v_num(args[0].as.boolean ? 1 : 0);
    return v_num(0);
}
static Value native_sqrt(Value *args, int argc, int line) { (void)line; return argc==1 ? v_num(sqrt(args[0].as.num)) : v_num(0); }
static Value native_floor(Value *args, int argc, int line) { (void)line; return argc==1 ? v_num(floor(args[0].as.num)) : v_num(0); }
static Value native_abs(Value *args, int argc, int line) { (void)line; return argc==1 ? v_num(fabs(args[0].as.num)) : v_num(0); }
static Value native_time(Value *args, int argc, int line) { (void)args; (void)argc; (void)line; return v_num(mj_time_seconds()); }
static Value native_random(Value *args, int argc, int line) { (void)args; (void)argc; (void)line; return v_num((double)rand() / ((double)RAND_MAX + 1.0)); }

static void define_native(Env *g, const char *name, NativeFn fn) {
    Value v; v.type = VAL_NATIVE; v.as.native = fn;
    env_define(g, name, v);
}

void interp_init(Interp *it) {
    it->globals = env_new(NULL);
    it->had_runtime_error = 0;
    it->error_msg[0] = '\0';
    define_native(it->globals, "print", native_print);
    define_native(it->globals, "len", native_len);
    define_native(it->globals, "push", native_push);
    define_native(it->globals, "pop", native_pop);
    define_native(it->globals, "str", native_str);
    define_native(it->globals, "num", native_num);
    define_native(it->globals, "sqrt", native_sqrt);
    define_native(it->globals, "floor", native_floor);
    define_native(it->globals, "abs", native_abs);
    define_native(it->globals, "time", native_time);
    define_native(it->globals, "random", native_random);
}

/* ===== вычисление выражений ===== */
static Value eval_expr(Interp *it, Expr *e, Env *env);
static Signal exec_stmt(Interp *it, Stmt *s, Env *env, Value *ret_val);

static Value call_function(Interp *it, Value callee, Value *args, int argc, int line) {
    if (it->had_runtime_error) return v_nil();
    if (callee.type == VAL_NATIVE) return callee.as.native(args, argc, line);
    if (callee.type != VAL_FUNC) return runtime_error(it, line, "попытка вызвать не-функцию");
    FuncObj *f = callee.as.func;
    if (argc != f->param_count) return runtime_error(it, line, "неверное число аргументов");
    Env *call_env = env_new(f->closure);
    for (int i = 0; i < f->param_count; i++) env_define(call_env, f->params[i], args[i]);
    Value ret = v_nil();
    exec_stmt(it, f->body, call_env, &ret);
    return ret;
}

static Value eval_binary(Interp *it, TokenType op, Value l, Value r, int line) {
    if (op == TOK_PLUS && l.type == VAL_STR && r.type == VAL_STR) {
        size_t la = strlen(l.as.str), lb = strlen(r.as.str);
        char *buf = (char *)mj_alloc(la + lb + 1);
        memcpy(buf, l.as.str, la);
        memcpy(buf + la, r.as.str, lb + 1);
        Value v; v.type = VAL_STR; v.as.str = buf;
        return v;
    }
    if (op == TOK_PLUS && l.type == VAL_STR) {
        char rb[256]; value_to_string(r, rb, sizeof(rb));
        char buf[1280]; snprintf(buf, sizeof(buf), "%s%s", l.as.str, rb);
        return v_str(buf);
    }
    if (op == TOK_EQ) return v_bool(values_equal(l, r));
    if (op == TOK_NEQ) return v_bool(!values_equal(l, r));

    if (l.type != VAL_NUM || r.type != VAL_NUM)
        return runtime_error(it, line, "операнды должны быть числами");
    double a = l.as.num, b = r.as.num;
    switch (op) {
        case TOK_PLUS: return v_num(a + b);
        case TOK_MINUS: return v_num(a - b);
        case TOK_STAR: return v_num(a * b);
        case TOK_SLASH:
            if (b == 0) return runtime_error(it, line, "деление на ноль");
            return v_num(a / b);
        case TOK_PERCENT:
            if (b == 0) return runtime_error(it, line, "деление на ноль");
            return v_num(fmod(a, b));
        case TOK_LT: return v_bool(a < b);
        case TOK_LE: return v_bool(a <= b);
        case TOK_GT: return v_bool(a > b);
        case TOK_GE: return v_bool(a >= b);
        default: return runtime_error(it, line, "неизвестный оператор");
    }
}

static Value eval_expr(Interp *it, Expr *e, Env *env) {
    if (it->had_runtime_error) return v_nil();
    switch (e->type) {
        case EXPR_NUMBER: return v_num(e->as.number);
        case EXPR_STRING: return v_str(e->as.string.str);
        case EXPR_BOOL: return v_bool(e->as.boolean);
        case EXPR_NIL: return v_nil();
        case EXPR_IDENT: {
            Value v;
            if (!env_get(env, e->as.ident, &v)) {
                char msg[128]; snprintf(msg, sizeof(msg), "неизвестная переменная '%s'", e->as.ident);
                return runtime_error(it, e->line, msg);
            }
            return v;
        }
        case EXPR_ARRAY: {
            Value arr = v_array_new();
            for (int i = 0; i < e->as.array.count; i++)
                array_push(arr.as.array, eval_expr(it, e->as.array.items[i], env));
            return arr;
        }
        case EXPR_INDEX: {
            Value t = eval_expr(it, e->as.index.target, env);
            Value idx = eval_expr(it, e->as.index.index, env);
            if (t.type == VAL_ARRAY) {
                int i = (int)idx.as.num;
                if (idx.type != VAL_NUM || i < 0 || i >= t.as.array->count)
                    return runtime_error(it, e->line, "индекс массива вне диапазона");
                return t.as.array->items[i];
            }
            if (t.type == VAL_STR) {
                int i = (int)idx.as.num;
                int len = (int)strlen(t.as.str);
                if (idx.type != VAL_NUM || i < 0 || i >= len)
                    return runtime_error(it, e->line, "индекс строки вне диапазона");
                char buf[2] = { t.as.str[i], '\0' };
                return v_str(buf);
            }
            return runtime_error(it, e->line, "индексирование недоступно для этого типа");
        }
        case EXPR_BINARY: {
            Value l = eval_expr(it, e->as.binary.left, env);
            Value r = eval_expr(it, e->as.binary.right, env);
            return eval_binary(it, e->as.binary.op, l, r, e->line);
        }
        case EXPR_LOGICAL: {
            Value l = eval_expr(it, e->as.logical.left, env);
            if (e->as.logical.op == TOK_AND) {
                if (!is_truthy(l)) return l;
                return eval_expr(it, e->as.logical.right, env);
            } else {
                if (is_truthy(l)) return l;
                return eval_expr(it, e->as.logical.right, env);
            }
        }
        case EXPR_UNARY: {
            Value r = eval_expr(it, e->as.unary.right, env);
            if (e->as.unary.op == TOK_MINUS) {
                if (r.type != VAL_NUM) return runtime_error(it, e->line, "унарный минус требует число");
                return v_num(-r.as.num);
            }
            return v_bool(!is_truthy(r));
        }
        case EXPR_ASSIGN: {
            Value v = eval_expr(it, e->as.assign.value, env);
            if (!env_assign(env, e->as.assign.name, v)) {
                char msg[128]; snprintf(msg, sizeof(msg), "присваивание неизвестной переменной '%s'", e->as.assign.name);
                return runtime_error(it, e->line, msg);
            }
            return v;
        }
        case EXPR_INDEX_ASSIGN: {
            Value t = eval_expr(it, e->as.index_assign.target, env);
            Value idx = eval_expr(it, e->as.index_assign.index, env);
            Value v = eval_expr(it, e->as.index_assign.value, env);
            if (t.type != VAL_ARRAY) return runtime_error(it, e->line, "индексное присваивание доступно только для массивов");
            int i = (int)idx.as.num;
            if (idx.type != VAL_NUM || i < 0 || i >= t.as.array->count)
                return runtime_error(it, e->line, "индекс массива вне диапазона");
            t.as.array->items[i] = v;
            return v;
        }
        case EXPR_CALL: {
            Value callee = eval_expr(it, e->as.call.callee, env);
            Value *args = (Value *)mj_alloc(sizeof(Value) * (size_t)(e->as.call.argc > 0 ? e->as.call.argc : 1));
            for (int i = 0; i < e->as.call.argc; i++) args[i] = eval_expr(it, e->as.call.args[i], env);
            Value r = call_function(it, callee, args, e->as.call.argc, e->line);
            mj_free(args);
            return r;
        }
    }
    return v_nil();
}

/* ===== выполнение операторов ===== */
static Signal exec_stmt(Interp *it, Stmt *s, Env *env, Value *ret_val) {
    if (it->had_runtime_error) return SIG_NONE;
    switch (s->type) {
        case STMT_EXPR:
            eval_expr(it, s->as.expr, env);
            return SIG_NONE;
        case STMT_LET: {
            Value v = s->as.let.init ? eval_expr(it, s->as.let.init, env) : v_nil();
            env_define(env, s->as.let.name, v);
            return SIG_NONE;
        }
        case STMT_BLOCK: {
            Env *block_env = env_new(env);
            for (int i = 0; i < s->as.block.count; i++) {
                Signal sig = exec_stmt(it, s->as.block.stmts[i], block_env, ret_val);
                if (sig != SIG_NONE || it->had_runtime_error) return sig;
            }
            return SIG_NONE;
        }
        case STMT_IF: {
            Value c = eval_expr(it, s->as.if_s.cond, env);
            if (it->had_runtime_error) return SIG_NONE;
            if (is_truthy(c)) return exec_stmt(it, s->as.if_s.then_b, env, ret_val);
            else if (s->as.if_s.else_b) return exec_stmt(it, s->as.if_s.else_b, env, ret_val);
            return SIG_NONE;
        }
        case STMT_WHILE: {
            while (!it->had_runtime_error && is_truthy(eval_expr(it, s->as.while_s.cond, env))) {
                Signal sig = exec_stmt(it, s->as.while_s.body, env, ret_val);
                if (sig == SIG_RETURN) return sig;
                if (sig == SIG_BREAK) break;
                /* SIG_CONTINUE и SIG_NONE: продолжаем цикл */
            }
            return SIG_NONE;
        }
        case STMT_FOR: {
            Env *for_env = env_new(env);
            if (s->as.for_s.init) exec_stmt(it, s->as.for_s.init, for_env, ret_val);
            while (!it->had_runtime_error &&
                   (s->as.for_s.cond == NULL || is_truthy(eval_expr(it, s->as.for_s.cond, for_env)))) {
                Signal sig = exec_stmt(it, s->as.for_s.body, for_env, ret_val);
                if (sig == SIG_RETURN) return sig;
                if (sig == SIG_BREAK) break;
                if (s->as.for_s.step) eval_expr(it, s->as.for_s.step, for_env);
            }
            return SIG_NONE;
        }
        case STMT_FN: {
            FuncObj *f = (FuncObj *)mj_alloc(sizeof(FuncObj));
            f->params = s->as.fn.params;
            f->param_count = s->as.fn.param_count;
            f->body = s->as.fn.body;
            f->closure = env;
            Value v; v.type = VAL_FUNC; v.as.func = f;
            env_define(env, s->as.fn.name, v);
            return SIG_NONE;
        }
        case STMT_RETURN:
            *ret_val = s->as.ret ? eval_expr(it, s->as.ret, env) : v_nil();
            return SIG_RETURN;
        case STMT_BREAK: return SIG_BREAK;
        case STMT_CONTINUE: return SIG_CONTINUE;
    }
    return SIG_NONE;
}

void interp_run(Interp *it, Stmt **program, int count) {
    Value dummy = v_nil();
    for (int i = 0; i < count && !it->had_runtime_error; i++) {
        exec_stmt(it, program[i], it->globals, &dummy);
    }
    if (it->had_runtime_error) {
        fprintf(stderr, "%s\n", it->error_msg);
    }
}
