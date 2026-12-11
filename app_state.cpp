#include "app_state.h"
#include "am_menu.h"    /* ★§8.38 AM 频率菜单（17 段）★ */
#include "settings.h"
#include "enc_default.h"   /* ★§8.51 enc_dir_name / A 正向★ */
#include "screen_sleep.h"  /* ★§8.53 息屏时间命令★ */
#include "tef6686.h"
#include "net_audio.h"
#include "wifi_mgr.h"
#include "display.h"
#include "encoder.h"
#include "stations.h"
#include "fm_presets.h"
#include "fm_scan.h"
#include "Arduino.h"    /* ★§8.45 digitalRead / digitalWrite / LOW / HIGH★ */
#include "battery.h"    /* ★§8.46 电池换算纯逻辑★ */
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>

AppState app = {};
char g_last_cmd_report[256] = {0};

/* 节目表已移到 stations.cpp：运行期可编辑 + NVS 持久化（CSV 30K 上限、
 * 台数不限），WEB 后台支持导入 / 导出 / 单台增 / 单台删 / 一键清除。
 * 出厂默认 48 台用户清单（§8.57）由 stations_init() 在文件/旧 NVS
 * 都无记录时载入；已导入过列表的设备读文件优先，不被覆盖。 */

static bool s_dirty = false;
static uint32_t s_lastSave = 0;
/* ★§8.34：本次搜台是否为「追加」。覆盖搜台清空旧表后必须把选中下标
 * 重置到第 1 个新频率，否则旧下标会指向新表里完全不同的台。 */
static bool s_scanAppend = false;

uint32_t app_current_freq_khz() {
  if (app.mode == MODE_NET) return 0;
  return app.mode == MODE_FM ? app.fmFreqKhz : app.amFreqKhz[app.amBand];
}
uint16_t app_current_step_khz() {
  return app.mode == MODE_FM ? app.fmStepKhz : app.amStepKhz[app.amBand];
}

/* ===========================================================================
 * ★ §8.33 FM 预置台 / 全频段自动搜台（屏幕侧 + WEB 共用）★
 *
 * 数据落点 fm_presets.cpp，扫描状态机 fm_scan.cpp。这里只负责：
 *   - 把「预置表」映射成 AppState 的显示镜像（屏上 /api/status 都读它）
 *   - 手势 / WEB 命令的动作入口（切预置、启动/中止搜台）
 *   - 搜台完成后的收尾：选中第一台、调谐、弹结果
 * 三者都不碰网络电台节目表，互不干扰。
 * =========================================================================== */
static void on_scan_done(uint16_t found, uint16_t total, const char* report) {
  app_fm_sync_presets();
  /* ★§8.34：覆盖搜台把上次记忆清空了 → 选中下标重置到第 1 个新频率；
   * 追加搜台保留旧表 → 仍停在当前台（越界才归第 1 台）。 */
  if (!s_scanAppend) app.fmPresetIndex = fm_presets_count() > 0 ? 0 : -1;
  /* ★扫描状态机是直接 tef_tune() 逐点走的，不改 app.fmFreqKhz；
   * 结束必须显式调谐回去，否则屏上会停在最后一个采样点 108.00。
   * 覆盖后一个台都没搜到 → 回到搜台前的频率，列表为空、标尺无标记。 */
  if (fm_presets_count() > 0) {
    int16_t idx = app.fmPresetIndex;
    if (idx < 0 || idx >= (int16_t)fm_presets_count()) idx = 0;
    app.fmPresetIndex = idx;
    app_set_freq(fm_presets_list()[idx].freqKhz);
  } else {
    app_set_freq(app.fmFreqKhz);
  }
  app_fm_sync_presets();
  app.fmScanActive = false;
  app.fmScanPct    = 100;
  app.fmScanFound  = found;
  app_set_notice(report, 3200);                   /* 结果条含「自动保存 N 台」 */
  Serial.printf("[FM] %s\n", report);
  (void)total;
}

void app_fm_sync_presets() {
  uint16_t n = fm_presets_count();
  const FmPreset* l = fm_presets_list();
  app.fmPresetCount = n;
  if (n == 0 || !l) {
    app.fmPresetIndex = -1;
    app.fmPresetFreqKhz = 0;
    app.fmPresetName[0] = '\0';
    return;
  }
  /* ★ -1 是合法状态：手动调谐到「不在预置表」的频率，屏上显示「手动」。
   * 只有「下标越界」（例如 WEB 删掉了当前台）才归 -1，不能强行归 0，
   * 否则 ui_update / /api/status 会把实际没选中的台说成第 1 台。 */
  if (app.fmPresetIndex >= (int16_t)n) app.fmPresetIndex = -1;
  if (app.fmPresetIndex < 0) {
    app.fmPresetFreqKhz = 0;
    app.fmPresetName[0] = '\0';
    return;
  }
  app.fmPresetFreqKhz = l[app.fmPresetIndex].freqKhz;
  snprintf(app.fmPresetName, sizeof(app.fmPresetName), "%s",
           l[app.fmPresetIndex].name);
}

void app_cycle_fm_preset(int dir) {
  uint16_t n = fm_presets_count();
  const FmPreset* l = fm_presets_list();
  if (n == 0 || !l) {
    app_set_notice("无 FM 预置 · 长按 A 全局搜台", 2200);
    return;
  }
  if (app.mode != MODE_FM) app_set_mode(MODE_FM, false);
  int cur = app.fmPresetIndex;
  if (cur < 0) cur = (dir >= 0) ? -1 : 0;       /* -1 时 +1 → 第 1 台，-1 → 最后一台 */
  int next = (cur + (dir >= 0 ? 1 : -1) + (int)n) % (int)n;
  app.fmPresetIndex = next;
  app_set_freq(l[next].freqKhz);                 /* 内部会按频率回查预置下标 */
  app_fm_sync_presets();
  char b[80];
  snprintf(b, sizeof(b), "预置 %d/%u · %lu.%02lu %s",
           next + 1, (unsigned)n,
           (unsigned long)(l[next].freqKhz / 1000),
           (unsigned long)((l[next].freqKhz % 1000) / 10), l[next].name);
  app_set_notice(b, 2000);
  s_dirty = true;
}

bool app_fm_scan_start(bool append) {
  if (app.mode != MODE_FM) app_set_mode(MODE_FM, false);
  bool ok = fm_scan_start(append);
  if (!ok) { app_set_notice("搜台已在进行中", 1600); return false; }
  s_scanAppend = append;
  app.fmScanActive = true;
  app.fmScanPct = 0;
  app.fmScanFound = 0;
  app.fmScanFreqKhz = FM_MIN_KHZ;
  app_set_notice("全局搜台 75.0→108.0 MHz", 2400);
  return true;
}

void app_fm_scan_stop() {
  fm_scan_stop();
  app.fmScanActive = false;
  app_set_notice("已中止搜台（不保存）", 1800);
}

