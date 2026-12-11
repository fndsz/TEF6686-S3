#pragma once
/* ==========================================================================
 * TriRadio-S3 · 旋钮方向出厂默认与升级迁移纯逻辑（§8.51）
 * --------------------------------------------------------------------------
 * 实机要求：「A按键 改为正向」。
 *
 * §8.47 时用一个宏 DEF_ENC_REVERSE=1 把 A / B 同时设成反向；现在 A 要
 * 单独回到正向、B 保持反向，必须拆成两个独立常量，否则改 A 会连 B 一起改。
 *
 * 更关键的坑：老设备 NVS 里已经有 cfgv2 / enca=true，getBool(key, 默认值)
 * 会直接返回旧值把新默认盖掉 —— 只改 settings_factory_defaults() 不生效。
 * 所以新增一次性迁移键 cfgv3：首次运行本版把 enca 强制写回正向并落盘；
 * 之后 cfgv3 存在就完全尊重用户后续用 enca 命令改的值，绝不反复覆盖。
 *
 * 本文件只放不碰 Arduino / Preferences / LVGL 的纯函数，PC 可真实编译回归。
 * ========================================================================== */
#include <stdint.h>
#include <stdbool.h>

#define ENC_A_DEFAULT_REVERSE  0      /* ★A 正向★ */
#define ENC_B_DEFAULT_REVERSE  1      /* B 保持 §8.47 的反向 */
#define ENC_CFG_V3_KEY         "cfgv3"

static inline bool enc_a_default_reverse() { return ENC_A_DEFAULT_REVERSE != 0; }
static inline bool enc_b_default_reverse() { return ENC_B_DEFAULT_REVERSE != 0; }

/* ★cfgv3 迁移决策★
 * cfgv3Exists=false → 本版首次运行，A 强制回出厂正向（忽略 NVS 旧值）
 * cfgv3Exists=true  → 尊重现存值：用户后来 enca 1 改回反向也不会被覆盖
 * B 不参与 v3 迁移，保持 NVS 原值（§8.47 已是反向）。 */
static inline bool enc_a_after_upgrade(bool cfgv3Exists, bool storedA) {
  return cfgv3Exists ? storedA : enc_a_default_reverse();
}
static inline bool enc_b_after_upgrade(bool storedB) { return storedB; }

static inline const char* enc_dir_name(bool reverse) {
  return reverse ? "反向" : "正向";
}
