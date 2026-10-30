#include "panic.h"
#include "console_cmd.h"
#include "vfs.h"
#include "fs.h"
#include "power.h"
#include "manjo/mj_platform.h"
#include "bbbd.h"
#include "console_ext.h"
#include "version.h"
#include "../gui/settings.h"
#include <stdint.h>

/* ===== состояние многострочного режима "write" (создание .bbbd-файлов) ===== */
static int  g_write_mode = 0;
static char g_write_name[FS_NAME_MAX];
static char g_write_buf[FS_SLOT_BYTES];
static int  g_write_len = 0;

static int k_strlen(const char* s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

static int k_streq(const char* a, const char* b) {
    int i = 0;
    while (a[i] && b[i]) {
        if (a[i] != b[i]) return 0;
        i++;
    }
    return a[i] == b[i];
}

static int starts_with(const char* s, const char* prefix) {
    int i = 0;
    while (prefix[i]) {
        if (s[i] != prefix[i]) return 0;
        i++;
    }
    return 1;
}

static void k_strcpy(char* dst, const char* src, int max) {
    int i = 0;
    while (src[i] && i < max - 1) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

static void print_str(console_print_fn print, void* ctx, const char* s) {
    print(ctx, s);
}

static void print_dec(console_print_fn print, void* ctx, uint32_t val) {
    char buf[12];
    int i = 11;
    buf[i--] = 0;
    if (val == 0) buf[i--] = '0';
    while (val > 0 && i >= 0) {
        buf[i--] = '0' + (val % 10);
        val /= 10;
    }
    print(ctx, &buf[i + 1]);
}

// Печатает содержимое каталога dir_index (без рекурсии в подпапки) -
// поведение как у простого `dir`/`ls`.
static void cmd_list_dir(console_print_fn print, void* ctx, int dir_index) {
    int children[32];
    int count = vfs_get_children(dir_index, children, 32);
    if (count == 0) {
        print_str(print, ctx, "  (empty)\n");
        return;
    }
    for (int i = 0; i < count; i++) {
        int idx = children[i];
        if (vfs_is_dir(idx)) {
            print_str(print, ctx, "  <DIR>  ");
        } else {
            print_str(print, ctx, "         ");
        }
        print_str(print, ctx, vfs_name(idx));
        print_str(print, ctx, "\n");
    }
}

static void cmd_help(console_print_fn print, void* ctx) {
    print_str(print, ctx,
        "Available commands:\n"
        "  help              - this list\n"
        "  ver / about       - MiniOS version info\n"
        "  whoami            - current privilege level\n"
        "  sysinfo           - RAM / disk summary\n"
        "  ls / dir          - list files (root)\n"
        "  cat <name>        - print a saved file\n"
        "  write <name.bbbd> - write a Manjo program line by line, '.' to save\n"
        "  run <name.bbbd>   - run a saved Manjo (.bbbd) program\n"
        "  echo <text>       - print text\n"
        "  cls / clear       - clear the screen\n"
        "  reboot            - restart the machine\n"
        "  shutdown          - power off the machine\n");
    console_ext_help(print, ctx);
}

static void cmd_sysinfo(console_print_fn print, void* ctx) {
    print_str(print, ctx, "RAM total: ");
    print_dec(print, ctx, g_ram_total_mb);
    print_str(print, ctx, " MB\n");

    print_str(print, ctx, "Disk:      ");
    if (g_disk_present) {
        print_str(print, ctx, g_disk_model);
        print_str(print, ctx, " (");
        print_dec(print, ctx, g_disk_sectors / 2048);
        print_str(print, ctx, " MB)\n");
    } else {
        print_str(print, ctx, "not detected\n");
    }

    print_str(print, ctx, "Storage:   ");
    print_str(print, ctx, g_fs_disk_ready ? "active (writes persist)\n" : "no disk found - writes not saved\n");
}

int console_cmd_execute(const char* line, console_print_fn print, void* ctx) {
    if (line[0] == '6' && line[1] == '7' && line[2] == 0) {
        panic_meme_crash();
    }
    // Пропускаем ведущие пробелы.
    while (*line == ' ') line++;

    // Режим "write": пока он активен, каждая введённая строка - это строка
    // кода Manjo, а не команда (кроме одинокой "." - ей сохраняем и выходим).
    if (g_write_mode) {
        if (k_streq(line, ".")) {
            int ok = fs_save(g_write_name, g_write_buf, g_write_len);
            if (ok) {
                vfs_add_program(g_write_name);
                print_str(print, ctx, "Saved ");
                print_str(print, ctx, g_write_name);
                print_str(print, ctx, " (");
                print_dec(print, ctx, (uint32_t)g_write_len);
                print_str(print, ctx, " bytes). Run it with: run ");
                print_str(print, ctx, g_write_name);
                print_str(print, ctx, "\n");
            } else {
                print_str(print, ctx, "Could not save (no disk, or all 8 file slots full).\n");
            }
            g_write_mode = 0;
            return CONSOLE_CMD_OK;
        }
        int ll = k_strlen(line);
        if (g_write_len + ll + 1 < FS_SLOT_BYTES - 1) {
            for (int i = 0; i < ll; i++) g_write_buf[g_write_len++] = line[i];
            g_write_buf[g_write_len++] = '\n';
        } else {
            print_str(print, ctx, "(buffer full, line ignored - save with '.')\n");
        }
        return CONSOLE_CMD_OK;
    }

    if (line[0] == 0) {
        return CONSOLE_CMD_OK;
    }

    if (k_streq(line, "help") || k_streq(line, "?")) {
        cmd_help(print, ctx);
    } else if (k_streq(line, "cls") || k_streq(line, "clear")) {
        return CONSOLE_CMD_CLEAR;
    } else if (k_streq(line, "ver") || k_streq(line, "about")) {
        print_str(print, ctx, "MiniOS " MINIOS_VERSION " - command line, full system access (ring 0)\n");
    } else if (k_streq(line, "whoami")) {
        print_str(print, ctx, "SYSTEM (kernel mode - unrestricted)\n");
    } else if (k_streq(line, "sysinfo") || k_streq(line, "meminfo") || k_streq(line, "diskinfo")) {
        cmd_sysinfo(print, ctx);
    } else if (k_streq(line, "ls") || k_streq(line, "dir")) {
        cmd_list_dir(print, ctx, VFS_ROOT);
    } else if (starts_with(line, "echo ")) {
        print_str(print, ctx, line + 5);
        print_str(print, ctx, "\n");
    } else if (k_streq(line, "echo")) {
        print_str(print, ctx, "\n");
    } else if (starts_with(line, "cat ")) {
        const char* name = line + 4;
        char buf[512];
        int len = fs_load(name, buf, sizeof(buf) - 1);
        if (len < 0) {
            print_str(print, ctx, "File not found (or no disk).\n");
        } else {
            buf[len] = 0;
            print_str(print, ctx, buf);
            print_str(print, ctx, "\n");
        }
    } else if (starts_with(line, "write ")) {
        const char* name = line + 6;
        if (name[0] == 0) {
            print_str(print, ctx, "Usage: write <name.bbbd>\n");
        } else {
            k_strcpy(g_write_name, name, FS_NAME_MAX);
            g_write_len = 0;
            g_write_mode = 1;
            print_str(print, ctx, "Writing '");
            print_str(print, ctx, g_write_name);
            print_str(print, ctx, "' - type Manjo code, one line at a time.\n");
            print_str(print, ctx, "A single '.' on its own line saves and exits.\n");
        }
    } else if (starts_with(line, "run ")) {
        const char* name = line + 4;
        if (name[0] == 0) {
            print_str(print, ctx, "Usage: run <name.bbbd>\n");
        } else {
            static char buf[FS_SLOT_BYTES]; /* static: не на стеке - интерпретатор Manjo
                                                 сам достаточно рекурсивен для вложенных
                                                 выражений, стек лучше не нагружать */
            int len = bbbd_load(name, buf, sizeof(buf));
            if (len < 0) {
                print_str(print, ctx, "File not found: ");
                print_str(print, ctx, name);
                print_str(print, ctx, "\n(use 'write <name.bbbd>' to create it, or 'ls' to list files)\n");
            } else {
                mj_run_source(buf, print, ctx);
            }
        }
    } else if (k_streq(line, "reboot") || k_streq(line, "restart")) {
        print_str(print, ctx, "Rebooting...\n");
        power_reboot();
    } else if (k_streq(line, "shutdown") || k_streq(line, "poweroff")) {
        print_str(print, ctx, "Shutting down...\n");
        power_shutdown();
    } else if (console_ext_execute(line, print, ctx)) {
        /* handled by Beta 1.1 extras */
    } else {
        print_str(print, ctx, "Unknown command: ");
        print_str(print, ctx, line);
        print_str(print, ctx, "\n(type 'help' for a list)\n");
    }

    (void)k_strlen;
    return CONSOLE_CMD_OK;
}