void app_fm_scan_loop() {
  /* 非阻塞：fm_scan_loop() 每轮只做 TUNE / SETTLE / READ 之一 */
  fm_scan_loop();
  app.fmScanActive  = fm_scan_active();
  app.fmScanPct     = fm_scan_pct();
  app.fmScanFound   = fm_scan_found();
  app.fmScanFreqKhz = fm_scan_freq_khz();
}

void app_state_load() {
  memset(&app, 0, sizeof(app));
  app.mode          = cfg.lastMode;
  app.amBand        = cfg.lastAmBand;
  app.wifiMode      = cfg.wifiMode;
  app.fmFreqKhz     = cfg.fmFreqKhz;
  for (int i = 0; i < 3; i++) app.amFreqKhz[i] = cfg.amFreqKhz[i];
  app.fmStepKhz     = cfg.fmStepKhz;
  for (int i = 0; i < 3; i++) app.amStepKhz[i] = cfg.amStepKhz[i];
  /* ★§8.38：从 NVS 恢复 17 段菜单的选中段 → 写 amRangeLo/Hi、物理波段、
   * 段名。必须在 app.amBand = cfg.lastAmBand 之后、setup() 首次 tef_tune
   * 之前。band_min()/band_max() 从此按该段钳位，标尺量程也跟着变。 */
  am_menu_init();
  {
    uint32_t f0 = app_current_freq_khz();
    if (f0 < app.amRangeLo || f0 > app.amRangeHi)
      app.amFreqKhz[app.amBand] = app.amRangeLo;   /* 旧频率不在该段 → 落到段首 */
  }
  app.volume        = cfg.volume;
  app.muted         = cfg.muted;
  app.netIndex      = station_count ? cfg.netIndex % station_count : 0;
  /* ★§8.33：载入预置表 → 注册搜台完成回调 → 刷新运行时镜像★ */
  fm_presets_init();
  fm_scan_init();
  fm_scan_set_done_cb(on_scan_done);
  app.fmPresetIndex = cfg.fmPresetIndex;   /* 上次选中的 FM 预置，重启保留 */
  app_fm_sync_presets();
  app.signalDbuV    = 42.0f;
  app.stereo        = true;
  rds_ps_write(app.rdsPs, sizeof(app.rdsPs), RDS_PS_WAIT_TEXT);  /* ★§8.50 UTF-8 安全★ */
  snprintf(app.rdsRt, sizeof(app.rdsRt), "— 正在接收 RDS 广播文本 —");
  snprintf(app.clockStr, sizeof(app.clockStr), "--:--");
  snprintf(app.dateStr, sizeof(app.dateStr), "----/--/--");
  snprintf(app.netTitle, sizeof(app.netTitle), "%s", NET_TITLE_PLACEHOLDER);
  snprintf(app.netPs, sizeof(app.netPs), "%s",
           station_count ? station_list[app.netIndex].name : "列表为空");
  snprintf(app.netCodec, sizeof(app.netCodec), "AAC");
  app.netSampleRate = 44100;
  app.netBitrate    = 128000;
  app.netBufferPct  = 78;
  /* ★§8.46 首帧占位：还没采到样时显示空电池 + "--"，不闪 0%★ */
  app.batRaw = 0; app.batVolt = 0.0f; app.batPct = 0; app.batValid = false;
}

void app_state_sync_settings() {
  cfg.lastMode   = app.mode;
  cfg.lastAmBand = app.amBand;
  cfg.wifiMode   = app.wifiMode;
  cfg.fmFreqKhz  = app.fmFreqKhz;
  for (int i = 0; i < 3; i++) cfg.amFreqKhz[i] = app.amFreqKhz[i];
  cfg.fmStepKhz  = app.fmStepKhz;
  for (int i = 0; i < 3; i++) cfg.amStepKhz[i] = app.amStepKhz[i];
  cfg.volume     = app.volume;
  cfg.muted      = app.muted;
  cfg.netIndex   = (uint8_t)app.netIndex;
  cfg.fmPresetIndex = (int8_t)app.fmPresetIndex;
  settings_save();
  s_dirty = false;
}

/* GPIO45 功放 MUTE：极性可用 WEB 命令 muteinv 现场翻转并持久化，
 * 不必为了试极性反复编译。★§8.47 实机已确认本机接法★：
 *   高电平静音 / 低电平工作（默认，AMP_MUTE_ACTIVE=HIGH / RELEASE=LOW）
 * 换板若是「低电平静音 / 高电平工作」，点一次 muteinv 即可。 */
static inline int flip_level(int v) {
  return cfg.muteInvert ? (v == LOW ? HIGH : LOW) : v;
}

void app_amp_mute_pin(bool m) {
  digitalWrite(PIN_AMP_MUTE, m ? flip_level(AMP_MUTE_ACTIVE)
                               : flip_level(AMP_MUTE_RELEASE));
}

void app_flip_mute_polarity() {
  cfg.muteInvert = !cfg.muteInvert;
  settings_save();
  app_amp_mute_pin(app.muted);
  Serial.printf("[AMP] GPIO45 MUTE 极性翻转 -> %s（%s电平静音）\n",
                cfg.muteInvert ? "反转" : "默认",
                cfg.muteInvert ? (AMP_MUTE_ACTIVE == LOW ? "高" : "低")
                               : (AMP_MUTE_ACTIVE == LOW ? "低" : "高"));
}

/* ★ 音量真正落到两条链路，且 ★响度严格对齐★（§8.28）★
 * FM/AM = TEF6686 模拟直出 → AUDIO_Set_Volume(统一目标 dB - 校准衰减)；
 * 网络   = ESP32-audioI2S 解码 → setVolume(v)，幅度因子 v/100。
 * 目标 dB 定义成 20log10(v/100)，正好就是网络侧的等效衰减，
 * 所以同一刻度下两条链路声压一致，切模式不再「网络突然变小」。
 * 两条都无条件写入（网络模式下 TEF 已被软静音，写它无害），
 * 这样切模式时不需要额外补一次，也不会出现「切回 FM 音量回 0 dB」。 */
static void apply_volume() {
  tef_set_volume_db(volume_to_tef_db(app.volume, cfg.fmAttenDb, cfg.volCurve));
  net_audio_set_volume(app.volume);   /* 内部按 cfg.volCurve 换算成 gain */
}

void app_set_mute(bool m) {
  app.muted = m;
  cfg.muted = m;
  app_amp_mute_pin(m);
  net_audio_set_mute(m);
  /* 网络模式下 TEF 模拟直出必须一直静音，避免与 CS4345 在功放前串音 */
  tef_set_soft_mute(m || app.mode == MODE_NET);
  if (!m) apply_volume();   /* 解除静音后重新应用音量，防某些固件 Mute 清掉增益 */
  s_dirty = true;
}

void app_toggle_mute() { app_set_mute(!app.muted); }

