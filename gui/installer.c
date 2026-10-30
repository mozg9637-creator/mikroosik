#include "installer.h"
#include "../kernel/ata.h"
#include "../kernel/bootinfo.h"
#include "../kernel/multiboot2.h"

static void append_str(char* dst, int* pos, int max, const char* src) {
    while (*src && *pos < max - 1) { dst[(*pos)++] = *src++; }
    dst[*pos] = 0;
}
static void append_dec(char* dst, int* pos, int max, uint32_t val) {
    char buf[12]; int i = 11; buf[i--] = 0;
    if (val == 0) buf[i--] = '0';
    while (val > 0 && i >= 0) { buf[i--] = '0' + (val % 10); val /= 10; }
    append_str(dst, pos, max, &buf[i + 1]);
}
static int str_eq(const char* a, const char* b) {
    int i = 0;
    while (a[i] && b[i]) { if (a[i] != b[i]) return 0; i++; }
    return a[i] == b[i];
}

void installer_init(installer_state_t* inst) {
    inst->step = INSTALL_STEP_WELCOME;
    inst->selected_disk = -1;
    inst->progress_timer = 0;
    inst->confirm_cursor_timer = 0;
    inst->confirm_text[0] = 0;
    inst->confirm_len = 0;
}

// Стиль вдохновлён мастером установки antiX Linux (нумерованные шаги,
// тёмная тема), реализовано с нуля под наше ядро - без Qt/Linux.
#define DARK_BG    0x1E1E1E
#define DARK_PANEL 0x2A2A2A
#define ACCENT     0x2D8A4C
#define TEXT_MAIN  0xE0E0E0
#define TEXT_DIM   0x909090
#define WARN_COL   0xE0A030
#define DANGER_COL 0xFF5C7A

