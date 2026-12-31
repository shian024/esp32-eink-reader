#ifndef HAL_DISPLAY_H
#define HAL_DISPLAY_H

#include <Arduino.h>

#include <epdiy.h>


#define SCREEN_WIDTH 1072 // 宽
#define SCREEN_HEIGHT 1448 // 高

#define PIN_BOOST_EN 46  // 升压控制引脚

bool hal_display_init(); // 初始化

uint8_t* hal_display_get_fb();  // 显存指针

void hal_display_clear();  // 清屏

void hal_display_update_full();  // 全屏刷新

void hal_display_update_partial(EpdRect area);  // 局部刷新

void hal_display_fill_white();  // 把framebuffer填白

void hal_display_update_fast();  // 快速刷新

void hal_display_sleep();  // 休眠

#endif

