#include "core_bookmark.h"
#include "core_txt.h"
#include <SD_MMC.h>
#include <stdio.h>
#include "hal_storage.h"

static bool build_bookmark_path(const char* book_name, char* out_path, size_t out_size){
    if (!book_name || book_name[0] == '\0' || !out_path || out_size == 0) {
        return false;
    }
    int n = snprintf(out_path, out_size, "/bookmarks/%s.bm", book_name);
    return (n > 0 && static_cast<size_t>(n) < out_size);
}

bool core_bookmark_save(const char* book_name, uint32_t offset){
    char path[160];
    if(!build_bookmark_path(book_name,path,sizeof(path))){
        return false;
    }

    if(!hal_storage_file_exists("/bookmarks")){
        if(!SD_MMC.mkdir("/bookmarks")){
            return false;
        }
    }

    fs::File f= hal_storage_open_write(path);
    if(!f){
        return false;
    }

    size_t written = f.write((const uint8_t*)&offset,sizeof(offset));
    f.close();
    return written == sizeof(offset);
}

  
bool core_bookmark_load(const char* book_name, uint32_t* out_offset){
    if (!out_offset){
        return false;
    }

    char path[160];
    if (!build_bookmark_path(book_name, path, sizeof(path))) {
        return false;
    }
    if(!hal_storage_file_exists(path)) return false;
    fs::File f = hal_storage_open_read(path);
    if(!f) return false;

    size_t n = f.read((uint8_t*)out_offset, sizeof(uint32_t));
    f.close();
    return n == sizeof(uint32_t);
}