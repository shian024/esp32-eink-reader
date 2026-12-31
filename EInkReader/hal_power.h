#ifndef HAL_POWER_H
#define HAL_POWER_H

#include <stdint.h>

#define PIN_BAT_ADC 3

void hal_power_init();            // 配置 GPIO20 ADC
int  hal_power_get_battery_mv();  // 换算后的电池电压 (mV)；Wi-Fi 开启时返回缓存值
int  hal_power_get_battery_pct(); // 返回 0~100；未接电池(<2500mV)返回 -1
void hal_power_deep_sleep();      // 关升压、等 03 松手、配 GPIO19 低电平唤醒并休眠
bool hal_power_is_wakeup_from_sleep();
#endif