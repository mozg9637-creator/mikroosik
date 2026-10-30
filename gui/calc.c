#include "calc.h"
#include "settings.h"

#define CALC_HIST_N     6
#define CALC_HIST_LEN   24
#define CALC_DIGITS_MAX 15
#define KEY_W           58
#define KEY_H           40
#define KEY_GAP         4
#define KEYS_X          12
#define KEYS_Y          84
#define HIST_X          268

typedef struct {
    int64_t acc;
    int64_t cur;
    int64_t lhs;
    int64_t rhs;
    char    op;
    int     has_acc;
    int     typing;
    int     error;
    int     digits;
    char    hist[CALC_HIST_N][CALC_HIST_LEN];
    int     hist_count;
} calc_state_t;

static calc_state_t cs;

static const char* keypad[4][4] = {
    { "7", "8", "9", "/" },
    { "4", "5", "6", "*" },
    { "1", "2", "3", "-" },
    { "C", "0", "=", "+" }
};

static int str_len(const char* s) { int n = 0; while (s[n]) n++; return n; }

static void str_append(char* dst, int* pos, int max, const char* src) {
    while (*src && *pos < max - 1) dst[(*pos)++] = *src++;
    dst[*pos] = 0;
}

static void int_to_str(int64_t v, char* out, int max) {
    char tmp[24];
    int i = 0, neg = v < 0;
    uint64_t u = neg ? (uint64_t)(-(v + 1)) + 1 : (uint64_t)v;
    do { tmp[i++] = '0' + (u % 10); u /= 10; } while (u > 0 && i < 22);
    int pos = 0;
    if (neg) out[pos++] = '-';
    while (i > 0 && pos < max - 1) out[pos++] = tmp[--i];
    out[pos] = 0;
}

static void history_push(const char* line) {
    if (cs.hist_count < CALC_HIST_N) {
        int k = cs.hist_count++;
        int p = 0; str_append(cs.hist[k], &p, CALC_HIST_LEN, line);
    } else {
        for (int i = 1; i < CALC_HIST_N; i++) {
            int p = 0; str_append(cs.hist[i - 1], &p, CALC_HIST_LEN, cs.hist[i]);
        }
        int p = 0; str_append(cs.hist[CALC_HIST_N - 1], &p, CALC_HIST_LEN, line);
    }
}

/* Returns 0 on error (division by zero, overflow). */
static int eval_op(int64_t a, char op, int64_t b, int64_t* out) {
    switch (op) {
        case '+': return !__builtin_add_overflow(a, b, out);
        case '-': return !__builtin_sub_overflow(a, b, out);
        case '*': return !__builtin_mul_overflow(a, b, out);
        case '/':
            if (b == 0) return 0;
            *out = a / b;
            return 1;
    }
    return 0;
}

static void calc_clear(void) {
    cs.acc = 0; cs.cur = 0; cs.op = 0;
    cs.has_acc = 0; cs.typing = 0; cs.error = 0; cs.digits = 0;
}

static void press_digit(int d) {
    if (cs.error) calc_clear();
    if (!cs.typing) { cs.cur = 0; cs.digits = 0; cs.typing = 1; }
    if (cs.digits >= CALC_DIGITS_MAX) return;
    cs.cur = cs.cur * 10 + d;
    cs.digits++;
}

static void press_backspace(void) {
    if (cs.error) { calc_clear(); return; }
    if (!cs.typing) return;
    cs.cur /= 10;
    if (cs.digits > 0) cs.digits--;
    if (cs.cur == 0) cs.digits = 0;
}

static void press_op(char op) {
    if (cs.error) return;
    if (cs.has_acc && cs.typing && cs.op) {
        int64_t r;
        if (!eval_op(cs.acc, cs.op, cs.cur, &r)) { cs.error = 1; return; }
        cs.acc = r;
    } else if (!cs.has_acc) {
        cs.acc = cs.cur;
    }
    cs.has_acc = 1;
    cs.op = op;
    cs.typing = 0;
    cs.digits = 0;
}

