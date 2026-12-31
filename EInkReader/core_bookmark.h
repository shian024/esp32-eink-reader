#ifndef CORE_BOOKMARK_H
#define CORE_BOOKMARK_H

#include <Arduino.h>

bool core_bookmark_save(const char* book_name, uint32_t offset);
bool core_bookmark_load(const char* book_name, uint32_t* out_offset);


#endif