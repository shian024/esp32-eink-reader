#ifndef CORE_TXT_H
#define CORE_TXT_H

#include <stdint.h>

bool core_txt_open(const char* path);   // 打开 TXT，跳过 UTF-8 BOM，复位到第 0 页
void core_txt_close();                  // 关闭文件并清空状态

bool core_txt_render_page();            // 把当前页画到 framebuffer，并记录下一页偏移
bool core_txt_next_page();              // 翻到下一页（已到书尾返回 false）
bool core_txt_prev_page();              // 翻到上一页（已在第 0 页返回 false）

uint32_t core_txt_get_offset();         // 当前页起始字节偏移（后续给书签保存用）
uint32_t core_txt_get_file_size();      // 文件总字节数（用于算阅读百分比）
int      core_txt_get_page_index();     // 当前页号（从 0 开始）

bool core_txt_seek_offset(uint32_t offset);
int core_txt_get_total_pages();  // 返回整本书总页数

#endif