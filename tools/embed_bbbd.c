// Хост-инструмент сборки (обычный gcc, не часть ядра): вшивает файлы
// programs/*.bbbd в C-исходник, чтобы они появились в MiniOS "из коробки".
// usage: embed_bbbd out.c file1.bbbd file2.bbbd ...
#include <stdio.h>
#include <string.h>

static const char* base(const char* p) {
    const char* s = strrchr(p, '/');
    return s ? s + 1 : p;
}

int main(int argc, char** argv) {
    if (argc < 2) { fprintf(stderr, "usage: embed_bbbd out.c files...\n"); return 1; }
    FILE* out = fopen(argv[1], "w");
    if (!out) { perror("fopen out"); return 1; }
    int n = argc - 2;
    fprintf(out, "/* Сгенерировано tools/embed_bbbd.c - не редактировать */\n");
    for (int i = 0; i < n; i++) {
        FILE* in = fopen(argv[i + 2], "rb");
        if (!in) { perror(argv[i + 2]); return 1; }
        fprintf(out, "static const char bbbd_src_%d[] = {", i);
        int c, col = 0;
        while ((c = fgetc(in)) != EOF) {
            if (col++ % 24 == 0) fprintf(out, "\n");
            fprintf(out, "%d,", c);
        }
        fprintf(out, "0};\n");
        fclose(in);
    }
    fprintf(out, "const int bbbd_builtin_count = %d;\n", n);
    fprintf(out, "const char* const bbbd_builtin_names[] = {");
    for (int i = 0; i < n; i++) fprintf(out, "\"%s\",", base(argv[i + 2]));
    fprintf(out, "0};\n");
    fprintf(out, "const char* const bbbd_builtin_src[] = {");
    for (int i = 0; i < n; i++) fprintf(out, "bbbd_src_%d,", i);
    fprintf(out, "0};\n");
    fclose(out);
    return 0;
}
