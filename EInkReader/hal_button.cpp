#include "esp32-hal-adc.h"
#include "esp32-hal-gpio.h"
#include "hal_button.h"
#include <driver/gpio.h>
#include <atomic>

static QueueHandle_t button_event_queue = nullptr;
static TaskHandle_t s_btn_task = nullptr;

static uint8_t last_key = 0;  
static uint8_t candidate_key;  // 候选键
static unsigned long candidate_since_ms;  // 候选键第一次被读到的时间，读到不同建号重新计时
static unsigned long pressed_at_ms;  // 03按下的时间

static void button_scan_task(void* pvParameters);

static std::atomic<bool> s_pause_req{false}; // 请求暂停
static std::atomic<bool> s_is_paused{false};  // 已经暂停

static uint8_t voltage_to_key(int mV){
  if (mV < 1150) {
    return 3;
  }
  if (mV >= 1300 && mV <= 1950) {
    return 2;   
  }
  if (mV >= 2000 && mV <= 2550) {
    return 1;  
  }
  return 0;
}


static void reset_button_state(){
  if (button_event_queue != nullptr){
    xQueueReset(button_event_queue);
  }
  last_key = 0;
  candidate_key = 0;
  candidate_since_ms = 0;
  pressed_at_ms = 0;
}


static void push_event(ButtonEvent ev){
  if (button_event_queue != nullptr && ev != BTN_NONE){
    xQueueSend(button_event_queue, &ev, 0);
  }
}

bool hal_button_init(){
  gpio_reset_pin((gpio_num_t)PIN_BTN);
  analogReadResolution(12);
  pinMode(PIN_BTN, INPUT);
  analogSetPinAttenuation(PIN_BTN, ADC_11db);

  button_event_queue = xQueueCreate(8, sizeof(ButtonEvent));
  if (button_event_queue == nullptr){
    return false;
  }
  if (xTaskCreate(button_scan_task, "btn_task", 2048, nullptr, 1, &s_btn_task) != pdPASS) {
    s_btn_task = nullptr;
    return false;
}
return true;
}

static void hal_button_update(){
  if (button_event_queue == nullptr){
    return;
  }
  
  unsigned long now_ms = millis();
  int mv = analogReadMilliVolts(PIN_BTN);
  uint8_t sampled_key = voltage_to_key(mv);
  
  if (candidate_key != sampled_key){
    candidate_key = sampled_key;
    candidate_since_ms = now_ms;
  }
  // 候选键满30ms，且跟上次建号不同，则变化
  else if (now_ms - candidate_since_ms >= 30 && sampled_key != last_key) {
    if (sampled_key == 3){
      pressed_at_ms = now_ms;
    }
    else if (sampled_key == 0){
      if (last_key == 1){
        push_event(BTN_NEXT_SHORT);
      }
      else if (last_key == 2){
        push_event(BTN_PREV_SHORT);
      }
      else if (last_key == 3){
        unsigned long dur_ms = now_ms - pressed_at_ms;
        push_event(dur_ms >= 1000 ? BTN_OK_LONG : BTN_OK_SHORT);
      }
    }
    last_key = sampled_key;
  }
}

static void button_scan_task(void* pvParameters) {
  while(true){
    if (s_pause_req){
      s_is_paused = true;
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }
    s_is_paused = false;
    hal_button_update();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}



ButtonEvent hal_button_get_event(){
  if (button_event_queue == nullptr){
    return BTN_NONE;
  }
  ButtonEvent ev = BTN_NONE;
  if (xQueueReceive(button_event_queue, &ev, 0) == pdTRUE){
    return ev;
  }
  return BTN_NONE;
}


void hal_button_set_paused(bool paused){
  if (button_event_queue == nullptr || s_btn_task == nullptr) return;
  
  if (paused){
    if (s_is_paused) return;
    s_pause_req = true;

    while (!s_is_paused){
      vTaskDelay(pdMS_TO_TICKS(1));
    }
    reset_button_state();

    pinMode(PIN_BTN, INPUT);
  }
  else{
    if(!s_is_paused) return;
    
    reset_button_state();
    
    analogReadResolution(12);
    pinMode(PIN_BTN, INPUT);
    analogSetPinAttenuation(PIN_BTN, ADC_11db);
    
    s_pause_req = false;

    while (s_is_paused){
      vTaskDelay(pdMS_TO_TICKS(1));
    }
  }
}

bool hal_button_is_ok_pressed_digital(){
  return digitalRead(PIN_BTN) == LOW;
}



