/* mj_platform.c - реализация 6 платформенных функций Manjo (mj_write,
 * mj_read_file, mj_alloc/realloc/free, mj_time_seconds) поверх примитивов
 * MiniOS, плюс mj_run_source() - точка входа, которую вызывает команда
 * "run" из kernel/console_cmd.c.
 *
 * mj_write не может принимать ctx (таков контракт manjo.h), поэтому вывод
 * скрипта временно "привязывается" к тому же console_print_fn/ctx, что и
 * вызвавшая run-команда (окно CMD или полноэкранная консоль DOS-режима -
 * это один и тот же обработчик, см. kernel/console_cmd.h). fprintf(stderr,
 * ...) из parser.c/interp.c (ошибки разбора и выполнения) идёт туда же,
 * через mj_write - см. kernel/manjo/mjlibc.c. */
#include "manjo.h"
#include "../console_cmd.h"
#include "../fs.h"
#include "../pit.h"
#include <stdlib.h>

static console_print_fn g_mj_print = 0;
static void *g_mj_print_ctx = 0;

void mj_write(const char *s, size_t len) {
    static char buf[1024];
    size_t n = len < sizeof(buf) - 1 ? len : sizeof(buf) - 1;
    for (size_t i = 0; i < n; i++) buf[i] = s[i];
    buf[n] = 0;
    if (g_mj_print) g_mj_print(g_mj_print_ctx, buf);
}

char *mj_read_file(const char *path, size_t *out_len) {
    char *buf = (char *)malloc(FS_SLOT_BYTES);
    if (!buf) return NULL;
    int len = fs_load(path, buf, FS_SLOT_BYTES);
    if (len < 0) { free(buf); return NULL; }
    if (out_len) *out_len = (size_t)len;
    return buf;
}

void *mj_alloc(size_t n) { return malloc(n); }
void *mj_realloc(void *p, size_t n) { return realloc(p, n); }
void  mj_free(void *p) { free(p); }

double mj_time_seconds(void) {
    /* pit_init(60) выставлен в kernel.c - см. комментарий там же. */
    return (double)pit_get_ticks() / 60.0;
}

void mj_run_source(const char *src, console_print_fn print, void *ctx) {
    g_mj_print = print;
    g_mj_print_ctx = ctx;

    Parser p;
    parser_init(&p, src);
    int count = 0;
    Stmt **program = parser_parse_program(&p, &count);

    if (!p.had_error) {
        Interp it;
        interp_init(&it);
        interp_run(&it, program, count);
    }

    g_mj_print = 0;
    g_mj_print_ctx = 0;
}
