#include "manjo.h"
#include <stdlib.h>
#include <string.h>

/* локальная замена strdup, чтобы не тянуть POSIX-расширения libc
 * (на минималистичном libc для своей ОС strdup может отсутствовать) */
static char *dup_str(const char *s) {
    size_t len = strlen(s);
    char *out = (char *)malloc(len + 1);
    memcpy(out, s, len + 1);
    return out;
}

Env *env_new(Env *parent) {
    Env *e = (Env *)malloc(sizeof(Env));
    e->entries = NULL;
    e->parent = parent;
    return e;
}

void env_define(Env *env, const char *name, Value v) {
    /* переопределение в текущей области допустимо (перезаписываем) */
    for (EnvEntry *e = env->entries; e; e = e->next) {
        if (strcmp(e->name, name) == 0) { e->value = v; return; }
    }
    EnvEntry *e = (EnvEntry *)malloc(sizeof(EnvEntry));
    e->name = dup_str(name);
    e->value = v;
    e->next = env->entries;
    env->entries = e;
}

int env_assign(Env *env, const char *name, Value v) {
    for (Env *cur = env; cur; cur = cur->parent) {
        for (EnvEntry *e = cur->entries; e; e = e->next) {
            if (strcmp(e->name, name) == 0) { e->value = v; return 1; }
        }
    }
    return 0;
}

int env_get(Env *env, const char *name, Value *out) {
    for (Env *cur = env; cur; cur = cur->parent) {
        for (EnvEntry *e = cur->entries; e; e = e->next) {
            if (strcmp(e->name, name) == 0) { *out = e->value; return 1; }
        }
    }
    return 0;
}
