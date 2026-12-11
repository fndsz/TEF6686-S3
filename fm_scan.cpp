#include "fm_scan.h"
#include "fm_presets.h"
#include "tef6686.h"
#include <string.h>
#include <stdio.h>

/* ===========================================================================
 * §8.33 全频段搜索实现
 *
 * 判据不是「单点场强够高就存」，而是 ★局部峰值★：
 *   连续采样中，某点场强 ≥ 限值且比下一点更高 → 认定该点是电台中心。
 *   这样（a）同一个电台在 ±100 kHz 上都有信号时只存中心频点一次，
 *   （b）相邻两个电台紧贴时各自成峰，不会被并成一台。
 * 再加最小间距 FM_SCAN_MIN_GAP_KHZ 兜底滤掉噪声毛刺。
 * 这与 NXP 生态 TEF6686 自动搜台的「采样 / 灵敏度 / 自动保存」思路一致，
 * 但不依赖未公开的 Search Tune 命令与状态位，纯软件可控、可 PC 测试。
 * =========================================================================== */
#define FM_SCAN_MIN_GAP_KHZ   200   /* 相邻两台最小间隔，滤噪声毛刺 */

enum Phase : uint8_t { PH_IDLE = 0, PH_TUNE = 1, PH_SETTLE = 2, PH_READ = 3 };

static bool     s_active = false;
static bool     s_append = false;
static Phase    s_phase  = PH_IDLE;
static uint16_t s_idx    = 0;
static uint32_t s_at     = 0;
static uint32_t s_curFreq = FM_MIN_KHZ;
static uint16_t s_foundN = 0;
static uint32_t s_found[FM_PRESET_MAX];
static uint8_t  s_threshold = FM_SCAN_THRESHOLD_DBUV;
static FmScanDoneCb s_doneCb = nullptr;

/* 峰值检测的前一点状态 */
static bool     s_prevValid = false;
static float    s_prevLevel = 0;
static uint32_t s_prevFreq  = 0;

/* ★§8.39：75000→108000 kHz / 100 kHz = 330 步 + 1 = 331 点
 * （旧 87.5→108.0 是 206 点）。公式跟着 FM_MIN_KHZ 走，不再写死数字。 */
static uint16_t total_steps() {
  return (uint16_t)((FM_MAX_KHZ - FM_MIN_KHZ) / FM_SCAN_STEP_KHZ + 1);
}

bool     fm_scan_active()  { return s_active; }
uint16_t fm_scan_found()   { return s_foundN; }
const uint32_t* fm_scan_found_freqs() { return s_found; }
uint32_t fm_scan_freq_khz(){ return s_curFreq; }
uint32_t fm_scan_threshold_dbuV_x10() { return (uint32_t)s_threshold * 10; }

uint8_t fm_scan_pct() {
  /* ★不因 s_active=false 就清成 0★：结束时 s_idx 已走到 total_steps()，
   * 自然返回 100；中止时保留当前进度，便于屏上 /api/status 显示停在哪。
   * app_fm_scan_loop() 每轮都读这个值，若这里归 0 会把完成回调里
   * 刚写好的 100 又覆盖掉。 */
  uint16_t n = total_steps();
  uint32_t p = (uint32_t)s_idx * 100 / (n ? n : 1);
  return (uint8_t)(p > 100 ? 100 : p);
}

bool fm_scan_set_threshold(uint8_t dbuv) {
  if (dbuv < 10 || dbuv > 60) return false;
  s_threshold = dbuv;
  return true;
}

void fm_scan_init() {
  s_active = false; s_phase = PH_IDLE; s_idx = 0; s_foundN = 0;
  s_prevValid = false; s_prevLevel = 0; s_prevFreq = 0;
  s_threshold = FM_SCAN_THRESHOLD_DBUV;
}
void fm_scan_set_done_cb(FmScanDoneCb cb) { s_doneCb = cb; }

static void push_freq(uint32_t f) {
  if (s_foundN >= FM_PRESET_MAX) return;
  if (s_foundN > 0 && f - s_found[s_foundN - 1] < FM_SCAN_MIN_GAP_KHZ) return;
  s_found[s_foundN++] = f;
}

bool fm_scan_start(bool append) {
  if (s_active) return false;                /* 已在搜台，避免重入打断 */
  s_append = append;
  s_active = true;
  s_phase = PH_TUNE;
  s_idx = 0;
  s_foundN = 0;
  s_curFreq = FM_MIN_KHZ;
  s_prevValid = false; s_prevLevel = 0; s_prevFreq = 0;
  s_at = millis();
  Serial.printf("[FM] 全局搜台启动 75.00~108.00 MHz · %u 点 · 限值 %u dBμV · %s\n",
                (unsigned)total_steps(), (unsigned)s_threshold,
                append ? "追加" : "覆盖并自动保存");
  return true;
}

void fm_scan_stop() {
  if (!s_active) return;
  s_active = false; s_phase = PH_IDLE;
  Serial.printf("[FM] 全局搜台已中止 · 已采样 %u 点 · 命中 %u 台（不提交）\n",
                (unsigned)s_idx, (unsigned)s_foundN);
}

static void finish() {
  /* 收尾：最后一点若仍是峰，补存一次 */
  if (s_prevValid && s_prevLevel >= (float)s_threshold) push_freq(s_prevFreq);
  s_active = false;
  s_phase = PH_IDLE;

  char report[256] = {0};
  bool ok = fm_presets_commit_scan(s_found, s_foundN, s_append, report, sizeof(report));
  Serial.printf("[FM] 搜台结束 %u 点 · 命中 %u 台 · %s\n",
                (unsigned)s_idx, (unsigned)s_foundN, report);
  if (s_doneCb) s_doneCb(s_foundN, fm_presets_count(), ok ? report : "保存失败，看串口");
}

void fm_scan_loop() {
  if (!s_active) return;
  uint32_t now = millis();

  switch (s_phase) {
    case PH_TUNE: {
      uint32_t f = FM_MIN_KHZ + (uint32_t)s_idx * FM_SCAN_STEP_KHZ;
      if (f > FM_MAX_KHZ || s_idx >= total_steps()) { finish(); return; }
      s_curFreq = f;
      /* tef_tune 内部有 40ms 稳定延时；之后再由 SETTLE 补 FM_SCAN_SETTLE_MS，
       * 保证 Get_Quality_Data 读到的是 settled 值，不会把上一台读成这一台。 */
      tef_tune(MODE_FM, AM_MW, f, FM_SCAN_STEP_KHZ);
      s_at = now;
      s_phase = PH_SETTLE;
      return;
    }
    case PH_SETTLE:
      if ((uint32_t)(now - s_at) < FM_SCAN_SETTLE_MS) return;
      s_phase = PH_READ;
      return;
    case PH_READ: {
      float dbuv = 0;
      bool ok = tef_read_quality(dbuv);
      bool valid = ok && dbuv >= (float)s_threshold;
      /* 前一点是局部峰：这一点的场强回落（或掉到限值以下）时提交前一点 */
      if (s_prevValid && s_prevLevel >= (float)s_threshold &&
          (!valid || dbuv < s_prevLevel)) {
        push_freq(s_prevFreq);
      }
      s_prevValid = valid;
      s_prevLevel = dbuv;
      s_prevFreq  = s_curFreq;
      s_idx++;
      s_phase = PH_TUNE;
      return;
    }
    default:
      s_active = false;
      return;
  }
}