void installer_render(installer_state_t* inst, gfx_context_t* gfx, int win_x, int win_y, int win_w, int win_h) {
    int content_y = win_y + 24 + 8;
    gfx_fill_rect(gfx, win_x, win_y + 24, win_w, win_h - 24, DARK_BG);

    if (inst->step == INSTALL_STEP_WELCOME) {
        gfx_draw_string(gfx, win_x + 16, content_y, "1. Welcome to MiniOS Setup", TEXT_MAIN);
        gfx_draw_string(gfx, win_x + 16, content_y + 24,
            "This REALLY installs MiniOS onto a\nreal disk - a standalone boot,\nno GRUB/USB/CD needed afterwards.", TEXT_DIM);

        int mod_found = mb2_find_module(g_mb2_info_addr) != 0;
        if (mod_found) {
            gfx_draw_string(gfx, win_x + 16, content_y + 72,
                "Own kernel image found in memory -\nself-install is available.", ACCENT);
        } else {
            gfx_draw_string(gfx, win_x + 16, content_y + 72,
                "Kernel module NOT found (old ISO?)\nSelf-install will fail. Rebuild ISO.", DANGER_COL);
        }

        gfx_fill_rect(gfx, win_x + win_w - 90, win_y + win_h - 36, 74, 24, ACCENT);
        gfx_draw_string(gfx, win_x + win_w - 78, win_y + win_h - 29, "Next", TEXT_MAIN);

    } else if (inst->step == INSTALL_STEP_SELECT_DISK) {
        gfx_draw_string(gfx, win_x + 16, content_y, "2. Select Target Disk", TEXT_MAIN);
        gfx_draw_string(gfx, win_x + 16, content_y + 20, "(real drive detection via ATA IDENTIFY)", TEXT_DIM);

        for (int d = 0; d < 2; d++) {
            ata_drive_info_t info;
            ata_identify(d, &info);

            int row_y = content_y + 44 + d * 40;
            uint32_t bg = (inst->selected_disk == d) ? 0x3A6EA5 : DARK_PANEL;
            gfx_fill_rect(gfx, win_x + 16, row_y, win_w - 32, 32, bg);
            gfx_draw_rect(gfx, win_x + 16, row_y, win_w - 32, 32, 0x555555);

            char line[64];
            int pos = 0;
            if (info.present) {
                append_str(line, &pos, 64, info.model);
                append_str(line, &pos, 64, " (");
                append_dec(line, &pos, 64, info.sectors / 2048);
                append_str(line, &pos, 64, " MB)");
            } else {
                append_str(line, &pos, 64, "(no drive detected)");
            }
            gfx_draw_string(gfx, win_x + 24, row_y + 10, line, TEXT_MAIN);
        }

        gfx_fill_rect(gfx, win_x + 16, win_y + win_h - 36, 74, 24, DARK_PANEL);
        gfx_draw_string(gfx, win_x + 28, win_y + win_h - 29, "Back", TEXT_MAIN);
        gfx_fill_rect(gfx, win_x + win_w - 90, win_y + win_h - 36, 74, 24, ACCENT);
        gfx_draw_string(gfx, win_x + win_w - 78, win_y + win_h - 29, "Next", TEXT_MAIN);

    } else if (inst->step == INSTALL_STEP_CONFIRM) {
        ata_drive_info_t info;
        ata_identify(inst->selected_disk, &info);

        gfx_draw_string(gfx, win_x + 16, content_y, "3. Confirm - THIS IS DESTRUCTIVE", DANGER_COL);

        char line[80]; int pos = 0;
        append_str(line, &pos, 80, "Target: ");
        append_str(line, &pos, 80, info.present ? info.model : "(disk missing!)");
        gfx_draw_string(gfx, win_x + 16, content_y + 22, line, TEXT_MAIN);

        gfx_draw_string(gfx, win_x + 16, content_y + 40,
            "ALL data and the partition table at\nthe start of this disk will be\nERASED and replaced. Irreversible.", DANGER_COL);

        gfx_draw_string(gfx, win_x + 16, content_y + 84, "Type INSTALL to confirm:", TEXT_DIM);

        int box_y = content_y + 100;
        gfx_fill_rect(gfx, win_x + 16, box_y, 160, 20, 0x111111);
        gfx_draw_rect(gfx, win_x + 16, box_y, 160, 20, 0x555555);
        gfx_draw_string(gfx, win_x + 20, box_y + 6, inst->confirm_text, TEXT_MAIN);

        inst->confirm_cursor_timer++;
        if ((inst->confirm_cursor_timer / 15) % 2 == 0) {
            int cx = win_x + 20 + inst->confirm_len * 8;
            gfx_fill_rect(gfx, cx, box_y + 4, 2, 12, TEXT_MAIN);
        }

        int unlocked = str_eq(inst->confirm_text, INSTALL_CONFIRM_WORD) && info.present;

        gfx_fill_rect(gfx, win_x + 16, win_y + win_h - 36, 74, 24, DARK_PANEL);
        gfx_draw_string(gfx, win_x + 28, win_y + win_h - 29, "Back", TEXT_MAIN);
        gfx_fill_rect(gfx, win_x + win_w - 100, win_y + win_h - 36, 84, 24, unlocked ? DANGER_COL : DARK_PANEL);
        gfx_draw_string(gfx, win_x + win_w - 94, win_y + win_h - 29, "Install", unlocked ? TEXT_MAIN : TEXT_DIM);

    } else if (inst->step == INSTALL_STEP_PROGRESS) {
        gfx_draw_string(gfx, win_x + 16, content_y, "4. Installing (real ATA write)", TEXT_MAIN);

        uint32_t total = selfinstall_total_sectors(&inst->selfinstall);
        uint32_t done = selfinstall_sectors_done(&inst->selfinstall);
        int percent = total > 0 ? (int)((done * 100) / total) : 0;

        int bar_x = win_x + 16, bar_y = content_y + 30;
        int bar_w = win_w - 32, bar_h = 20;
        gfx_draw_rect(gfx, bar_x, bar_y, bar_w, bar_h, 0x555555);
        int fill_w = (bar_w - 4) * percent / 100;
        gfx_fill_rect(gfx, bar_x + 2, bar_y + 2, fill_w, bar_h - 4, ACCENT);

        char pct[8]; int pos = 0;
        append_dec(pct, &pos, 8, (uint32_t)percent);
        append_str(pct, &pos, 8, "%");
        gfx_draw_string(gfx, bar_x + bar_w / 2 - 10, bar_y + 4, pct, TEXT_MAIN);

        const char* log_line = "Writing MBR (LBA 0)";
        if (inst->selfinstall.stage == SELFINSTALL_STAGE_STAGE2) log_line = "Writing stage2 bootloader";
        if (inst->selfinstall.stage == SELFINSTALL_STAGE_KERNEL) log_line = "Writing kernel image";
        gfx_draw_string(gfx, win_x + 16, bar_y + 32, log_line, TEXT_DIM);

        char cnt[48]; pos = 0;
        append_dec(cnt, &pos, 48, done);
        append_str(cnt, &pos, 48, " / ");
        append_dec(cnt, &pos, 48, total);
        append_str(cnt, &pos, 48, " sectors written+verified");
        gfx_draw_string(gfx, win_x + 16, bar_y + 50, cnt, TEXT_DIM);

    } else if (inst->step == INSTALL_STEP_DONE) {
        gfx_draw_string(gfx, win_x + 16, content_y, "5. Install complete", ACCENT);
        gfx_draw_string(gfx, win_x + 16, content_y + 24,
            "MiniOS is now a real standalone\nbootable system on this disk.", TEXT_MAIN);
        gfx_draw_string(gfx, win_x + 16, content_y + 56,
            "Remove the Live USB/CD and reboot -\nGRUB is no longer needed, your own\nMBR+stage2 boot it directly.", TEXT_DIM);

        gfx_fill_rect(gfx, win_x + win_w - 90, win_y + win_h - 36, 74, 24, ACCENT);
        gfx_draw_string(gfx, win_x + win_w - 74, win_y + win_h - 29, "Close", TEXT_MAIN);

    } else if (inst->step == INSTALL_STEP_FAILED) {
        gfx_draw_string(gfx, win_x + 16, content_y, "Install failed", DANGER_COL);
        if (!inst->selfinstall.module_found) {
            gfx_draw_string(gfx, win_x + 16, content_y + 24,
                "Kernel module was not found in\nmemory - rebuild the ISO so grub.cfg\nloads kernel.bin as a module too.", TEXT_DIM);
        } else {
            gfx_draw_string(gfx, win_x + 16, content_y + 24,
                "A real ATA write or read-back\nverification failed on this disk.", WARN_COL);
            gfx_draw_string(gfx, win_x + 16, content_y + 56,
                "Check that the disk is present\nand writable, then try again.", TEXT_DIM);
        }

        gfx_fill_rect(gfx, win_x + win_w - 90, win_y + win_h - 36, 74, 24, DARK_PANEL);
        gfx_draw_string(gfx, win_x + win_w - 74, win_y + win_h - 29, "Close", TEXT_MAIN);
    }
}

