#include "hal_power.h"
#include "hal_button.h"
#include "hal_display.h"
#include <Arduino.h>
#include <SD_MMC.h>
#include <WiFi.h>
#include <esp_sleep.h>
#include <driver/rtc_io.h>

static constexpr float BAT_DIVIDER_RATIO = 5.5333f; // EPDiy V7 680k + 150k 分压 (830 / 150)
static int s_last_bat_mv = 0;
RTC_DATA_ATTR static int s_shown_pct = -1;

void hal_power_init(){
    gpio_reset_pin((gpio_num_t)PIN_BAT_ADC);
    analogReadResolution(12);
    pinMode(PIN_BAT_ADC,INPUT);
    analogSetPinAttenuation(PIN_BAT_ADC,ADC_11db);
    
    int raw = analogReadMilliVolts(PIN_BAT_ADC);
    int bat_mv = hal_power_get_battery_mv();
    printf("raw:%d,bat_mv:%d\n",raw,bat_mv);
}

int hal_power_get_battery_mv(){
    if (WiFi.getMode() != WIFI_OFF) return s_last_bat_mv;
    int sum_mv = 0;
    int min_mv = 99999;
    int max_mv = 0;
    for(int i=0; i<16;i++){  
        int v = analogReadMilliVolts(PIN_BAT_ADC);
        sum_mv += v;
        if(v<min_mv) min_mv = v;
        if(v>max_mv) max_mv = v;
        delay(1);
    }
    float avg_mv = (sum_mv - min_mv - max_mv) / 14.0f;
    s_last_bat_mv = static_cast<int>(avg_mv * BAT_DIVIDER_RATIO + 0.5f);
    return s_last_bat_mv;
}

int hal_power_get_battery_pct(){
    int mv = hal_power_get_battery_mv();
    if(mv<2500) return -1;
    
    int raw_pct = 0;
    if      (mv >= 4200) raw_pct = 100;
    else if (mv >= 4060) raw_pct = 85 + (mv - 4060) * 15 / (4200 - 4060);
    else if (mv >= 3920) raw_pct = 65 + (mv - 3920) * 20 / (4060 - 3920);
    else if (mv >= 3820) raw_pct = 45 + (mv - 3820) * 20 / (3920 - 3820);
    else if (mv >= 3740) raw_pct = 25 + (mv - 3740) * 20 / (3820 - 3740);
    else if (mv >= 3650) raw_pct = 10 + (mv - 3650) * 15 / (3740 - 3650);
    else if (mv >= 3500) raw_pct = (mv - 3500) * 10 / (3650 - 3500);
    
    static unsigned long s_last_rise_ms = 0;
    static bool s_rising = false;

    unsigned long now_ms = millis();

    if (s_shown_pct < 0 || raw_pct == 0) {
        s_shown_pct = raw_pct;
        s_rising = false;
        s_last_rise_ms = now_ms;

    } else if (raw_pct <= s_shown_pct - 2) {
        s_shown_pct = raw_pct;
        s_rising = false;
        s_last_rise_ms = now_ms;

    } else {
        if (!s_rising && (raw_pct >= s_shown_pct + 5 || raw_pct == 100))  {
            s_rising = true;
            s_last_rise_ms = now_ms;
        }

        if (raw_pct <= s_shown_pct) {
            s_rising = false;
        }

        if (s_rising && s_shown_pct < 100 && now_ms - s_last_rise_ms >= 90000UL) {
            s_shown_pct++;
            s_last_rise_ms = now_ms;
        }
    }

    return s_shown_pct;
}

void hal_power_deep_sleep(){
    hal_button_set_paused(true);
    hal_display_sleep();
    SD_MMC.end();
    
    while (hal_button_is_ok_pressed_digital()){
        delay(20);
    }
    delay(80);

    rtc_gpio_pullup_dis(GPIO_NUM_19);
    rtc_gpio_pulldown_dis(GPIO_NUM_19);
    esp_sleep_enable_ext0_wakeup(GPIO_NUM_19, 0);
    
    Serial.flush();
    esp_deep_sleep_start();
}


bool hal_power_is_wakeup_from_sleep() {
    return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0;
}