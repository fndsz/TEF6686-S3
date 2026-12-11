#pragma once
/* ==========================================================================
 * TriRadio-S3 · 息屏时间纯逻辑 + 运行时状态机接口（§8.53）
 * --------------------------------------------------------------------------
 * 实机要求：
 *   1) 屏幕侧，设置页面把「AM 波段」那一行替换成「息屏时间」
 *   2) WEB 后台增加息屏功能
 *
 * 设计要点：
 *   · 息屏 = 只把背光 PWM 写 0（display_set_brightness(0)）。LCD 内容仍在，
 *     唤醒瞬间即可见，不用重建 LVGL 对象、不停刷新、不动音频与 WiFi。
 *   · 档位 0 / 15 / 30 / 60 / 120 / 300 秒；★默认 0 = 常亮★，
 *     升级后行为与旧版完全一致，不会「烧完屏幕莫名黑了」。
 *   · 任何旋钮 / 按键输入都重置空闲计时；处在息屏态时的第一下输入
 *     ★只唤醒、不执行原本的动作★（防误触切台 / 静音 / 进设置页）。
 *   · WEB 可设档位、立即息屏、立即唤醒、读回倒计时与状态。
 *
 * 本文件上半段是★不碰硬件的纯函数★（档位、文案、到期判定、剩余毫秒），
 * PC 可直接真实编译回归；下半段是 screen_sleep.cpp 实现的状态机接口。
 * ========================================================================== */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

/* ---------------- 档位表（设置页 / WEB / NVS 共用） ---------------- */
#define SCREEN_OFF_OPT_COUNT      6
#define SCREEN_OFF_DEFAULT_SEC    0u   /* 0 = 常亮，不自动息屏 */

static const uint16_t kScreenOffOpts[SCREEN_OFF_OPT_COUNT] = {
  0, 15, 30, 60, 120, 300        /* 秒 */
};

static inline bool screen_off_is_valid(uint16_t sec) {
  for (int i = 0; i < SCREEN_OFF_OPT_COUNT; i++)
    if (kScreenOffOpts[i] == sec) return true;
  return false;
}

/* NVS 被写坏 / 旧值不在档位表 → 回默认 0（常亮），不会算出荒唐的倒计时 */
static inline uint16_t screen_off_normalize(uint16_t sec) {
  return screen_off_is_valid(sec) ? sec : (uint16_t)SCREEN_OFF_DEFAULT_SEC;
}

/* 设置页 A / B 旋钮循环切档：dir>0 前进，dir<0 后退，两头回绕 */
static inline uint16_t screen_off_next(uint16_t cur, int dir) {
  int k = 0;
  for (int i = 0; i < SCREEN_OFF_OPT_COUNT; i++)
    if (kScreenOffOpts[i] == screen_off_normalize(cur)) k = i;
  k = (k + (dir > 0 ? 1 : SCREEN_OFF_OPT_COUNT - 1)) % SCREEN_OFF_OPT_COUNT;
  return kScreenOffOpts[k];
}

static inline uint32_t screen_off_period_ms(uint16_t sec) {
  return (uint32_t)screen_off_normalize(sec) * 1000UL;
}

/* 到期判定：0 档永不到期；用 >= 保证边界时刻就息屏 */
static inline bool screen_off_due(uint16_t sec, uint32_t idleMs) {
  uint32_t period = screen_off_period_ms(sec);
  return period != 0 && idleMs >= period;
}

/* 剩余毫秒：0 档 / 已到期 → 0；WEB 状态卡倒计时用 */
static inline uint32_t screen_off_remaining_ms(uint16_t sec, uint32_t idleMs) {
  uint32_t period = screen_off_period_ms(sec);
  if (period == 0 || idleMs >= period) return 0;
  return period - idleMs;
}

/* 人话文案：0 → 常亮；<60 → N 秒；>=60 → N 分钟。buf 至少 16 字节。 */
static inline void screen_off_label(uint16_t sec, char* buf, size_t cap) {
  if (!buf || cap == 0) return;
  uint16_t s = screen_off_normalize(sec);
  if (s == 0)            snprintf(buf, cap, "常亮");
  else if (s < 60)       snprintf(buf, cap, "%u 秒", (unsigned)s);
  else                   snprintf(buf, cap, "%u 分钟", (unsigned)(s / 60));
}

/* ---------------- 运行时状态机（screen_sleep.cpp 实现） ---------------- */
void screen_sleep_init();                    /* setup 里调一次：重置计时、未息屏 */
void screen_sleep_loop();                    /* loop 每轮调用：判到期 / 关背光 */
void screen_sleep_note_activity();           /* 只重置空闲计时，不改变息屏态 */
bool screen_sleep_on_activity();             /* ★有输入时调用：息屏中→唤醒并返回 true
                                              （调用方应吞掉本次输入）；否则返回 false★ */
void screen_sleep_wake();                    /* 恢复 cfg.brightness 并重置计时 */
void screen_sleep_force_off();               /* WEB 手动立即息屏 */
void screen_sleep_set_seconds(uint16_t sec); /* 改档位立即生效：归一 + 唤醒/重新计时 */
bool screen_sleep_active();                  /* 当前是否处于息屏态 */
uint32_t screen_sleep_idle_ms();             /* 距上次活动的毫秒 */
uint32_t screen_sleep_remaining_ms();        /* 距自动息屏还剩多少毫秒（0 档恒 0） */
const char* screen_sleep_state_name();       /* "awake" / "off" */
