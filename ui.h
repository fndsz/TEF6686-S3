#pragma once
/* 320x240 横屏 UI（LVGL 8.4），绝对坐标与 UI 预览图一致
 * scr_main     : 状态栏 / 频率卡 / 强度卡 / 刻度尺 / 信息卡 / 底栏
 * scr_settings : 亮度、FM/AM 步进、A/B 正反向、AM 波段、WiFi 模式、配网、WEB
 */
#include "config.h"

void ui_init();
void ui_update();                       /* 每 ~200 ms 刷新 */
void ui_open_settings();
void ui_close_settings();
bool ui_in_settings();
void ui_settings_rotate(int dir, bool fromA); /* A：换行；B：改值 */
void ui_settings_click();               /* 旋钮A 短按：改值 / 进入 */
void ui_settings_back();                /* 旋钮B 短按：返回主界面 */
void ui_show_notice(const char* text, uint16_t ms);

/* ★§8.38 AM 频率菜单（17 段）：AM 页长按 A 弹出，A 旋转选择，A 单击确认★ */
bool ui_am_menu_active();
void ui_am_menu_open();
void ui_am_menu_close(bool cancelled);
void ui_am_menu_move(int dir);
void ui_am_menu_confirm();
