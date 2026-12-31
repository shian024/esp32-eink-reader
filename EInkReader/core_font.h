#ifndef CORE_FONT_H
#define CORE_FONT_H

#include <stdint.h>
#include <Arduino.h>

struct __attribute__((packed)) FontHeader {
  char     magic[4];     // 固定为 "EFNT"
  uint16_t version;      // 固定为 1
  uint16_t font_size;    // 字号像素（如 36）
  uint16_t glyph_stride; // 单字总字节数 = 1 + font_size * (font_size / 2)
  uint16_t glyph_count;  // 收录字数
  uint32_t reserved;     // 0
};

bool core_font_init(const char* path);  // 打开字库

uint16_t core_font_get_size();  // 返回当前font_size

int core_font_draw_char(int x, int y, uint16_t unicode, uint8_t* fb);  // 画单个字符

//写一个 UTF-8 解码
size_t core_font_draw_text(int x, int y, int max_w, int max_h, const char* utf8, uint8_t* fb);

void core_font_deinit();

const char* core_font_get_path();  // 返回当前加载的字库路径（未加载时返回 ""）

bool core_font_save_config(const char* path);
bool core_font_load_config(char* out_path, size_t sz);

#endif