void app_set_volume(uint8_t v) {
  if (v > VOLUME_MAX) v = VOLUME_MAX;
  app.volume = v;
  cfg.volume = v;
  apply_volume();
  s_dirty = true;
}

/* ==========================================================================
 * ★§8.45 三模式同时没声音：开机自检 / 随时诊断 / 一键恢复★
 * --------------------------------------------------------------------------
 * 旧版 quietLog 默认开，开机连一行音频状态都不打，静音 / 音量 0 /
 * MUTE 极性 / TEF 未 Active 全是黑盒。这里把整条共用链路一次性照亮，
 * 并提供 audiofix 把「软件掐掉声音」的所有可能一次排空。
 * ========================================================================== */
AudioSnapshot app_audio_snapshot(uint32_t stackFree) {
  AudioSnapshot s;
  memset(&s, 0, sizeof(s));
  s.muted        = app.muted || cfg.muted;
  s.volume       = cfg.volume;
  s.curve        = cfg.volCurve;
  s.muteInvert   = cfg.muteInvert;
  s.gpio45       = digitalRead(PIN_AMP_MUTE);
  s.tefPresent   = tef_present();
  s.tefInitOk    = tef_init_ok();
  s.tefActive    = tef_active();
  s.tefSoftMute  = tef_soft_muted();
  s.netWantPlay  = net_audio_want_play();
  net_audio_mute_state(s.netUserMuted, s.netPrerollMute, s.netOutputMuted);
  s.stationCount = (uint16_t)station_count;
  s.mode         = (uint8_t)app.mode;
  s.stackFree    = stackFree;
  s.gain         = volume_gain(cfg.volume, cfg.volCurve);
  return s;
}

static void audio_print(const char* tag, const AudioSnapshot& s, const AudioFixPlan& p) {
  Serial.printf("[AUD] %s · 栈余量 %luB · 模式 %s · 判定：%s\n", tag,
                (unsigned long)s.stackFree, mode_name(app.mode), audio_boot_verdict(s));
  Serial.printf("[AUD]   静音=%s 音量=%u/100 曲线=%u→gain %u (TEF %+d dB / I2S %u) · "
                "MUTE极性=%s GPIO45=%d\n",
                s.muted ? "★开★" : "关", (unsigned)s.volume, (unsigned)s.curve,
                (unsigned)s.gain,
                (int)volume_to_tef_db(s.volume, cfg.fmAttenDb, s.curve),
                (unsigned)s.gain, s.muteInvert ? "反转" : "默认", (int)s.gpio45);
  Serial.printf("[AUD]   TEF present=%d initOk=%d active=%d softMute=%d · "
                "NET wantPlay=%d userMute=%d preroll=%d outMute=%d 台数=%u\n",
                s.tefPresent, s.tefInitOk, s.tefActive, s.tefSoftMute,
                s.netWantPlay, s.netUserMuted, s.netPrerollMute,
                s.netOutputMuted, (unsigned)s.stationCount);
  if (p.warn[0]) Serial.printf("[AUD]   %s\n", p.warn);
}

void app_audio_boot_check(uint32_t stackFree) {
  AudioSnapshot s = app_audio_snapshot(stackFree);
  AudioFixPlan  p = audio_plan_fix(s);
  /* ★不受 quietLog 约束★：只在开机打印一次，不产生周期性 USB CDC 噪声，
   * 所以不会把之前治好的「咕咚脉冲音」带回来。 */
  audio_print("开机自检", s, p);
  if (p.suspicious)
    Serial.println("[AUD]   → WEB 控制台最上方「三模式没声音」卡片点 audiofix，或串口发 audiofix");
}

String app_audio_fix() {
  AudioSnapshot before = app_audio_snapshot();
  AudioFixPlan  p = audio_plan_fix(before);
  audio_print("修复前", before, p);

  /* 0) ★§8.47：先把功放极性归位到实机确认的「高电平静音 / 低电平工作」。
   * 必须在 app_set_mute(false) 之前改 cfg.muteInvert，否则那一句会按
   * 错误极性把 GPIO45 又写成 HIGH，修完仍然没声。★ */
  if (p.fixGpio45) cfg.muteInvert = DEF_MUTE_INVERT ? true : false;

  /* ① 清网络预滚残留（若解码器没起来，4s 兜底未必跑得到） */
  net_audio_force_unmute();

  /* ② app_set_mute(false) 统一解除：GPIO45 释放 + TEF 软静音 +
   *    audioI2S setMute(false) + 重申两条链路音量，全部一次做完 */
  app_set_mute(false);

  /* ③ 音量 0 会让 gain=0 → TEF -60dB / setVolume(0)，回出厂默认（§8.47 = 10） */
  if (p.restoreVolume) app_set_volume(p.targetVolume);
  else apply_volume();

  /* ④ 网络模式下 TEF 模拟直出必须保持软静音（避免功放前串音） */
  tef_set_soft_mute(p.tefSoftMuteValue);

  /* ⑤ 重新驱动一次输出：FM/AM 重调谐，网络重新发起连接 */
  if (p.retune)
    tef_tune(app.mode, app.amBand, app_current_freq_khz(), app_current_step_khz());
  if (p.reconnectNet) net_audio_play(app.netIndex);

  /* ⑥ 写 NVS，重启后不会再回到「静音 / 音量 0」 */
  settings_save();

  AudioSnapshot after = app_audio_snapshot();
  AudioFixPlan  q = audio_plan_fix(after);
  audio_print("修复后", after, q);

  char rep[320];
  snprintf(rep, sizeof(rep),
           "audiofix 完成 · 静音=%s 音量=%u/100(gain %u) GPIO45=%d(工作应为 LOW/0) TEF软静音=%d · %s。"
           "极性已按实机归位；若三模式仍无声查功放供电 / 3.3V / 扬声器接线。",
           after.muted ? "开" : "关", (unsigned)after.volume, (unsigned)after.gain,
           (int)after.gpio45, after.tefSoftMute, audio_boot_verdict(after));
  Serial.printf("[AUD] %s\n", rep);
  app_set_notice("audiofix 已执行 · 看串口 [AUD]", 3000);
  return String(rep);
}

void app_set_notice(const char* text, uint16_t ms) {
  snprintf(app.notice, sizeof(app.notice), "%s", text);
  app.noticeUntil = millis() + ms;
}

static void apply_tune() {
  tef_tune(app.mode, app.amBand, app_current_freq_khz(), app_current_step_khz());
}

void app_set_freq(uint32_t khz) {
  if (app.mode == MODE_NET) return;
  uint32_t lo = band_min(app.mode, app.amBand);
  uint32_t hi = band_max(app.mode, app.amBand);
  if (khz < lo) khz = lo;
  if (khz > hi) khz = hi;
  if (app.mode == MODE_FM) {
    app.fmFreqKhz = khz;
    /* ★手动调谐 / 切预置都走这里：频率与预置表对得上就高亮该台，
     * 对不上就显示「手动」，屏上 RDS 行不会残留上一台的编号。 */
    app.fmPresetIndex = fm_presets_find(khz);
    app_fm_sync_presets();
  } else app.amFreqKhz[app.amBand] = khz;
  apply_tune();
  s_dirty = true;
}

