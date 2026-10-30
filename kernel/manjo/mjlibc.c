/* mjlibc.c - крошечная свободностоящая реализация той горстки функций
 * стандартной библиотеки C, которые нужны языку Manjo (lexer/parser/env/
 * interp.c), но которых нет в MiniOS (ядро собирается с -nostdlib и не
 * тянет ничью libc). Компилируется ТОЛЬКО для файлов Manjo, с приоритетом
 * заголовков kernel/manjo/shim (см. правило сборки в Makefile) - на
 * остальное ядро не влияет и с ним не конфликтует (там своих malloc/strlen
 * никто не вызывает).
 *
 * Аллокатор - простой bump-allocator без освобождения памяти во время
 * работы: это осознанное ограничение самого Manjo (см. README.md языка,
 * раздел "Известные ограничения") - приемлемо для скриптов ограниченной
 * длительности, какими и являются приложения .bbbd. */
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h> /* наш шим: typedef FILE, extern stderr/stdout, snprintf/fprintf */

/* ===================== куча (malloc/realloc/free) ===================== */

#define MJ_HEAP_BYTES (3u * 1024u * 1024u) /* 3 МБ - с запасом для скриптов */

static unsigned char mj_heap[MJ_HEAP_BYTES];
static size_t mj_heap_off = 0;

typedef struct { size_t size; } mj_block_hdr_t;

static size_t mj_align8(size_t n) { return (n + 7u) & ~(size_t)7u; }

void *malloc(size_t n) {
    size_t need = mj_align8(sizeof(mj_block_hdr_t) + n);
    if (mj_heap_off + need > MJ_HEAP_BYTES) return NULL; /* куча кончилась */
    mj_block_hdr_t *hdr = (mj_block_hdr_t *)(mj_heap + mj_heap_off);
    hdr->size = n;
    mj_heap_off += need;
    return (void *)(hdr + 1);
}

void free(void *p) {
    (void)p; /* намеренно no-op, см. комментарий вверху файла */
}

void *realloc(void *p, size_t n) {
    if (!p) return malloc(n);
    mj_block_hdr_t *hdr = ((mj_block_hdr_t *)p) - 1;
    if (n <= hdr->size) return p;
    void *np = malloc(n);
    if (!np) return NULL;
    unsigned char *dst = (unsigned char *)np;
    unsigned char *src = (unsigned char *)p;
    for (size_t i = 0; i < hdr->size; i++) dst[i] = src[i];
    return np;
}

void *calloc(size_t n, size_t sz) {
    size_t total = n * sz;
    unsigned char *p = (unsigned char *)malloc(total);
    if (!p) return NULL;
    for (size_t i = 0; i < total; i++) p[i] = 0;
    return p;
}

/* ===================== rand (LCG) ===================== */

static unsigned long mj_rand_state = 12345;
void srand(unsigned seed) { mj_rand_state = seed; }
int rand(void) {
    mj_rand_state = mj_rand_state * 1103515245UL + 12345UL;
    return (int)((mj_rand_state >> 16) & 32767);
}

/* ===================== строки/память ===================== */

size_t strlen(const char *s) {
    size_t n = 0;
    while (s[n]) n++;
    return n;
}

