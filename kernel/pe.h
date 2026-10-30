#ifndef PE_H
#define PE_H
#include <stdint.h>
typedef struct {
    int valid;
    uint16_t machine;
    uint16_t num_sections;
    uint32_t entry_point;
    uint32_t image_base;
} pe_info_t;
int pe_parse(const uint8_t* data, uint32_t size, pe_info_t* out);
const char* pe_machine_name(uint16_t machine);
const uint8_t* pe_get_demo_exe(uint32_t* size_out);
#endif
