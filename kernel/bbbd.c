#include "bbbd.h"
#include "fs.h"

extern const int bbbd_builtin_count;
extern const char* const bbbd_builtin_names[];
extern const char* const bbbd_builtin_src[];

static int streq(const char* a, const char* b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

int bbbd_builtin_count_get(void) { return bbbd_builtin_count; }
const char* bbbd_builtin_name(int i) {
    return (i >= 0 && i < bbbd_builtin_count) ? bbbd_builtin_names[i] : "";
}

int bbbd_load(const char* name, char* buf, int max_len) {
    int len = fs_load(name, buf, max_len);
    if (len >= 0) return len;
    for (int i = 0; i < bbbd_builtin_count; i++) {
        if (streq(bbbd_builtin_names[i], name)) {
            const char* s = bbbd_builtin_src[i];
            int n = 0;
            while (s[n] && n < max_len - 1) { buf[n] = s[n]; n++; }
            buf[n] = 0;
            return n;
        }
    }
    return -1;
}
