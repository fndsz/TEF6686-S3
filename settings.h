#pragma once
#include "config.h"

extern Settings cfg;

void settings_load();                  /* Preferences -> cfg，首次写入默认值 */
void settings_save();                  /* cfg -> Preferences */
void settings_apply();                 /* 应用到硬件：亮度 / 音量 / 静音 / 编码器方向 */
void settings_set_brightness(uint8_t v);
void settings_set_wifi_mode(WifiMode m);
void settings_save_wifi(const char* ssid, const char* pass);
bool settings_get_wifi(String& ssid, String& pass);
void settings_factory_defaults(bool save = true);
