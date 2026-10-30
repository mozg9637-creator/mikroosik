#ifndef VFS_H
#define VFS_H
#define VFS_MAX_ENTRIES 96
#define VFS_NAME_MAX 32
#define VFS_ROOT 0
void vfs_init(void);
int  vfs_get_children(int dir_index, int* out, int max_out);
const char* vfs_name(int index);
int  vfs_is_dir(int index);
int  vfs_parent(int index);
// Добавляет файл в папку Programs (если такого имени там ещё нет).
void vfs_add_program(const char* name);

#endif