void app_tune(int dir) {
  if (dir == 0) return;
  if (app.mode == MODE_NET) { app_next_station(dir); return; }
  uint32_t step = app_current_step_khz();
  int64_t f = (int64_t)app_current_freq_khz() + (int64_t)dir * (int64_t)step;
  uint32_t lo = band_min(app.mode, app.amBand);
  uint32_t hi = band_max(app.mode, app.amBand);
  if (f > (int64_t)hi) f = lo;           /* 到顶回到起点 */
  if (f < (int64_t)lo) f = hi;
  app_set_freq((uint32_t)f);
}

void app_set_am_band(AmBand b) {
  if ((uint8_t)b > AM_SW) b = AM_MW;
  app.amBand = b;
  cfg.lastAmBand = b;
  app_set_freq(app.amFreqKhz[b]);          /* 重新调谐到该波段记忆的频率 */
  char n[48];
  snprintf(n, sizeof(n), "%s · %lu kHz", band_name(b),
           (unsigned long)app.amFreqKhz[b]);
  app_set_notice(n, 1600);
  s_dirty = true;
}

/* ★§8.38：选中 AM 频率菜单某一段（长按 A 弹出 → A 旋转 → A 单击确认）★
 * am_menu_apply() 内部会：记下切换前频率 → 写 amMenuIndex / amRangeLo /
 * amRangeHi / amMenuName / app.amBand / cfg.lastAmBand → NVS 落盘 →
 * 返回「落在段内则保留、否则取段下限」的目标频率。
 * 然后 app_set_freq() 用新的 band_min/band_max 钳位并 tef_tune。 */
void app_set_am_menu_band(uint8_t idx) {
  if (app.mode != MODE_AM) app_set_mode(MODE_AM, false);
  uint32_t f = am_menu_apply(idx);
  app_set_freq(f);
  char n[64];
  snprintf(n, sizeof(n), "%s %lu-%lu kHz · %lu kHz",
           app.amMenuName,
           (unsigned long)app.amRangeLo, (unsigned long)app.amRangeHi,
           (unsigned long)f);
  app_set_notice(n, 2000);
}

/* ★ AM 波段循环切换：长波 → 中波 → 短波 → 长波 ★
 * 供设置页与 WEB「band next/prev」共用。§8.37 起屏上 AM 的 A 单击用
 * encoder.cpp 内的「短波→中波→长波」显式顺序表，不再走本函数。
 * FM/NET 下调用会先切到 AM。 */
void app_cycle_am_band(int dir) {
  if (app.mode != MODE_AM) app_set_mode(MODE_AM, false);
  int b = ((int)app.amBand + (dir >= 0 ? 1 : 2)) % 3;
  app_set_am_band((AmBand)b);
}

void app_seek(int dir) {
  /* ★§8.33：旧的 tef_seek() 只是「按步进跳一格 + 弹预留提示」，
   * 现在改为真正的全频段自动搜台（WEB 的 seek 命令与旋钮分享同一入口）。
   * dir 对全频段扫描没有意义（一律 75.0→108.0），保留参数以兼容旧调用。 */
  (void)dir;
  if (app.mode == MODE_NET) { app_next_station(1); return; }
  app_fm_scan_start(false);
}

void app_play_index(int idx) {
  /* ★ 一键清除后 station_count 可能为 0，旧版 idx %= 0 会除零崩溃 ★ */
  if (station_count == 0) {
    net_audio_stop();
    app.netPlaying = false;
    app_set_notice("电台列表为空 · 请在 WEB 导入 CSV", 2600);
    return;
  }
  if (idx < 0) idx = 0;
  idx %= station_count;
  app.netIndex = idx;
  snprintf(app.netPs, sizeof(app.netPs), "%s", station_list[idx].name);
  snprintf(app.netTitle, sizeof(app.netTitle), "%s", NET_TITLE_PLACEHOLDER);
  app.netElapsed = 0;
  app.netBufferPct = 0;
  if (app.mode != MODE_NET) app_set_mode(MODE_NET, false);
  net_audio_play(idx);
  app.netPlaying = true;
  s_dirty = true;
}

void app_next_station(int dir) {
  if (station_count == 0) { app_play_index(0); return; }
  app_play_index((app.netIndex + dir + station_count) % station_count);
}

void app_play_toggle() {
  if (station_count == 0) { app_play_index(0); return; }
  if (app.mode != MODE_NET) { app_play_index(app.netIndex); return; }
  /* ★§8.42：用「用户意图」而不是 app.netPlaying 判断。
   * 退避重连期间 app.netPlaying 被 1s 镜像成 false，旧逻辑会把用户
   * 「想停止」误判成「再播一次」，永远停不下来。 */
  if (net_audio_want_play()) {
    net_audio_stop();
    app.netPlaying = false;
    app_set_notice("已停止播放", 1200);
  } else {
    net_audio_play(app.netIndex);
    app.netPlaying = true;
  }
}

void app_set_mode(RadioMode m, bool userAction) {
  if (m >= MODE_COUNT) return;
  RadioMode prev = app.mode;
  app.mode = m;
  tef_notify_mode(m);

  if (m == MODE_NET) {
    tef_set_soft_mute(true);
    if (station_count) {
      net_audio_play(app.netIndex);
      app.netPlaying = true;
    } else {
      app.netPlaying = false;
      app_set_notice("电台列表为空 · 请在 WEB 导入 CSV", 2600);
    }
    app_set_notice("网络电台 · 保持 WiFi 连接", 1600);
  } else {
    net_audio_stop();
    app.netPlaying = false;
    apply_tune();
    tef_set_soft_mute(app.muted);
    if (userAction && prev != m) app_set_notice(mode_name(m), 1200);
  }
  app_set_mute(app.muted);                 /* GPIO45 与软静音同步 */
  apply_volume();                          /* 切模式后两条链路音量都对齐 */
  wifi_mgr_on_mode_changed(m);             /* FM/AM 下自动降 WiFi 功率（低噪声） */
  cfg.lastMode = m;
  s_dirty = true;
}

void app_cycle_mode() {
  app_set_mode((RadioMode)((app.mode + 1) % MODE_COUNT));
}

static bool eq(const char* a, const char* b) { return strcasecmp(a, b) == 0; }

/* ★§8.38 WEB / 串口也能直接选段：ammenu SW9 / ammenu 16 / ammenu 15 ★
 * 菜单本体在屏上（长按 A），这个命令只是给 WEB 与 PC 验证留的等价入口。 */
