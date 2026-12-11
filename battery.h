#pragma once
/* ==========================================================================
 * TriRadio-S3 · 电池采样纯逻辑（§8.46）
 * --------------------------------------------------------------------------
 * 屏幕侧状态栏要显示「LVGL 默认电池图标（竖条格数分级）+ 百分比」，
 * 电量来自 ADC1_CH2 / GPIO3 的外部分压。本文件只放★不碰硬件★的纯函数，
 * 方便 PC 端真实编译回归；analogRead / pinMode 在 battery.cpp。
 *
 * 用户给的口径（config.h 原文保留）：
 *   PIN_BAT_ADC 3 / PIN_AUDIO_SRC_SEL 13（本轮不驱动）
 *   BAT_DIV_RATIO 2.0f / BAT_ADC_CAL 1.00f
 *   运行时值存于 g_state.batDiv / batCal，可 WEB 或串口改并写 NVS
 * 本工程等价落地为 cfg.batDiv / cfg.batCal（NVS 键 batdiv / batcal）。
 *
 * 换算链（每一步都有兜底，绝不把乱读数显示成 100%）：
 *   raw(0..4095) → Vadc = raw/4095 × 3.3V
 *                → Vbat = Vadc × batDiv × batCal
 *   Vbat 不在 [0.20, 5.00] V → 「未接 / 浮空 / 分压接错」，显示 "--"
 *   否则按 Li-ion 3.30V=0% / 4.20V=100% 线性钳位到 0..100
 *   pct → BAT_LV_* 五档 → ui.cpp 映射到 LV_SYMBOL_BATTERY_* 竖条图标
 * ========================================================================== */
#include "config.h"
#include <stdint.h>

/* 电量档位 → LVGL 内置电池符号（竖条格数）的间接枚举。
 * 纯逻辑层不引用 LV_SYMBOL_*，PC 回归不需要 LVGL 桩。 */
enum BatLevel : uint8_t {
  BAT_LV_UNKNOWN = 0,   /* ADC 无效 / 未接分压 → 显示空电池 + "--" */
  BAT_LV_EMPTY,         /* 0..19%   → BATTERY_EMPTY */
  BAT_LV_1,             /* 20..44%  → BATTERY_1   */
  BAT_LV_2,             /* 45..69%  → BATTERY_2   */
  BAT_LV_3,             /* 70..89%  → BATTERY_3   */
  BAT_LV_FULL           /* 90..100% → BATTERY_FULL */
};

static inline float bat_clamp_div(float v) {
  if (v < BAT_DIV_MIN || v > BAT_DIV_MAX) return BAT_DIV_RATIO;
  return v;
}
static inline float bat_clamp_cal(float v) {
  if (v < BAT_CAL_MIN || v > BAT_CAL_MAX) return BAT_ADC_CAL;
  return v;
}

/* raw → 电池端电压。div / cal 已在 settings_load() 里钳过位，
 * 这里再钳一次，保证任何调用路径（含 PC 测试注入）都不会算出荒唐值。 */
static inline float bat_voltage_from_raw(uint16_t raw, float div, float cal) {
  return (float)raw * BAT_ADC_VREF / BAT_ADC_MAX * bat_clamp_div(div) * bat_clamp_cal(cal);
}

/* 浮空脚常见两种极端：raw≈0（0V）或 raw≈4095（满量程 × 2 = 6.6V）。
 * 两者都判无效，屏上显示 "--" 而不是「0%」或「100%」误导用户。 */
static inline bool bat_voltage_plausible(float v) {
  return v >= BAT_VALID_MIN_V && v <= BAT_VALID_MAX_V;
}

static inline uint8_t bat_pct_from_voltage(float v) {
  if (v <= BAT_V_EMPTY) return 0;
  if (v >= BAT_V_FULL)  return 100;
  return (uint8_t)((v - BAT_V_EMPTY) * 100.0f / (BAT_V_FULL - BAT_V_EMPTY) + 0.5f);
}

static inline BatLevel bat_level(uint8_t pct, bool valid) {
  if (!valid) return BAT_LV_UNKNOWN;
  if (pct >= 90) return BAT_LV_FULL;
  if (pct >= 70) return BAT_LV_3;
  if (pct >= 45) return BAT_LV_2;
  if (pct >= 20) return BAT_LV_1;
  return BAT_LV_EMPTY;
}

/* 硬件侧接口在 battery.cpp；声明放本模块，不散落到 app_state.h。 */
void battery_init();
bool battery_read(uint16_t& raw, float& volt, uint8_t& pct);

static inline const char* bat_level_name(BatLevel l) {
  switch (l) {
    case BAT_LV_FULL:   return "full";
    case BAT_LV_3:      return "3/4";
    case BAT_LV_2:      return "1/2";
    case BAT_LV_1:      return "1/4";
    case BAT_LV_EMPTY:  return "empty";
    default:            return "unknown";
  }
}