// Возвращает то же, что и selfinstall_step: -1 = реальная ошибка ATA,
// 0 = всё уже записано, 1 = записали сектор, есть ещё. wm.c переводит
// шаг мастера в FAILED/DONE по этому значению напрямую.
int installer_write_next_sector(installer_state_t* inst) {
    return selfinstall_step(&inst->selfinstall);
}

static int in_btn(int mx, int my, int bx, int by, int bw, int bh) {
    return mx >= bx && mx < bx + bw && my >= by && my < by + bh;
}

void installer_handle_click(installer_state_t* inst, int mx, int my, int win_x, int win_y, int win_w, int win_h) {
    if (inst->step == INSTALL_STEP_WELCOME) {
        if (in_btn(mx, my, win_x + win_w - 90, win_y + win_h - 36, 74, 24)) {
            inst->step = INSTALL_STEP_SELECT_DISK;
        }
    } else if (inst->step == INSTALL_STEP_SELECT_DISK) {
        int content_y = win_y + 24 + 8;
        for (int d = 0; d < 2; d++) {
            int row_y = content_y + 44 + d * 40;
            if (in_btn(mx, my, win_x + 16, row_y, win_w - 32, 32)) {
                ata_drive_info_t info;
                ata_identify(d, &info);
                if (info.present) inst->selected_disk = d;
            }
        }
        if (in_btn(mx, my, win_x + 16, win_y + win_h - 36, 74, 24)) {
            inst->step = INSTALL_STEP_WELCOME;
        }
        if (in_btn(mx, my, win_x + win_w - 90, win_y + win_h - 36, 74, 24) && inst->selected_disk >= 0) {
            inst->confirm_text[0] = 0;
            inst->confirm_len = 0;
            inst->step = INSTALL_STEP_CONFIRM;
        }
    } else if (inst->step == INSTALL_STEP_CONFIRM) {
        if (in_btn(mx, my, win_x + 16, win_y + win_h - 36, 74, 24)) {
            inst->step = INSTALL_STEP_SELECT_DISK;
        }
        int unlocked = str_eq(inst->confirm_text, INSTALL_CONFIRM_WORD);
        if (unlocked && in_btn(mx, my, win_x + win_w - 100, win_y + win_h - 36, 84, 24)) {
            selfinstall_init(&inst->selfinstall, inst->selected_disk, g_mb2_info_addr);
            if (!inst->selfinstall.module_found) {
                inst->step = INSTALL_STEP_FAILED;
            } else {
                inst->step = INSTALL_STEP_PROGRESS;
                inst->progress_timer = 0;
            }
        }
    } else if (inst->step == INSTALL_STEP_DONE || inst->step == INSTALL_STEP_FAILED) {
        if (in_btn(mx, my, win_x + win_w - 90, win_y + win_h - 36, 74, 24)) {
            inst->step = INSTALL_STEP_WELCOME;
            inst->selected_disk = -1;
            inst->confirm_text[0] = 0;
            inst->confirm_len = 0;
        }
    }
}

void installer_handle_key(installer_state_t* inst, char c) {
    if (inst->step != INSTALL_STEP_CONFIRM) return;

    if (c == '\b') {
        if (inst->confirm_len > 0) {
            inst->confirm_len--;
            inst->confirm_text[inst->confirm_len] = 0;
        }
    } else if (c >= 32 && c < 127) {
        if (inst->confirm_len < INSTALL_CONFIRM_MAX - 1) {
            inst->confirm_text[inst->confirm_len++] = c;
            inst->confirm_text[inst->confirm_len] = 0;
        }
    }
}
