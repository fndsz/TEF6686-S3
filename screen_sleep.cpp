#include "screen_sleep.h"
#include "settings.h"      /* cfg.brightness / cfg.screenOffSec */
#include "display.h"       /* display_set_brightness() */
#include <Arduino.h>       /* millis() */

/* ==========================================================================
 * §8.53 息屏状态机
 * --------------------------------------------------------------------------
 * 只做三件事：记空闲时间、到期写 display_set_brightness(0)、输入时恢复
 * display_set_brightness(cfg.brightness)。不动 LVGL、不动音频、不动 WiFi。
 *
 * 为什么不用 esp_light_sleep / 关面板电源：
 *   唤醒要重新初始化 SPI / LVGL，网络电台流还会断；而这里只是「暂时不看
 *   屏幕」，关背光最省事、唤醒零延迟、所有链路继续跑。
 *
 * 与 settings 的配合：settings_apply() / settings_set_brightness() 在
 * 息屏态下★不写背光★（只更新 cfg），否则 WEB 改亮度会把屏幕偷偷点亮。
 * ========================================================================== */
static bool     s_active       = false;
static uint32_t s_lastActivity = 0;

void screen_sleep_init() {
  s_active = false;
  s_lastActivity = millis();
}

void screen_sleep_note_activity() {
  s_lastActivity = millis();
}

void screen_sleep_wake() {
  if (s_active) {
    s_active = false;
    display_set_brightness(cfg.brightness);   /* 恢复到用户设定的亮度 */
  }
  s_lastActivity = millis();
}

void screen_sleep_force_off() {
  s_active = true;
  display_set_brightness(0);
}

/* ★输入门★：息屏态下的第一下输入只唤醒，返回 true 让调用方吞掉本次动作 */
bool screen_sleep_on_activity() {
  if (s_active) {
    screen_sleep_wake();
    return true;
  }
  screen_sleep_note_activity();
  return false;
}

void screen_sleep_set_seconds(uint16_t sec) {
  cfg.screenOffSec = screen_off_normalize(sec);
  /* 改成 0（常亮）或任何新档位都立刻亮屏并重新计时，
   * 避免「设成常亮了屏幕还黑着」或旧倒计时立刻把新档位触发掉。 */
  if (s_active) screen_sleep_wake();
  else          s_lastActivity = millis();
}

void screen_sleep_loop() {
  uint16_t sec = screen_off_normalize(cfg.screenOffSec);
  if (sec == 0) {
    if (s_active) screen_sleep_wake();       /* 现场关掉自动息屏 → 立刻亮回来 */
    return;
  }
  if (s_active) return;                      /* 已息屏，等输入唤醒 */
  uint32_t idle = (uint32_t)(millis() - s_lastActivity);
  if (screen_off_due(sec, idle)) {
    s_active = true;
    display_set_brightness(0);
  }
}

bool screen_sleep_active() { return s_active; }

uint32_t screen_sleep_idle_ms() {
  return (uint32_t)(millis() - s_lastActivity);
}

uint32_t screen_sleep_remaining_ms() {
  if (s_active) return 0;
  return screen_off_remaining_ms(screen_off_normalize(cfg.screenOffSec),
                                 screen_sleep_idle_ms());
}

const char* screen_sleep_state_name() {
  return s_active ? "off" : "awake";
}
