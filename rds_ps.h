#pragma once
/* ==========================================================================
 * TriRadio-S3 · RDS PS 占位串纯逻辑（§8.50）
 * --------------------------------------------------------------------------
 * 实机问题：「收音机页面 RDS 行 等待电台信息 显示不完整」。
 *
 * 根因不是标签裁切，是★字符串本身被 snprintf 按字节截断★：
 *   app_state.h 旧定义  char rdsPs[16];
 *   「等待电台信息」= 6 汉字 × 3B UTF-8 = 18B，加 '\0' 要 19B
 *   snprintf(app.rdsPs, 16, "等待电台信息") → 只写 15B + NUL
 *   15B 正好是 5 个完整汉字 → 屏上是「等待电台信」，第 6 字「息」没了
 *   tef_read_status() 每秒重写占位，同样截断；WEB /api/status 的 rds
 *   字段也是半截。
 *
 * 而 §8.36 的 fm_rds_ps_for_screen() 用 strcmp 精确比对完整串
 * 「等待电台信息」，截断后的「等待电台信」不匹配 → 没被过滤 →
 * 半截文字就摆到了 RDS 徽章后边。这就是「显示不完整」的完整链条。
 *
 * 本轮两层修复：
 *   A) RDS_PS_BUF 16 → 32，源头不再截断（WEB / 串口诊断也拿到完整串）
 *   B) 占位判定改为★前缀★「等待电台」，能识别完整串 / 带省略号 /
 *      旧版截断的「等待电台信」/ 任何残留变体；屏上一律归一成完整的
 *      RDS_PS_WAIT_TEXT 再显示。即使旧设备 NVS 或旧固件残留半截串，
 *      也不会再出现缺字。
 *
 * 显示策略（本轮按实机要求改为「完整显示」）：
 *   cfg.rdsWaitShow = true  → 未锁台时显示完整「等待电台信息」（默认）
 *   cfg.rdsWaitShow = false → 回到 §8.36 的「右段留空」
 *   真实 RDS PS（如 CITY FM）两种情况都原样显示。
 *   WEB / 串口用 rdswait 0|1 现场切，写 NVS，不用重新编译。
 *
 * 本文件只放不碰 Arduino / LVGL 的纯函数，PC 可真实编译回归。
 * ========================================================================== */
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#define RDS_PS_BUF          32      /* ★§8.50：16 → 32，装得下 6 汉字 + NUL★ */
#define RDS_PS_WAIT_TEXT    "等待电台信息"
#define RDS_PS_WAIT_PREFIX  "等待电台"   /* 前缀判定，覆盖截断 / 省略号变体 */

/* --------------------------------------------------------------------------
 * UTF-8 安全拷贝：cap 不够时按「字符边界」回退，绝不切出半个汉字。
 * snprintf 是按字节截断的，这是本类 bug 的通用护栏。
 * 返回实际写入的字节数（不含 NUL）。
 * -------------------------------------------------------------------------- */
static inline size_t rds_ps_write(char* dst, size_t cap, const char* src) {
  if (!dst || cap == 0) return 0;
  if (!src) { dst[0] = '\0'; return 0; }
  size_t len = strlen(src);
  size_t n   = (len < cap - 1) ? len : (cap - 1);
  /* n 若落在某个多字节字符的续字节(10xxxxxx)上，向前退到该字符起始 */
  while (n > 0 && ((unsigned char)src[n] & 0xC0u) == 0x80u) n--;
  memcpy(dst, src, n);
  dst[n] = '\0';
  return n;
}

/* ★占位判定用前缀，不再 strcmp 完整串★
 * 「等待电台信」(旧 16B 截断) / 「等待电台信息」/「等待电台信息…」全部命中。
 * 真实 RDS PS 是 8 字符电台名，不会以这四个汉字开头。 */
static inline bool rds_ps_is_wait(const char* s) {
  if (!s || s[0] == '\0') return false;
  return strncmp(s, RDS_PS_WAIT_PREFIX, strlen(RDS_PS_WAIT_PREFIX)) == 0;
}

/* 屏上用：占位 → 完整文案 / 空串；真实 PS 原样返回。
 * 返回的是静态常量或入参指针，生命周期安全。 */
static inline const char* rds_ps_for_screen(const char* ps, bool showWait) {
  if (!ps || ps[0] == '\0') return "";
  if (rds_ps_is_wait(ps)) return showWait ? RDS_PS_WAIT_TEXT : "";
  return ps;
}

/* WEB / 串口诊断用：任何占位变体都归一成完整串，避免 /api/status 返回半截字 */
static inline const char* rds_ps_normalize(const char* ps) {
  return rds_ps_is_wait(ps) ? RDS_PS_WAIT_TEXT : (ps ? ps : "");
}