static bool cmd_am_menu(const char* val) {
  uint8_t idx = am_menu_find(val);
  if (idx == 0xFF) {
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "失败：未知 AM 段「%s」，可用 LW/AM/160M/80M/SW1..SW9/40M/20M/15M/CB 或 1..17",
             val);
    return false;
  }
  app_set_am_menu_band(idx);
  snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
           "AM 频段列表 → %s %lu-%lu kHz · 当前 %lu kHz · 重启保留",
           app.amMenuName,
           (unsigned long)app.amRangeLo, (unsigned long)app.amRangeHi,
           (unsigned long)app_current_freq_khz());
  return true;
}

bool app_cmd(const char* cmd, const char* val) {
  if (!cmd) return false;
  if (!val) val = "";
  g_last_cmd_report[0] = 0;

  if (eq(cmd, "ammenu")) return cmd_am_menu(val);

  /* ---- ★§8.45 三模式全静音：诊断 / 一键恢复 / 手工试 MUTE 极性 ---- */
  if (eq(cmd, "audiodiag")) {
    AudioSnapshot s = app_audio_snapshot();
    AudioFixPlan  p = audio_plan_fix(s);
    audio_print("手动诊断", s, p);
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "%s · 静音=%s 音量=%u gain=%u GPIO45=%d 极性=%s · TEF active=%d softMute=%d · NET outMute=%d 台数=%u",
             audio_boot_verdict(s), s.muted ? "开" : "关", (unsigned)s.volume,
             (unsigned)s.gain, (int)s.gpio45, s.muteInvert ? "反转" : "默认",
             s.tefActive, s.tefSoftMute, s.netOutputMuted, (unsigned)s.stationCount);
    return true;
  }
  if (eq(cmd, "audiofix")) {
    String r = app_audio_fix();
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report), "%s", r.c_str());
    return true;
  }
  /* ampmute low|high|release：把 GPIO45 直接钉到指定电平，不改 NVS。
   * 用来现场试出功放到底「低电平静音」还是「高电平静音」——
   * 换分区表 / 清 NVS 后 cfg.muteInvert 回默认，是三模式同时无声的
   * 最常见硬件侧原因。确定哪档有声后点 muteinv 让极性重启保留。 */
  if (eq(cmd, "ampmute")) {
    if (eq(val, "release") || eq(val, "auto")) {
      app_amp_mute_pin(app.muted);
      snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
               "GPIO45 已按%s极性恢复到%s态（电平 %d）",
               cfg.muteInvert ? "反转" : "默认", app.muted ? "静音" : "工作",
               (int)digitalRead(PIN_AMP_MUTE));
    } else {
      int lvl;
      if (eq(val, "low") || eq(val, "0"))       lvl = LOW;
      else if (eq(val, "high") || eq(val, "1")) lvl = HIGH;
      else return false;
      digitalWrite(PIN_AMP_MUTE, lvl);
      snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
               "GPIO45 手动钉为 %s(%d) · 保持 2 秒听是否有声；"
               "确定后点 muteinv 写 NVS。注意：切模式/静音会被 app_amp_mute_pin 覆盖",
               lvl == LOW ? "LOW" : "HIGH", lvl);
    }
    Serial.printf("[AUD] %s\n", g_last_cmd_report);
    app_set_notice(g_last_cmd_report, 3200);
    return true;
  }

  if (eq(cmd, "mode")) {
    RadioMode m = eq(val, "fm") ? MODE_FM : (eq(val, "am") ? MODE_AM : (eq(val, "net") || eq(val, "network") ? MODE_NET : MODE_COUNT));
    if (m == MODE_COUNT) return false;
    app_set_mode(m); return true;
  }
  if (eq(cmd, "prev"))  { app.mode == MODE_NET ? app_next_station(-1) : app_tune(-1); return true; }
  if (eq(cmd, "next"))  { app.mode == MODE_NET ? app_next_station(1)  : app_tune(1);  return true; }
  if (eq(cmd, "toggle")){ app_play_toggle(); return true; }
  if (eq(cmd, "vol"))   { int v = atoi(val); if (v < 0) v = 0; app_set_volume((uint8_t)v); return true; }
  if (eq(cmd, "mute_toggle")) { app_toggle_mute(); return true; }
  if (eq(cmd, "mute"))  { app_set_mute(eq(val, "1") || eq(val, "on")); return true; }
  if (eq(cmd, "freq"))  {
    uint32_t f = (uint32_t)strtoul(val, nullptr, 10);
    if (f == 0) return false;
    if (f > 30000 && app.mode == MODE_AM) app_set_mode(MODE_FM, false);
    if (f <= 30000 && app.mode == MODE_FM) app_set_mode(MODE_AM, false);
    app_set_freq(f); return true;
  }
  if (eq(cmd, "seek"))  { app_seek(eq(val, "down") ? -1 : 1); return true; }
  /* ---- ★ §8.33 FM 全局搜台 / 预置台切台（WEB 卡片与旋钮共用） ---- */
  if (eq(cmd, "fmscan")) {
    if (eq(val, "stop")) {
      app_fm_scan_stop();
      snprintf(g_last_cmd_report, sizeof(g_last_cmd_report), "已中止 FM 全局搜台（结果不保存）");
      return true;
    }
    bool append = eq(val, "append");
    bool ok = app_fm_scan_start(append);
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "FM 全局搜台 %s · 75.0→108.0 MHz · 限值 %u dBμV · %s自动保存",
             ok ? "已启动" : "未启动（已在进行中）",
             (unsigned)(fm_scan_threshold_dbuV_x10() / 10),
             append ? "追加" : "覆盖并");
    return ok;
  }
  if (eq(cmd, "fmpreset")) {
    uint16_t n = fm_presets_count();
    const FmPreset* l = fm_presets_list();
    if (n == 0 || !l) { snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
                                 "无 FM 预置 · 请先长按 A 搜台或导入 CSV"); return false; }
    int idx;
    if (eq(val, "next") || eq(val, "1"))      { app_cycle_fm_preset(1);  idx = app.fmPresetIndex; }
    else if (eq(val, "prev") || eq(val, "-1")){ app_cycle_fm_preset(-1); idx = app.fmPresetIndex; }
    else {
      idx = atoi(val) - 1;
      if (idx < 0 || idx >= (int)n) return false;
      app.fmPresetIndex = idx;
      app_set_freq(l[idx].freqKhz);
      app_fm_sync_presets();
      s_dirty = true;
    }
    if (idx < 0 || idx >= (int)n) idx = 0;
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "FM 预置 %d/%u · %lu.%02lu MHz · %s", idx + 1, (unsigned)n,
             (unsigned long)(l[idx].freqKhz / 1000),
             (unsigned long)((l[idx].freqKhz % 1000) / 10), l[idx].name);
    return true;
  }
  if (eq(cmd, "fmthr")) {
    int t = atoi(val);
    bool ok = fm_scan_set_threshold((uint8_t)t);
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "搜台灵敏度限值 %s %d dBμV（10~60，立即生效）",
             ok ? "→" : "无效，保持", (int)(fm_scan_threshold_dbuV_x10() / 10));
    return ok;
  }
  if (eq(cmd, "play"))  { int n = atoi(val); if (n < 1 || n > station_count) return false; app_play_index(n - 1); return true; }
  if (eq(cmd, "band"))  {
    /* next / prev：循环切换 长波↔中波↔短波；lw/mw/sw：直达 */
    if (eq(val, "next") || eq(val, "up") || eq(val, "1")) {
      app_cycle_am_band(1); return true;
    }
    if (eq(val, "prev") || eq(val, "down") || eq(val, "-1")) {
      app_cycle_am_band(-1); return true;
    }
    AmBand b = eq(val, "lw") ? AM_LW : (eq(val, "sw") ? AM_SW : AM_MW);
    if (app.mode != MODE_AM) app_set_mode(MODE_AM, false);
    app_set_am_band(b); return true;
  }
  if (eq(cmd, "boot"))  { delay(50); ESP.restart(); return true; }
  if (eq(cmd, "fmdlag")) {
    /* 强制 FM 出声链路自检：I2C/补丁 → TEF 模拟直出 → GPIO45 → 混音 */
    app_set_mode(MODE_FM, false);
    app_set_mute(false);
    app_set_volume(VOLUME_DEFAULT);
    app_set_freq(101100);
    bool ok = tef_probe(g_last_cmd_report, sizeof(g_last_cmd_report));
    app_set_notice("FM 出声链路自检完成", 2600);
    Serial.printf("[fmdlag] %s\n", g_last_cmd_report);
    return ok;
  }
  if (eq(cmd, "tefdiag")) {
    /* 只读诊断：I2C 地址 / 补丁 / init 表 / ID / 场强 / 静音 */
    String d = tef_diag();
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report), "%s", d.c_str());
    Serial.printf("[tefdiag] %s\n", d.c_str());
    app_set_notice("TEF 诊断已输出到串口", 2200);
    return tef_present();
  }
  if (eq(cmd, "tefreinit")) {
    bool ok = tef_reinit();
    tef_tune(app.mode, app.amBand, app_current_freq_khz(), app_current_step_khz());
    tef_set_soft_mute(app.muted || app.mode == MODE_NET);
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "TEF V102 重新初始化 %s", ok ? "成功" : "有失败项，看串口");
    app_set_notice(g_last_cmd_report, 2600);
    return ok;
  }
  if (eq(cmd, "muteinv")) {
    app_flip_mute_polarity();
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "GPIO45 MUTE 极性已%s，立即生效并保存", cfg.muteInvert ? "反转" : "恢复默认");
    app_set_notice(g_last_cmd_report, 2600);
    return true;
  }
  if (eq(cmd, "bright"))   { settings_set_brightness((uint8_t)atoi(val)); settings_save(); return true; }
  if (eq(cmd, "fmstep"))   { uint16_t v = atoi(val); if (v != 50 && v != 100 && v != 200) return false; app.fmStepKhz = cfg.fmStepKhz = v; app_state_sync_settings(); return true; }
  if (eq(cmd, "amstep"))   { uint16_t v = atoi(val); if (v == 0 || v > 10) return false; app.amStepKhz[app.amBand] = cfg.amStepKhz[app.amBand] = v; app_state_sync_settings(); return true; }
  if (eq(cmd, "enca"))     { cfg.encAReverse = (atoi(val) != 0); encoders_set_reverse(cfg.encAReverse, cfg.encBReverse); settings_save(); return true; }
  if (eq(cmd, "encb"))     { cfg.encBReverse = (atoi(val) != 0); encoders_set_reverse(cfg.encAReverse, cfg.encBReverse); settings_save(); return true; }
  if (eq(cmd, "wifimode")) {
    WifiMode w = eq(val, "keep") ? WIFI_KEEP : (eq(val, "ap") ? WIFI_AP : WIFI_RADIO);
    settings_set_wifi_mode(w); app.wifiMode = w; return true;
  }
  if (eq(cmd, "tz"))       { cfg.tzHours = (int8_t)atoi(val); settings_save(); return true; }
  if (eq(cmd, "web"))      { cfg.webEnabled = !(eq(val, "off") || eq(val, "0")); settings_save(); return true; }
  /* ★§8.50 RDS 行占位显示开关：1=完整显示（默认）/ 0=右段留空（回到 §8.36）★ */
  if (eq(cmd, "rdswait"))  {
    cfg.rdsWaitShow = !(eq(val, "off") || eq(val, "0"));
    settings_save();
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "RDS 占位%s，写 NVS", cfg.rdsWaitShow ? "完整显示" : "留空");
    app_set_notice(g_last_cmd_report, 2000);
    return true;
  }
  /* ---- ★ 抗干扰三命令（立即生效 + 持久化，不用重新编译） ---- */
  if (eq(cmd, "wifiln")) {
    wifi_mgr_set_low_noise(!(eq(val, "off") || eq(val, "0")));
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "WiFi 低噪声已%s，写 NVS", cfg.wifiLowNoise ? "开启" : "关闭");
    app_set_notice(g_last_cmd_report, 2400);
    return true;
  }
  if (eq(cmd, "wifitx")) {
    int l = atoi(val);
    if (l < 0 || l > 3) return false;
    wifi_mgr_set_tx_level((uint8_t)l);
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "WiFi TX 功率档 %d (生效 %s)，已保存", l, wifi_mgr_tx_level_name());
    app_set_notice(g_last_cmd_report, 2400);
    return true;
  }
  /* ★ 连接稳定性（§8.31）：手动触发一次显式重连，供 WEB 诊断卡片按钮使用。
   * 正常掉线由底层自动重连接回，不需要人工点；这里只是排查工具，
   * 会重置退避并把下一次应用层兜底推后 25s，不会造成重连风暴。 */
  if (eq(cmd, "wifiretry")) {
    bool ok = wifi_mgr_force_reconnect();
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "WiFi %s（底层自动重连 + 25s 看门狗兜底，退避已重置）",
             ok ? "已触发一次显式重连" : "当前未开启 WiFi 或未配网，未重连");
    app_set_notice(g_last_cmd_report, 2400);
    return ok;
  }
  if (eq(cmd, "quiet")) {
    cfg.quietLog = !(eq(val, "off") || eq(val, "0"));
    settings_save();
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "运行期串口日志已%s", cfg.quietLog ? "静默" : "恢复打印");
    app_set_notice(g_last_cmd_report, 2400);
    Serial.printf("[LOG] %s\n", g_last_cmd_report);
    return true;
  }
  if (eq(cmd, "volget")) {
    char lab[16]; volume_label(cfg.volume, lab, sizeof(lab));
    uint8_t g = volume_gain(cfg.volume, cfg.volCurve);
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "音量 %s (%u/100) · 曲线 %s → 等效增益 %u/100 · 目标 %+d dB · TEF %+d dB (FM衰减 %u dB) · audioI2S %u/100 · %s",
             lab, (unsigned)cfg.volume, volume_curve_name(cfg.volCurve), (unsigned)g,
             (int)volume_to_db(cfg.volume, cfg.volCurve),
             (int)volume_to_tef_db(cfg.volume, cfg.fmAttenDb, cfg.volCurve),
             (unsigned)cfg.fmAttenDb, (unsigned)g,
             cfg.muted ? "已静音（功放 MUTE 生效）" : "未静音");
    return true;
  }
  /* ★§8.41 音量曲线：现场切换，不用重编译★
   * 0=线性（§8.28 旧行为，低段要开到 30 才有声）
   * 1=听感（默认，10% 就达到旧 30% 的响度）
   * 2=增强（给增益偏低的功放）
   * 只改「屏显刻度 → 等效幅度」的映射，NVS 里的音量值不动，
   * 两条链路仍由同一个 gain 驱动，切模式不会重新出现响度差。 */
  if (eq(cmd, "volcurve")) {
    int c = atoi(val);
    if (c < 0) c = 0;
    if (c > VOL_CURVE_MAX) c = VOL_CURVE_MAX;
    cfg.volCurve = (uint8_t)c;
    apply_volume();               /* 立即生效，不用重启 */
    settings_save();              /* 写 NVS，重启保留 */
    uint8_t g = volume_gain(cfg.volume, cfg.volCurve);
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "音量曲线 → %s · 当前 %u/100 等效增益 %u/100 · 目标 %+d dB（重启保留）",
             volume_curve_name(cfg.volCurve), (unsigned)cfg.volume, (unsigned)g,
             (int)volume_to_db(cfg.volume, cfg.volCurve));
    app_set_notice(g_last_cmd_report, 2400);
    Serial.printf("[VOL] %s\n", g_last_cmd_report);
    return true;
  }
  /* ★ FM/AM 链路响度校准（§8.28）★
   * 网络侧解码器只能衰减、不能放大，所以「让网络变响」软件做不到；
   * 若实机仍觉得 FM/AM 偏响（TEF 模拟输出电平高于 CS4345），用这个命令
   * 把 FM/AM 再降几 dB 来对齐。0..12 dB，写 NVS，重启保留。 */
  if (eq(cmd, "voltrim")) {
    int a = atoi(val);
    if (a < 0) a = 0;
    if (a > FM_ATTEN_MAX) a = FM_ATTEN_MAX;
    cfg.fmAttenDb = (uint8_t)a;
    apply_volume();
    settings_save();
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "FM/AM 链路衰减 %u dB · TEF %+d dB · 网络 %u/100（重启保留）",
             (unsigned)cfg.fmAttenDb,
             (int)volume_to_tef_db(cfg.volume, cfg.fmAttenDb, cfg.volCurve),
             (unsigned)volume_gain(cfg.volume, cfg.volCurve));
    app_set_notice(g_last_cmd_report, 2400);
    return true;
  }
  /* ---- ★§8.47 出厂默认：一键恢复 / 回显 ----
   * 用户实机指定的四项：GPIO45 工作 = LOW、A/B 旋钮均反向、
   * 亮度 25%、音量 10%。defreset 立即应用到硬件并写 NVS；
   * 之后仍可用 muteinv / enca / encb / bright / vol 单独改，互不干扰。 */
  if (eq(cmd, "defreset")) {
    cfg.muteInvert  = DEF_MUTE_INVERT ? true : false;
    cfg.encAReverse = DEF_ENC_A_REVERSE ? true : false;
    cfg.encBReverse = DEF_ENC_B_REVERSE ? true : false;
    cfg.brightness  = DEF_BRIGHTNESS;
    app_amp_mute_pin(app.muted);            /* GPIO45 立即回到 LOW 工作态 */
    encoders_set_reverse(cfg.encAReverse, cfg.encBReverse);
    display_set_brightness(cfg.brightness);
    app_set_volume(VOLUME_DEFAULT);          /* 同步 app 镜像 + 两条链路 */
    settings_save();
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "出厂默认已恢复：GPIO45 工作=%s · A=%s B=%s · 亮度 %u%% · 音量 %u%% · 已写 NVS",
             AMP_MUTE_RELEASE == LOW ? "LOW" : "HIGH",
             enc_dir_name(cfg.encAReverse), enc_dir_name(cfg.encBReverse),
             (unsigned)cfg.brightness, (unsigned)cfg.volume);
    Serial.printf("[SET] %s\n", g_last_cmd_report);
    app_set_notice(g_last_cmd_report, 3000);
    return true;
  }
  if (eq(cmd, "defget")) {
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "出厂默认：GPIO45=%s(静音=%s) · A=%s B=%s · 亮%u%% 音%u%% | "
             "当前：静音=%s 极性=%s GPIO45=%d · A=%s B=%s · 亮%u%% 音%u%% · v%u",
             AMP_MUTE_RELEASE == LOW ? "LOW" : "HIGH",
             AMP_MUTE_ACTIVE == HIGH ? "HIGH" : "LOW",
             enc_dir_name(DEF_ENC_A_REVERSE ? true : false),
             enc_dir_name(DEF_ENC_B_REVERSE ? true : false),
             (unsigned)DEF_BRIGHTNESS, (unsigned)VOLUME_DEFAULT,
             app.muted ? "开" : "关", cfg.muteInvert ? "反转" : "默认",
             (int)digitalRead(PIN_AMP_MUTE),
             enc_dir_name(cfg.encAReverse), enc_dir_name(cfg.encBReverse),
             (unsigned)cfg.brightness, (unsigned)cfg.volume, (unsigned)CFG_DEFAULT_VER);
    Serial.printf("[SET] %s\n", g_last_cmd_report);
    return true;
  }
  /* ---- ★§8.53 WEB 后台息屏功能：设档位 / 立即息屏 / 唤醒 / 读回 ---- */
  if (eq(cmd, "scrtim")) {
    /* 只接受档位表内的秒数（0 / 15 / 30 / 60 / 120 / 300），
     * 不给「任意秒数」是为了设置页旋钮循环与 WEB 按钮永远对得上。 */
    int v = atoi(val);
    if (v < 0 || !screen_off_is_valid((uint16_t)v)) return false;
    screen_sleep_set_seconds((uint16_t)v);   /* 归一写 cfg + 唤醒 / 重新计时 */
    settings_save();                          /* NVS 键 scrtim */
    char lb[24];
    screen_off_label(cfg.screenOffSec, lb, sizeof(lb));
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "息屏时间=%s（%u 秒）· 已写 NVS · 已重新计时",
             lb, (unsigned)cfg.screenOffSec);
    app_set_notice(g_last_cmd_report, 1800);
    return true;
  }
  if (eq(cmd, "screenoff")) {
    screen_sleep_force_off();                 /* 立即关背光，不改档位 */
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "已立即息屏 · 任意按键/旋钮或 screenwake 唤醒");
    return true;
  }
  if (eq(cmd, "screenwake")) {
    screen_sleep_wake();                      /* 恢复 cfg.brightness */
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "已唤醒 · 亮度 %u%% · 空闲计时重新开始", (unsigned)cfg.brightness);
    return true;
  }
  if (eq(cmd, "scrget")) {
    char lb[24];
    screen_off_label(cfg.screenOffSec, lb, sizeof(lb));
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "息屏：%s（%u 秒）· 状态 %s · 空闲 %lu ms · 剩余 %lu ms · 亮度 %u%%",
             lb, (unsigned)cfg.screenOffSec, screen_sleep_state_name(),
             (unsigned long)screen_sleep_idle_ms(),
             (unsigned long)screen_sleep_remaining_ms(),
             (unsigned)cfg.brightness);
    Serial.printf("[SCR] %s\n", g_last_cmd_report);
    return true;
  }

  /* ---- ★§8.46 电池分压 / 校准：现场改、立即生效、写 NVS ----
   * 用户给的 g_state.batDiv / batCal 在本工程就是 cfg.batDiv / cfg.batCal。
   * 分压比与校准只影响电量显示，绝不碰音量 / 静音 / TEF / I2S。 */
  if (eq(cmd, "batdiv")) {
    cfg.batDiv = bat_clamp_div((float)atof(val));
    settings_save();
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "电池分压比 → %.2f（范围 %.2f~%.2f）· 已写 NVS · 下个 1s 采样生效",
             (double)cfg.batDiv, (double)BAT_DIV_MIN, (double)BAT_DIV_MAX);
    app_set_notice(g_last_cmd_report, 2600);
    return true;
  }
  if (eq(cmd, "batcal")) {
    cfg.batCal = bat_clamp_cal((float)atof(val));
    settings_save();
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "ADC 校准系数 → %.3f（范围 %.2f~%.2f）· 已写 NVS · 下个 1s 采样生效",
             (double)cfg.batCal, (double)BAT_CAL_MIN, (double)BAT_CAL_MAX);
    app_set_notice(g_last_cmd_report, 2600);
    return true;
  }
  if (eq(cmd, "batget")) {
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "电池 %s · raw %u/4095 · %.2f V · %u%% · 档位 %s · 分压 %.2f 校准 %.3f · %s",
             app.batValid ? "有效" : "未接/浮空（显示 --）", (unsigned)app.batRaw,
             (double)app.batVolt, (unsigned)app.batPct,
             bat_level_name(bat_level(app.batPct, app.batValid)),
             (double)cfg.batDiv, (double)cfg.batCal,
             app.batValid ? "GPIO3 ADC1_CH2 8 次平均" : "检查外部分压与 BAT_VALID_*_V");
    Serial.printf("[BAT] %s\n", g_last_cmd_report);
    return true;
  }
  /* ---- ★§8.42 网络电台稳定性：诊断 / 立即重连 / 自动重连开关 ---- */
  if (eq(cmd, "netretry")) {
    if (station_count == 0) {
      snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
               "电台列表为空 · 请先在 WEB 导入 CSV");
      return false;
    }
    net_audio_retry_now();                 /* 清零退避、延迟一拍立即重连 */
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "已立即重连第 %d 台 · 退避清零", app.netIndex + 1);
    app_set_notice(g_last_cmd_report, 2200);
    return true;
  }
  if (eq(cmd, "netrec")) {
    bool on = !(eq(val, "0") || eq(val, "off"));
    net_audio_set_auto_rec(on);
    settings_save();                       /* 写 NVS，重启保留 */
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "网络流断流自动重连 → %s（重启保留）", on ? "开" : "关");
    app_set_notice(g_last_cmd_report, 2400);
    return true;
  }
  if (eq(cmd, "netdiag")) {
    const NetStabilityDiag& d = net_audio_stability_diag();
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "状态 %s · 连接 %lu 次（自动 %lu）· 卡死 %lu / eof %lu · "
             "WiFi 暂停 %lu 恢复 %lu · 连续播放 %lu s · 连续失败 %u · "
             "退避 %lu ms · 最近 %s",
             d.state, (unsigned long)d.connects, (unsigned long)d.autoRetries,
             (unsigned long)d.stalls, (unsigned long)d.eof,
             (unsigned long)d.wifiPauses, (unsigned long)d.wifiResumes,
             (unsigned long)(d.playMs / 1000UL), (unsigned)d.failStreak,
             (unsigned long)d.backoffMs, d.lastReason);
    Serial.printf("[NET] %s\n", g_last_cmd_report);
    return true;
  }
  return false;
}

