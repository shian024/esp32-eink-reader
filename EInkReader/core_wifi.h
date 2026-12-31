#ifndef CORE_WIFI_H
#define CORE_WIFI_H

#include <Arduino.h>

bool core_wifi_start();   // 启动热点和上传网页
void core_wifi_update();  // 传书模式下每轮 loop() 调用，处理网页和上传请求
bool core_wifi_stop();    // 收尾上传、停止网页服务，确认 Wi-Fi 已关闭

#endif