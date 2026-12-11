#pragma once
/* ==========================================================================
 * TriRadio-S3 · 状态栏 WiFi 图标配色纯逻辑（§8.48）
 * --------------------------------------------------------------------------
 * 实机要求：「屏幕侧修正 wifi 连接后状态图标为彩色」。
 *
 * 旧版问题：§8.46 把状态栏右侧换成了 LV_SYMBOL_WIFI 默认图标，但整格
 * wifiLbl 的 text_color 一直是 C_DIM(0x8FA3C0 灰)，无论连没连上都灰。
 * 而离线预览里那个 WiFi 图标从一开始就是彩色的，实机与预览对不上。
 *
 * 本轮做法（布局零改动，只拆一个 label）：
 *   旧 (202,4,54,16) 一格  = 图标 + RSSI，整格 C_DIM
 *   新 (202,4,18,16) wifiIconLbl  = LV_SYMBOL_WIFI，颜色随连接状态变
 *      (220,4,36,16) wifiRssiLbl  = " -52" / " --"，始终 C_DIM 灰
 *      (256,4,56,16) batLbl 不变
 * 于是「只有图标彩色、RSSI 数字保持灰」，与离线预览一致；也不用一个
 * label 里做内联重着色，避免依赖 LVGL 的 recolor 实现差异。
 *
 * 颜色（★§8.52 起改为跟随左上角模式徽章★）：
 *   未连接 → 灰 0x8FA3C0（等同 ui.cpp 的 C_DIM），与 §8.48 一致
 *   已连接 → ★直接取 chipBg 的颜色 accent()★：
 *              FM 青 0x25D0D8 / AM 橙 0xFFA500 / 网络电台紫 0xA78BFA
 *   旧 §8.48 的「弱信号单独变橙」取消：FM / 网络页下橙色与徽章不一致，
 *   违背「颜色一致」。弱信号仍由 sb_wifi_color_name() 给出 weak 档，
 *   WEB 诊断卡与屏上 RSSI 数字负责提示，不再靠图标颜色区分。
 *
 * 三种徽章色在 statusbar.h 里定义为★单一来源★，ui.cpp 的 C_FM / C_AM /
 * C_NET 直接引用它们，accent() 也改调 sb_badge_color(app.mode)，
 * 这样「徽章色」和「WiFi 图标色」不可能出现两个版本对不上的情况。
 *
 * 本文件只放不碰 LVGL 的纯函数，PC 可真实编译回归；ui.cpp 负责把
 * 返回的 24bit RGB 交给 lv_color_hex() 做差异更新（颜色不变就不写 style，
 * 不会像每 200ms 无条件 invalidate 那样让状态栏周期性闪动）。
 * ========================================================================== */
#include "config.h"        /* WifiMode / WIFI_AP */
#include <stdint.h>
#include <stdbool.h>

/* ★§8.52 左上角模式徽章（chipBg）的三种颜色，全工程单一来源★ */
#define SB_BADGE_C_FM    0x25D0D8u   /* FM 调频 · 青 */
#define SB_BADGE_C_AM    0xFFA500u   /* AM 调幅 · 橙 */
#define SB_BADGE_C_NET   0xA78BFAu   /* 网络电台 · 紫 */

#define SB_WIFI_C_OFF    0x8FA3C0u   /* 未连接：灰 = ui.cpp C_DIM */
/* 旧 §8.48 两档保留为常量（兼容历史测试 / 兜底），但已不再用于分档上色 */
#define SB_WIFI_C_GOOD   SB_BADGE_C_FM
#define SB_WIFI_C_WEAK   SB_BADGE_C_AM
#define SB_WIFI_RSSI_WEAK  (-80)     /* dBm，仅用于 WEB 弱信号诊断档位名 */

static inline uint32_t sb_badge_color(RadioMode mode) {
  return mode == MODE_FM ? SB_BADGE_C_FM
       : (mode == MODE_AM ? SB_BADGE_C_AM : SB_BADGE_C_NET);
}

/* ★§8.52：已连接时 WiFi 图标颜色 = 传入的徽章色★
 * rssi 保留在签名里是为了让调用点语义完整，但不再影响颜色；
 * 未连接一律灰。badgeColor 传 0（调用方没取到模式色）时回退旧青，
 * 绝不写出黑色图标。 */