void app_tick_1s() {
  /* 1) 本地时钟 */
  struct tm ti;
  if (getLocalTime(&ti, 0)) {
    snprintf(app.clockStr, sizeof(app.clockStr), "%02d:%02d", ti.tm_hour, ti.tm_min);
    snprintf(app.dateStr, sizeof(app.dateStr), "%04d/%02d/%02d",
             ti.tm_year + 1900, ti.tm_mon + 1, ti.tm_mday);
    app.timeSynced = true;
  }
  /* 2) WiFi 状态 */
  app.wifiOn        = wifi_mgr_is_on();
  app.wifiConnected = wifi_mgr_is_connected();
  app.wifiRssi      = wifi_mgr_rssi();
  String ip = wifi_mgr_ip();
  snprintf(app.ipStr, sizeof(app.ipStr), "%s", ip.c_str());
  /* 3) TEF6686 状态（FM / AM） */
  if (app.mode != MODE_NET) {
    tef_read_status(app.signalDbuV, app.stereo,
                    app.rdsPs, sizeof(app.rdsPs), app.rdsRt, sizeof(app.rdsRt));
  }
  /* 4) 网络流缓冲 / 码率 / 计时 */
  if (app.mode == MODE_NET) {
    net_audio_read_stats(app.netBufferPct, app.netBitrate, app.netSampleRate,
                         app.netElapsed, app.netDuration,
                         app.netCodec, sizeof(app.netCodec));
    app.netPlaying = net_audio_running();
  }
  /* 4.5) §8.33 预置表 / 搜台镜像：WEB 删除/改名/导入后即使没切台也同步 */
  app_fm_sync_presets();
  /* 5) 提示自动消失 */
  if (app.notice[0] && millis() > app.noticeUntil) app.notice[0] = 0;
  /* 6) ★§8.46 电池采样：每 1s 一次，8 次 ADC 平均，无效读数不误报★ */
  {
    uint16_t r; float v; uint8_t p;
    bool ok = battery_read(r, v, p);
    app.batRaw = r; app.batVolt = v; app.batPct = p; app.batValid = ok;
  }
  /* 7) 设置延迟落盘（避免旋转时反复写 NVS） */
  if (s_dirty && millis() - s_lastSave > 10000UL) {
    app_state_sync_settings();
    s_lastSave = millis();
  }
}
