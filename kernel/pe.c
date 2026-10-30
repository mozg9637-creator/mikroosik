#include "pe.h"

// Честно: это ЧТЕНИЕ заголовка .exe (формат PE/COFF), не его исполнение.
// Реальный запуск потребовал бы Win32 API — то, чем занимается Wine.
// Ниже — синтетический демо-заголовок для проверки парсера.
static const uint8_t demo_exe_header[136] = {
    [0] = 'M', [1] = 'Z',
    [0x3C] = 64, [0x3D] = 0, [0x3E] = 0, [0x3F] = 0,
    [64] = 'P', [65] = 'E', [66] = 0, [67] = 0,
    [68] = 0x4C, [69] = 0x01,
    [70] = 0x02, [71] = 0x00,
    [84] = 0xE0, [85] = 0x00,
    [86] = 0x02, [87] = 0x01,
    [88] = 0x0B, [89] = 0x01,
    [104] = 0x00, [105] = 0x10, [106] = 0x00, [107] = 0x00,
    [116] = 0x00, [117] = 0x00, [118] = 0x40, [119] = 0x00
};

const uint8_t* pe_get_demo_exe(uint32_t* size_out) {
    *size_out = sizeof(demo_exe_header);
    return demo_exe_header;
}

static uint32_t read_u32(const uint8_t* d) {
    return (uint32_t)d[0] | ((uint32_t)d[1] << 8) | ((uint32_t)d[2] << 16) | ((uint32_t)d[3] << 24);
}
static uint16_t read_u16(const uint8_t* d) {
    return (uint16_t)d[0] | ((uint16_t)d[1] << 8);
}

int pe_parse(const uint8_t* data, uint32_t size, pe_info_t* out) {
    out->valid = 0;
    if (size < 64) return 0;
    if (data[0] != 'M' || data[1] != 'Z') return 0;

    uint32_t pe_offset = read_u32(&data[0x3C]);
    if (pe_offset + 24 > size) return 0;
    if (data[pe_offset] != 'P' || data[pe_offset + 1] != 'E') return 0;

    const uint8_t* coff = &data[pe_offset + 4];
    out->machine = read_u16(&coff[0]);
    out->num_sections = read_u16(&coff[2]);
    uint16_t opt_header_size = read_u16(&coff[16]);

    const uint8_t* opt = &coff[20];
    if (opt_header_size >= 32 && (pe_offset + 24 + 32) <= size) {
        out->entry_point = read_u32(&opt[16]);
        uint16_t magic = read_u16(&opt[0]);
        out->image_base = (magic == 0x10B) ? read_u32(&opt[28]) : 0;
    } else {
        out->entry_point = 0;
        out->image_base = 0;
    }

    out->valid = 1;
    return 1;
}

const char* pe_machine_name(uint16_t machine) {
    switch (machine) {
        case 0x014c: return "x86 (i386)";
        case 0x8664: return "x86_64 (AMD64)";
        case 0x01c0: return "ARM";
        default: return "Unknown";
    }
}