static inline uint32_t sb_wifi_icon_color(bool connected, int rssi,
                                          uint32_t badgeColor) {
  (void)rssi;
  if (!connected) return SB_WIFI_C_OFF;
  if (badgeColor == 0) return SB_BADGE_C_FM;
  return badgeColor;
}

/* 给 PC 回归 / WEB 回显用的人话档位名（弱信号诊断仍保留） */
static inline const char* sb_wifi_color_name(bool connected, int rssi) {
  if (!connected) return "off";
  return (rssi < SB_WIFI_RSSI_WEAK) ? "weak" : "good";
}
static inline bool sb_wifi_is_weak(bool connected, int rssi) {
  return connected && (rssi < SB_WIFI_RSSI_WEAK);
}

/* ==========================================================================
 * §8.49 热点模式下 WiFi 标志呼吸闪烁，连接上后常亮
 * --------------------------------------------------------------------------
 * 判定优先级（实机语义）：
 *   1) STA 已连上 WiFi    → 常亮（★§8.52 颜色跟随模式徽章★）
 *   2) 未连且处于热点模式 WIFI_AP → 呼吸闪烁（等手机连 SZ_Radio 配网）
 *   3) 其余未连状态       → 常亮灰色，不闪
 * 「连接上后常亮」优先于热点模式：旧版 AP+STA 双模下 STA 也可能连着已存
 * WiFi，这时不该再闪。★§8.58 起热点策略改为纯 AP 配网、STA 接口关闭，
 * connected 恒 false，因此热点态恒呼吸；只有切到「保持/收音」并连上
 * 外部 WiFi 才会常亮。★ 颜色与透明度完全解耦：§8.52 改已连接色、
 * §8.54 给热点呼吸态加三色循环，两者都不动 opa 三角波。
 *
 * 呼吸用 millis() 驱动的整数三角波，不启用 LVGL 动画对象：
 *   - 没有额外定时器、不依赖 LVGL tick / 动画开关，PC 可控时钟直接回归
 *   - ui_update() 每 200ms 一拍，周期 2000ms 正好 10 档（64→255→64）
 *   - 只改 18px 图标 label 的整体 opa，RSSI / 电池 / 时钟都不受影响
 * 最小值取 64(25%) 而不是 0：完全消失会像「图标没了」，25% 更像呼吸。
 * 最大值 255 = LV_OPA_COVER，与 LVGL 默认一致，退出呼吸时补写一次即可。
 * ========================================================================== */
#define SB_WIFI_BREATH_PERIOD_MS  2000UL
#define SB_WIFI_BREATH_MIN_OPA    64
#define SB_WIFI_BREATH_MAX_OPA    255   /* LV_OPA_COVER */
#define SB_WIFI_STEADY_OPA        255

typedef enum {
  SB_WIFI_MOTION_STEADY = 0,
  SB_WIFI_MOTION_BREATH = 1
} SbWifiMotion;

static inline SbWifiMotion sb_wifi_motion(bool connected, WifiMode mode) {
  if (connected) return SB_WIFI_MOTION_STEADY;   /* 连接上后一定常亮 */
  if (mode == WIFI_AP) return SB_WIFI_MOTION_BREATH;
  return SB_WIFI_MOTION_STEADY;                 /* 普通离线：灰常亮 */
}

static inline uint8_t sb_wifi_breath_opa(uint32_t nowMs) {
  uint32_t p    = nowMs % SB_WIFI_BREATH_PERIOD_MS;
  uint32_t half = SB_WIFI_BREATH_PERIOD_MS / 2UL;
  uint32_t tri  = (p < half) ? p : (SB_WIFI_BREATH_PERIOD_MS - p);
  return (uint8_t)(SB_WIFI_BREATH_MIN_OPA +
    (uint32_t)(SB_WIFI_BREATH_MAX_OPA - SB_WIFI_BREATH_MIN_OPA) * tri / half);
}

static inline uint8_t sb_wifi_opa(bool connected, WifiMode mode, uint32_t nowMs) {
  return (sb_wifi_motion(connected, mode) == SB_WIFI_MOTION_BREATH)
       ? sb_wifi_breath_opa(nowMs)
       : (uint8_t)SB_WIFI_STEADY_OPA;
}

static inline const char* sb_wifi_motion_name(bool connected, WifiMode mode) {
  return (sb_wifi_motion(connected, mode) == SB_WIFI_MOTION_BREATH)
       ? "breath" : "steady";
}

