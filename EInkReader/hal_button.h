#ifndef HAL_BUTTON_H
#define HAL_BUTTON_H

#include <Arduino.h>

#define PIN_BTN 19

enum ButtonEvent {
  BTN_NONE = 0,
  BTN_PREV_SHORT,
  BTN_NEXT_SHORT,
  BTN_OK_SHORT,
  BTN_OK_LONG
};

bool hal_button_init(); // 初始化引脚

ButtonEvent hal_button_get_event();  // 获取并消费按键事件
void hal_button_set_paused(bool paused);  
bool hal_button_is_ok_pressed_digital();

#endif


