// Служебный хост-инструмент сборки (компилируется обычным gcc на машине
// сборки, НЕ частью ядра): превращает бинарный файл в C-массив байт.
// Используется, чтобы вшить скомпилированные mbr.bin/stage2.bin прямо в
// исходники ядра - тогда работающее Live-ядро может записать их на
// реальный диск само, без внешней файловой системы.
#include <stdio.h>

int main(int argc, char** argv) {
    if (argc != 4) {
        fprintf(stderr, "usage: bin2c <in.bin> <array_name> <out.h fragment>\n");
        return 1;
    }
    FILE* in = fopen(argv[1], "rb");
    if (!in) { perror("fopen in"); return 1; }
    FILE* out = fopen(argv[3], "w");
    if (!out) { perror("fopen out"); return 1; }

    fprintf(out, "static const uint8_t %s[] = {\n", argv[2]);
    int c, col = 0, count = 0;
    while ((c = fgetc(in)) != EOF) {
        fprintf(out, "0x%02X,", c);
        col++;
        count++;
        if (col == 16) { fprintf(out, "\n"); col = 0; }
    }
    fprintf(out, "\n};\n");
    fprintf(out, "static const unsigned int %s_len = %du;\n", argv[2], count);

    fclose(in);
    fclose(out);
    return 0;
}