int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t n) {
    while (n && *a && *a == *b) { a++; b++; n--; }
    if (n == 0) return 0;
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

void *memcpy(void *dst, const void *src, size_t n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
    return dst;
}

void *memset(void *dst, int c, size_t n) {
    unsigned char *d = (unsigned char *)dst;
    for (size_t i = 0; i < n; i++) d[i] = (unsigned char)c;
    return dst;
}

/* ===================== ctype ===================== */

int isalpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
int isdigit(int c) { return c >= '0' && c <= '9'; }
int isalnum(int c) { return isalpha(c) || isdigit(c); }

/* ===================== math ===================== */

double fabs(double x) { return x < 0 ? -x : x; }

double floor(double x) {
    long long i = (long long)x;
    double di = (double)i;
    if (di > x) di -= 1.0;
    return di;
}

double fmod(double a, double b) {
    if (b == 0) return 0;
    double q = a / b;
    double iq = floor(q);
    return a - iq * b;
}

double sqrt(double x) {
    if (x <= 0) return 0;
    double guess = x;
    for (int i = 0; i < 30; i++) {
        guess = 0.5 * (guess + x / guess);
    }
    return guess;
}

/* ===================== atof ===================== */

double atof(const char *s) {
    while (*s == ' ' || *s == '\t') s++;
    int neg = 0;
    if (*s == '-') { neg = 1; s++; } else if (*s == '+') { s++; }

    double intpart = 0;
    while (*s >= '0' && *s <= '9') { intpart = intpart * 10 + (*s - '0'); s++; }

    double frac = 0, scale = 1;
    if (*s == '.') {
        s++;
        while (*s >= '0' && *s <= '9') { frac = frac * 10 + (*s - '0'); scale *= 10; s++; }
    }

    double val = intpart + frac / scale;

    if (*s == 'e' || *s == 'E') {
        s++;
        int esign = 1;
        if (*s == '-') { esign = -1; s++; } else if (*s == '+') { s++; }
        int e = 0;
        while (*s >= '0' && *s <= '9') { e = e * 10 + (*s - '0'); s++; }
        double mul = 1;
        for (int i = 0; i < e; i++) mul *= 10;
        val = (esign > 0) ? val * mul : val / mul;
    }

    return neg ? -val : val;
}

/* ===================== snprintf / fprintf =====================
 * Поддерживает только то, что реально использует Manjo: %d, %lld, %u,
 * %s, %c, %g/%f (общий формат double), %%. Этого достаточно для
 * interp.c/parser.c без изменения их исходников. */

static void out_char(char *buf, size_t size, size_t *pos, char c) {
    if (*pos + 1 < size) buf[*pos] = c;
    (*pos)++;
}
static void out_str(char *buf, size_t size, size_t *pos, const char *s) {
    while (*s) out_char(buf, size, pos, *s++);
}
static void out_uint(char *buf, size_t size, size_t *pos, unsigned long long v) {
    char tmp[32]; int n = 0;
    if (v == 0) tmp[n++] = '0';
    while (v) { tmp[n++] = (char)('0' + (int)(v % 10)); v /= 10; }
    while (n > 0) out_char(buf, size, pos, tmp[--n]);
}
static void out_int(char *buf, size_t size, size_t *pos, long long v) {
    if (v < 0) { out_char(buf, size, pos, '-'); out_uint(buf, size, pos, (unsigned long long)(-v)); }
    else out_uint(buf, size, pos, (unsigned long long)v);
}

/* Форматирует double примерно как printf("%g", ...): до 6 значащих цифр,
 * без хвостовых нулей, с переключением на научную запись вне диапазона
 * [1e-4, 1e6) - этого достаточно для вывода игровых/скриптовых чисел. */
static void out_double_g(char *buf, size_t size, size_t *pos, double val) {
    if (val < 0) { out_char(buf, size, pos, '-'); val = -val; }
    if (val == 0) { out_char(buf, size, pos, '0'); return; }

    int exp = 0;
    double v = val;
    while (v >= 10.0) { v /= 10.0; exp++; }
    while (v < 1.0)   { v *= 10.0; exp--; }

    const int PREC = 6;
    long long mant = (long long)(v * 100000.0 + 0.5); /* 10^(PREC-1) */
    if (mant >= 1000000LL) { mant /= 10; exp++; }

    char digits[8];
    for (int i = PREC - 1; i >= 0; i--) { digits[i] = (char)('0' + (int)(mant % 10)); mant /= 10; }

    int ndigits = PREC;
    while (ndigits > 1 && digits[ndigits - 1] == '0') ndigits--;

    if (exp < -4 || exp >= PREC) {
        out_char(buf, size, pos, digits[0]);
        if (ndigits > 1) {
            out_char(buf, size, pos, '.');
            for (int i = 1; i < ndigits; i++) out_char(buf, size, pos, digits[i]);
        }
        out_char(buf, size, pos, 'e');
        out_char(buf, size, pos, exp < 0 ? '-' : '+');
        int ae = exp < 0 ? -exp : exp;
        if (ae < 10) out_char(buf, size, pos, '0');
        out_uint(buf, size, pos, (unsigned long long)ae);
    } else if (exp >= 0) {
        for (int i = 0; i < ndigits || i <= exp; i++) {
            if (i == exp + 1) out_char(buf, size, pos, '.');
            out_char(buf, size, pos, i < ndigits ? digits[i] : '0');
        }
    } else {
        out_str(buf, size, pos, "0.");
        for (int i = 0; i < -exp - 1; i++) out_char(buf, size, pos, '0');
        for (int i = 0; i < ndigits; i++) out_char(buf, size, pos, digits[i]);
    }
}

static int mj_vsnprintf(char *buf, size_t size, const char *fmt, va_list ap) {
    size_t pos = 0;
    while (*fmt) {
        if (*fmt != '%') { out_char(buf, size, &pos, *fmt++); continue; }
        fmt++;
        if (fmt[0] == 'l' && fmt[1] == 'l') {
            fmt += 2;
            if (*fmt == 'd') { long long v = va_arg(ap, long long); out_int(buf, size, &pos, v); fmt++; }
            else if (*fmt == 'u') { unsigned long long v = va_arg(ap, unsigned long long); out_uint(buf, size, &pos, v); fmt++; }
            else { out_char(buf, size, &pos, '%'); }
            continue;
        }
        switch (*fmt) {
            case 'd': { int v = va_arg(ap, int); out_int(buf, size, &pos, v); break; }
            case 'u': { unsigned v = va_arg(ap, unsigned); out_uint(buf, size, &pos, v); break; }
            case 's': { const char *s = va_arg(ap, const char *); out_str(buf, size, &pos, s ? s : "(null)"); break; }
            case 'c': { int c = va_arg(ap, int); out_char(buf, size, &pos, (char)c); break; }
            case 'g': case 'f': { double v = va_arg(ap, double); out_double_g(buf, size, &pos, v); break; }
            case '%': out_char(buf, size, &pos, '%'); break;
            default: out_char(buf, size, &pos, '%'); out_char(buf, size, &pos, *fmt); break;
        }
        fmt++;
    }
    if (size > 0) buf[pos < size ? pos : size - 1] = 0;
    return (int)pos;
}

int snprintf(char *buf, size_t size, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    int r = mj_vsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return r;
}

/* Заглушки-метки: у нас нет настоящих потоков, только один вывод (см.
 * mj_write в mj_platform.c), но код Manjo ожидает символы stderr/stdout. */
FILE *stderr = (FILE *)1;
FILE *stdout = (FILE *)1;

void mj_write(const char *s, size_t len); /* из mj_platform.c */

int fprintf(FILE *stream, const char *fmt, ...) {
    (void)stream;
    char buf[512];
    va_list ap; va_start(ap, fmt);
    int r = mj_vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    mj_write(buf, strlen(buf));
    return r;
}
