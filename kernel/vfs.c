#include "vfs.h"
#include "bbbd.h"

static int programs_dir = -1;
static int k_streq(const char* a, const char* b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

typedef struct {
    char name[VFS_NAME_MAX];
    int is_dir;
    int parent;
    int used;
} vfs_entry_t;

static vfs_entry_t entries[VFS_MAX_ENTRIES];
static int entry_count = 0;

static void k_strcpy(char* dst, const char* src, int max) {
    int i = 0;
    while (src[i] && i < max - 1) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

static int add_entry(const char* name, int is_dir, int parent) {
    if (entry_count >= VFS_MAX_ENTRIES) return -1;
    int idx = entry_count++;
    k_strcpy(entries[idx].name, name, VFS_NAME_MAX);
    entries[idx].is_dir = is_dir;
    entries[idx].parent = parent;
    entries[idx].used = 1;
    return idx;
}

void vfs_init(void) {
    entry_count = 0;
    int root = add_entry("/", 1, -1);

    int docs = add_entry("Documents", 1, root);
    add_entry("readme.txt", 0, root);
    add_entry("Pictures", 1, root);

    int programs = add_entry("Programs", 1, root);
    programs_dir = programs;
    add_entry("demo.exe", 0, programs);
    for (int i = 0; i < bbbd_builtin_count_get(); i++) vfs_add_program(bbbd_builtin_name(i));

    add_entry("notes.txt", 0, docs);
    add_entry("todo.txt", 0, docs);
}

int vfs_get_children(int dir_index, int* out, int max_out) {
    int count = 0;
    for (int i = 0; i < entry_count && count < max_out; i++) {
        if (entries[i].used && entries[i].parent == dir_index) {
            out[count++] = i;
        }
    }
    return count;
}

const char* vfs_name(int index) {
    if (index < 0 || index >= entry_count) return "";
    return entries[index].name;
}

int vfs_is_dir(int index) {
    if (index < 0 || index >= entry_count) return 0;
    return entries[index].is_dir;
}

int vfs_parent(int index) {
    if (index < 0 || index >= entry_count) return -1;
    return entries[index].parent;
}

void vfs_add_program(const char* name) {
    if (programs_dir < 0) return;
    for (int i = 0; i < entry_count; i++)
        if (entries[i].parent == programs_dir && k_streq(entries[i].name, name)) return;
    add_entry(name, 0, programs_dir);
}
