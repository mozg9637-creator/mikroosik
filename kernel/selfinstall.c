#include "selfinstall.h"
#include "ata.h"
#include "multiboot2.h"
#include "boot_images_generated.h"

void selfinstall_init(selfinstall_state_t* st, int drive, void* mb2_info_addr) {
    st->drive = drive;
    st->stage = SELFINSTALL_STAGE_MBR;
    st->sector_in_stage = 0;
    st->failed = 0;

    mb2_tag_module_t* mod = mb2_find_module(mb2_info_addr);
    if (mod && mod->mod_end > mod->mod_start) {
        st->module_found = 1;
        st->kernel_mod_start = mod->mod_start;
        st->kernel_bytes = mod->mod_end - mod->mod_start;
        st->kernel_sectors = (st->kernel_bytes + 511) / 512;
    } else {
        // grub.cfg не грузил модуль (например, старый ISO) - self-install
        // невозможен: нечего записывать в качестве ядра. Интерфейс обязан
        // проверить module_found ДО того, как разрешить нажать Install.
        st->module_found = 0;
        st->kernel_mod_start = 0;
        st->kernel_bytes = 0;
        st->kernel_sectors = 0;
    }
}

uint32_t selfinstall_total_sectors(const selfinstall_state_t* st) {
    return 1 + SELFINSTALL_STAGE2_SECTORS + st->kernel_sectors;
}

uint32_t selfinstall_sectors_done(const selfinstall_state_t* st) {
    uint32_t done = 0;
    if (st->stage == SELFINSTALL_STAGE_MBR) {
        done = 0;
    } else if (st->stage == SELFINSTALL_STAGE_STAGE2) {
        done = 1 + st->sector_in_stage;
    } else if (st->stage == SELFINSTALL_STAGE_KERNEL) {
        done = 1 + SELFINSTALL_STAGE2_SECTORS + st->sector_in_stage;
    } else {
        done = selfinstall_total_sectors(st);
    }
    return done;
}

static int write_and_verify(int drive, uint32_t lba, const uint8_t* buf512) {
    if (!ata_write_sector(drive, lba, buf512)) return 0;
    uint8_t verify[512];
    if (!ata_read_sector(drive, lba, verify)) return 0;
    for (int i = 0; i < 512; i++) {
        if (buf512[i] != verify[i]) return 0;
    }
    return 1;
}

int selfinstall_step(selfinstall_state_t* st) {
    if (!st->module_found) { st->failed = 1; return -1; }

    uint8_t buf[512];

    if (st->stage == SELFINSTALL_STAGE_MBR) {
        for (int i = 0; i < 512; i++) buf[i] = 0;
        unsigned int n = selfinstall_mbr_bin_len < 512 ? selfinstall_mbr_bin_len : 512;
        for (unsigned int i = 0; i < n; i++) buf[i] = selfinstall_mbr_bin[i];

        if (!write_and_verify(st->drive, 0, buf)) { st->failed = 1; return -1; }

        st->stage = SELFINSTALL_STAGE_STAGE2;
        st->sector_in_stage = 0;
        return 1;
    }

    if (st->stage == SELFINSTALL_STAGE_STAGE2) {
        uint32_t offset = st->sector_in_stage * 512u;
        for (int i = 0; i < 512; i++) buf[i] = 0;
        for (int i = 0; i < 512; i++) {
            uint32_t src_index = offset + (uint32_t)i;
            if (src_index < selfinstall_stage2_bin_len) {
                buf[i] = selfinstall_stage2_bin[src_index];
            }
        }

        uint32_t lba = 1 + st->sector_in_stage;
        if (!write_and_verify(st->drive, lba, buf)) { st->failed = 1; return -1; }

        st->sector_in_stage++;
        if (st->sector_in_stage >= SELFINSTALL_STAGE2_SECTORS) {
            st->stage = SELFINSTALL_STAGE_KERNEL;
            st->sector_in_stage = 0;
        }
        return 1;
    }

    if (st->stage == SELFINSTALL_STAGE_KERNEL) {
        if (st->sector_in_stage >= st->kernel_sectors) {
            st->stage = SELFINSTALL_STAGE_DONE;
            return 0;
        }

        // Модуль лежит в памяти по физическому адресу kernel_mod_start,
        // полученному один раз в selfinstall_init через MB2 module-тег.
        // На этой простой 32-битной identity-mapped системе (без включённого
        // пейджинга) физический адрес совпадает с виртуальным, так что
        // читаем эти байты напрямую как обычный указатель.
        uint8_t* kernel_bytes = (uint8_t*)(uintptr_t)st->kernel_mod_start;
        uint32_t offset = st->sector_in_stage * 512u;

        for (int i = 0; i < 512; i++) buf[i] = 0;
        for (int i = 0; i < 512; i++) {
            uint32_t src_index = offset + (uint32_t)i;
            if (src_index < st->kernel_bytes) {
                buf[i] = kernel_bytes[src_index];
            }
        }

        uint32_t lba = SELFINSTALL_KERNEL_LBA + st->sector_in_stage;
        if (!write_and_verify(st->drive, lba, buf)) { st->failed = 1; return -1; }

        st->sector_in_stage++;
        if (st->sector_in_stage >= st->kernel_sectors) {
            st->stage = SELFINSTALL_STAGE_DONE;
        }
        return 1;
    }

    return 0; // SELFINSTALL_STAGE_DONE
}