/* ==========================================================================
 * §8.54 热点模式下状态栏 WiFi 标志「三色呼吸」
 * --------------------------------------------------------------------------
 * 实机要求：「屏幕侧 热点模式下 状态栏 WiFi标志 三色呼吸」。
 *
 * §8.49 时热点呼吸态是★灰色★图标 + opa 64↔255 三角波；§8.52 又让
 * 已连接图标跟随模式徽章色（FM 青 / AM 橙 / 网络紫），但明确写了
 * 「未连接仍灰」。于是热点等待配网时，右边图标一直是灰的，和整机
 * 三色体系不搭。
 *
 * 本轮做法：只改「未连 + WIFI_AP」这一态的★颜色★，透明度完全不动。
 *   · 三色直接复用 §8.52 的三种徽章色（SB_BADGE_C_*），零新增色值，
 *     屏上 chipBg、已连接图标、热点呼吸图标共用同一组常量
 *   · 节奏与呼吸对齐：★一次完整呼吸（2000ms）用一种颜色★，
 *     青 → 橙 → 紫 → 青…… 6 秒一轮，每色都经历 64→255→64
 *   · 不用 LVGL 动画、不新增定时器：ui_update() 200ms 节拍里
 *     用同一个 millis() 算颜色索引，s_lastWifiCol 差异更新只在
 *     换色那一拍写一次 style（每 2s 一次），不会让状态栏闪烁
 *
 * 判定优先级与 §8.49 完全一致：
 *   1) STA 已连上 WiFi → 常亮，颜色仍由 §8.52 跟随模式徽章（不三色）
 *   2) 未连 + WIFI_AP  → ★三色呼吸★（本轮唯一改动的态）
 *   3) 其余离线        → 灰常亮，不闪不三色
 * ★§8.58 纯 AP 配网下 STA 已关闭，不会「一边连着一边三色闪」；
 * 1) 只在「保持 / 收音」策略下成立。★
 *
 * sb_wifi_display_color() 是屏上 ui.cpp 与 WEB /api/status 的★统一决策★，
 * 保证「WEB 回显的颜色」和「屏上实际写的颜色」永远同源。
 * ========================================================================== */
#define SB_WIFI_AP_COLOR_COUNT     3
/* 一次呼吸换一色：与 §8.49 的呼吸周期同值，颜色边界正好落在 opa 谷值 */
#define SB_WIFI_AP_COLOR_PERIOD_MS  SB_WIFI_BREATH_PERIOD_MS   /* 2000UL */

/* 三色 = 三种模式徽章色，顺序固定：FM 青 → AM 橙 → 网络紫 */
static const uint32_t kSbWifiApColors[SB_WIFI_AP_COLOR_COUNT] = {
  SB_BADGE_C_FM, SB_BADGE_C_AM, SB_BADGE_C_NET
};
static const char* const kSbWifiApColorNames[SB_WIFI_AP_COLOR_COUNT] = {
  "cyan", "orange", "purple"
};

static inline uint8_t sb_wifi_ap_color_index(uint32_t nowMs) {
  return (uint8_t)((nowMs / SB_WIFI_AP_COLOR_PERIOD_MS) %
                   (uint32_t)SB_WIFI_AP_COLOR_COUNT);
}

static inline uint32_t sb_wifi_ap_color(uint32_t nowMs) {
  return kSbWifiApColors[sb_wifi_ap_color_index(nowMs)];
}

static inline const char* sb_wifi_ap_color_name(uint32_t nowMs) {
  return kSbWifiApColorNames[sb_wifi_ap_color_index(nowMs)];
}

/* ★统一决策★：屏上 / WEB 都调它，返回当前 WiFi 图标应显示的 24bit RGB。
 * nowMs 只在热点呼吸态参与取值；其余态传什么都不会影响结果。 */
static inline uint32_t sb_wifi_display_color(bool connected, WifiMode mode,
                                             int rssi, uint32_t badgeColor,
                                             uint32_t nowMs) {
  if (connected) return sb_wifi_icon_color(true, rssi, badgeColor);  /* §8.52 */
  if (sb_wifi_motion(connected, mode) == SB_WIFI_MOTION_BREATH)
    return sb_wifi_ap_color(nowMs);                                  /* §8.54 */
  return SB_WIFI_C_OFF;                                              /* 灰常亮 */
}

