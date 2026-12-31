#ifndef UI_APP_H
#define UI_APP_H

void ui_app_init();    // 扫描书单并画出初始书架
void ui_app_update();  // 放进 loop()，统一接管按键与 Wi-Fi 状态机

#endif