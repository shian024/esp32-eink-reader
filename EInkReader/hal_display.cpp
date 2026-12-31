#include "esp32-hal-gpio.h"
#include "hal_display.h"

static EpdiyHighlevelState hl;
static uint8_t* framebuffer = nullptr;
static int default_temp = 20;

static void power_on(){
  digitalWrite(PIN_BOOST_EN, HIGH);
  delay(10);
}

static void power_off(){
  digitalWrite(PIN_BOOST_EN, LOW);
}

// 定义ED060KD1
static const EpdDisplay_t ED060KD1 = {
  .width = 1448,
  .height = 1072,
  .bus_width = 8,  // 一次能传8位数据
  .bus_speed = 20,  // v7的总线时钟
  .default_waveform = &epdiy_ED060SCT,  // 默认刷新波形
  .display_type = DISPLAY_TYPE_GENERIC,  // 让库按通用屏幕类型处理
};

bool hal_display_init(){
  // 初始化46
  pinMode(PIN_BOOST_EN, OUTPUT);
  digitalWrite(PIN_BOOST_EN, LOW);

  epd_init(&epd_board_v7, &ED060KD1, EPD_LUT_64K);
  epd_set_rotation(EPD_ROT_INVERTED_PORTRAIT);

  hl = epd_hl_init(EPD_BUILTIN_WAVEFORM);  // 让库分配并初始化帧缓冲
  framebuffer = epd_hl_get_framebuffer(&hl);  // 取出前帧缓冲地址

  return framebuffer != nullptr;
}

uint8_t* hal_display_get_fb(){
  return framebuffer;
}

void hal_display_clear(){
  if (framebuffer == nullptr){
    return;
  }

  power_on();
  epd_fullclear(&hl,default_temp);
  power_off();
}

void hal_display_update_full(){
  if (framebuffer == nullptr){
    return;
  }
  power_on();
  EpdDrawError err = epd_hl_update_screen(&hl, MODE_GC16, default_temp);
  power_off();
  if (err != EPD_DRAW_SUCCESS){
    printf("[HAL_DISPLAY] Update full ERROR: %d\n", err);
  }
}

void hal_display_update_partial(EpdRect area){
  if (framebuffer == nullptr){
    return;
  }
  power_on();
  EpdDrawError err = epd_hl_update_area(&hl, MODE_GL16, default_temp, area);
  power_off();
  if (err != EPD_DRAW_SUCCESS){
    printf("[HAL_DISPLAY] Update partial ERROR: %d\n", err);
  }
}

void hal_display_fill_white(){
  if (framebuffer == nullptr){
    return;
  }
  epd_hl_set_all_white(&hl);
}

void hal_display_update_fast() {
  if (framebuffer == nullptr) {
    return;
  }

  power_on();
  EpdDrawError err = epd_hl_update_screen(&hl, MODE_GL16, default_temp);
  power_off();

  if (err != EPD_DRAW_SUCCESS) {
    printf("[HAL_DISPLAY] Update fast ERROR: %d\n", err);
  }
}

void hal_display_sleep(){
  framebuffer = nullptr;
  power_off();
  epd_deinit();
}