#ifndef HAL_STORAGE_H
#define HAL_STORAGE_H

#include <FS.h>
#include <stdint.h>

struct StorageEntry{
    char name[64];
    uint32_t size;
};

bool hal_storage_init();  // 初始化并创建/books /fonts

int hal_storage_list_books(char names[][64], int max_count);  // 遍历/books，收集所有txt
bool hal_storage_file_exists(const char* path);  // 判断文件是否存在
fs::File hal_storage_open_read(const char* path);
fs::File hal_storage_open_write(const char *path);

int hal_storage_list_dir(const char* dir_path, StorageEntry* out, int max_count);
bool hal_storage_remove(const char* path);

#endif