static void press_equals(void) {
    if (cs.error || !cs.has_acc || !cs.op) return;
    if (!cs.typing) cs.cur = cs.acc;
    int64_t r;
    if (!eval_op(cs.acc, cs.op, cs.cur, &r)) { cs.error = 1; return; }

    char line[CALC_HIST_LEN];
    char a[16], b[16], res[16];
    int_to_str(cs.acc, a, 16);
    int_to_str(cs.cur, b, 16);
    int_to_str(r, res, 16);
    int p = 0;
    str_append(line, &p, CALC_HIST_LEN, a);
    line[p] = 0;
    str_append(line, &p, CALC_HIST_LEN, cs.op == '*' ? "x" : (cs.op == '/' ? "/" : (cs.op == '+' ? "+" : "-")));
    str_append(line, &p, CALC_HIST_LEN, b);
    str_append(line, &p, CALC_HIST_LEN, "=");
    str_append(line, &p, CALC_HIST_LEN, res);
    history_push(line);

    cs.acc = r;
    cs.cur = r;
    cs.has_acc = 0;
    cs.op = 0;
    cs.typing = 0;
    cs.digits = 0;
}

static void press_key(const char* label) {
    char c = label[0];
    if (c >= '0' && c <= '9') press_digit(c - '0');
    else if (c == 'C') calc_clear();
    else if (c == '=') press_equals();
    else press_op(c);
}

void calc_handle_key(char c) {
    if (c >= '0' && c <= '9')                       press_digit(c - '0');
    else if (c == '+' || c == '-' || c == '*' || c == '/') press_op(c);
    else if (c == '\n' || c == '=')                 press_equals();
    else if (c == '\b')                             press_backspace();
    else if (c == 27 || c == 'c' || c == 'C')       calc_clear();
}

static void display_text(char* out, int max) {
    int64_t v = (cs.typing || !cs.has_acc) ? cs.cur : cs.acc;
    int p = 0;
    if (cs.error) { out[0] = 0; str_append(out, &p, max, "Error"); return; }
    int_to_str(v, out, max);
}

void calc_render(gfx_context_t* gfx, int x, int y, int w, int h) {
    (void)h;
    gfx_fill_rect(gfx, x, y, w, h, 0xF2F2F2);

    gfx_fill_rect(gfx, x + KEYS_X, y + 12, w - 2 * KEYS_X - 110, 60, 0xFFFFFF);
    gfx_draw_rect(gfx, x + KEYS_X, y + 12, w - 2 * KEYS_X - 110, 60, 0xC8C8C8);

    char disp[24];
    display_text(disp, sizeof(disp));
    int dlen = str_len(disp);
    int dw = w - 2 * KEYS_X - 110;
    int tx = x + KEYS_X + dw - 10 - dlen * 8;
    if (tx < x + KEYS_X + 6) tx = x + KEYS_X + 6;
    gfx_draw_string(gfx, tx, y + 12 + 26, disp, COLOR_BLACK);

    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            const char* label = keypad[r][c];
            int kx = x + KEYS_X + c * (KEY_W + KEY_GAP);
            int ky = y + KEYS_Y + r * (KEY_H + KEY_GAP);
            uint32_t bg = 0xFFFFFF, fg = COLOR_BLACK;
            if (label[0] == '=' || label[0] == '+' || label[0] == '-' ||
                label[0] == '*' || label[0] == '/') {
                bg = g_accent_color; fg = COLOR_BLACK;
            } else if (label[0] == 'C') {
                bg = 0xFF5C7A; fg = COLOR_WHITE;
            }
            gfx_fill_rounded_rect(gfx, kx, ky, KEY_W, KEY_H, 6, bg);
            gfx_draw_string(gfx, kx + KEY_W / 2 - 4, ky + KEY_H / 2 - 4, label, fg);
        }
    }

    int hx = x + HIST_X;
    gfx_draw_string(gfx, hx, y + KEYS_Y, "History", COLOR_BLACK);
    for (int i = 0; i < cs.hist_count; i++) {
        char line[14];
        int p = 0;
        str_append(line, &p, 14, cs.hist[i]);
        gfx_draw_string(gfx, hx, y + KEYS_Y + 20 + i * 16, line, 0x444444);
    }
}

int calc_handle_click(int mx, int my, int x, int y, int w, int h) {
    (void)w; (void)h;
    int rx = mx - x, ry = my - y;
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            int kx = KEYS_X + c * (KEY_W + KEY_GAP);
            int ky = KEYS_Y + r * (KEY_H + KEY_GAP);
            if (rx >= kx && rx < kx + KEY_W && ry >= ky && ry < ky + KEY_H) {
                press_key(keypad[r][c]);
                return 1;
            }
        }
    }
    return 0;
}
