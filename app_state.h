#pragma once
#include "config.h"
#include "rds_ps.h"      /* ★§8.50 RDS PS 缓冲与占位纯逻辑★ */
#include "audio_diag.h"   /* ★§8.45 音频全链路快照 / 修复计划（纯逻辑）★ */
#include "battery.h"      /* ★§8.46 电池档位纯逻辑（BatLevel）★ */

/* 全局运行状态（非持久化部分 + 设置镜像） */
struct AppState {
  RadioMode mode;
  AmBand    amBand;
  WifiMode  wifiMode;

  uint32_t  fmFreqKhz;          /* ★§8.39：75.0~108.0 MHz，单位 kHz★ */
  uint32_t  amFreqKhz[3];       /* LW / MW / SW 各自记忆       */
  uint16_t  fmStepKhz;
  uint16_t  amStepKhz[3];

  uint8_t   volume;
  bool      muted;

  int       netIndex;
  bool      netPlaying;
  char      netTitle[64];       /* ICY / HLS 滚动标题 */
  char      netPs[96];        /* 台名；CSV 导入的长中文台名约可放 30 个汉字 */
  uint8_t   netBufferPct;
  uint32_t  netBitrate;         /* bps  */
  uint32_t  netSampleRate;      /* Hz   */
  uint32_t  netElapsed;         /* s    */
  uint32_t  netDuration;        /* s, 直播流为 0 */
  char      netCodec[12];

  float     signalDbuV;
  bool      stereo;
  char      rdsPs[RDS_PS_BUF];   /* ★§8.50 16→32：装得下 6 汉字占位★ */
  char      rdsRt[80];

  /* ★§8.38 AM 频率菜单（17 段）★
   * amRangeLo / amRangeHi 同时被 band_min() / band_max() 读取，用于 AM
   * 调谐钳位与标尺量程；amMenuName 是纯 ASCII 短名（LW / 160M / SW9 / CB）。 */
  uint8_t   amMenuIndex;        /* 当前段 0..16 */
  uint32_t  amRangeLo;          /* 当前段下限 kHz */
  uint32_t  amRangeHi;          /* 当前段上限 kHz */
  char      amMenuName[AM_MENU_NAME_MAX];

  /* ★ §8.33 FM 自动搜台 / 预置台（均为运行时镜像，由 app_state 刷新）★ */
  int16_t   fmPresetIndex;      /* 当前预置下标，-1 = 无预置 / 手动调谐 */
  uint16_t  fmPresetCount;      /* 已保存台数 */
  uint32_t  fmPresetFreqKhz;    /* 当前预置频率（0 = 无） */
  char      fmPresetName[FM_PRESET_LABEL_MAX];
  bool      fmScanActive;       /* 全频段搜索进行中 */
  uint8_t   fmScanPct;          /* 0..100 进度 */
  uint16_t  fmScanFound;        /* 本次已命中台数 */
  uint32_t  fmScanFreqKhz;      /* 当前正在采样的频点 */

  char      clockStr[8];        /* HH:MM   */
  char      dateStr[12];
  bool      timeSynced;
  bool      wifiOn;
  bool      wifiConnected;
  int       wifiRssi;
  char      ipStr[16];
  /* ★§8.46 状态栏电量（1s 采样镜像，UI / WEB 都只读这里）★ */
  uint16_t  batRaw;             /* 8 次平均后的 ADC 原始值 0..4095 */
  float     batVolt;            /* 换算后的电池端电压 V */
  uint8_t   batPct;             /* 0..100，无效时 0 */
  bool      batValid;           /* false = 未接分压 / 浮空 / 越界，屏上显示 "--" */
  char      notice[64];
  uint32_t  noticeUntil;
};

extern AppState app;
extern char g_last_cmd_report[256];      /* fmdlag 1 等命令的返回报告，WEB 会读取 */

/* ★§8.38：AM 模式优先用「当前菜单段」的范围，让 17 段各自的调谐、标尺、
 * 旋钮回绕都落在段内；菜单未初始化时回退到旧的三大物理波段常量。
 * FM / NET 分支一字未改。 */
static inline uint32_t band_min(RadioMode m, AmBand b) {
  if (m == MODE_FM) return FM_MIN_KHZ;
  if (m == MODE_NET) return 0;
  if (app.amRangeHi > app.amRangeLo) return app.amRangeLo;
  return b == AM_LW ? LW_MIN_KHZ : (b == AM_MW ? MW_MIN_KHZ : SW_MIN_KHZ);
}
static inline uint32_t band_max(RadioMode m, AmBand b) {
  if (m == MODE_FM) return FM_MAX_KHZ;
  if (m == MODE_NET) return 0;
  if (app.amRangeHi > app.amRangeLo) return app.amRangeHi;
  return b == AM_LW ? LW_MAX_KHZ : (b == AM_MW ? MW_MAX_KHZ : SW_MAX_KHZ);
}

void app_state_load();                    /* 从 Settings 恢复 */
void app_state_sync_settings();           /* 运行时改动写回 Settings 并保存 */
void app_set_mode(RadioMode m, bool userAction = true);
void app_cycle_mode();
void app_tune(int dir);                   /* dir = ±1 个步进 */
void app_set_freq(uint32_t khz);
void app_set_am_band(AmBand b);
void app_cycle_am_band(int dir);          /* ±1：长波/中波/短波循环切换 */
void app_set_am_menu_band(uint8_t idx);   /* ★§8.38：选中菜单段并调谐、落盘★ */
void app_seek(int dir);
/* ---- ★ §8.33 FM 预置台 / 全频段自动搜台 ---- */
void app_cycle_fm_preset(int dir);         /* §8.37：FM 页 A 单击循环切换已保存频率 */
bool app_fm_scan_start(bool append);       /* §8.37：仅 FM 页 A 长按 / WEB 启动全局搜台 */
void app_fm_scan_stop();                   /* 中止搜索 */
void app_fm_scan_loop();                   /* 非阻塞状态机，主循环每轮调用 */
void app_fm_sync_presets();                /* 预置表变化后刷新运行时镜像 */
void app_set_volume(uint8_t v);
void app_set_mute(bool m);
void app_toggle_mute();
void app_amp_mute_pin(bool m);          /* 按（可翻转的）极性驱动 GPIO45 */
void app_flip_mute_polarity();          /* muteinv：现场翻转并立即生效 */
void app_play_toggle();
void app_play_index(int idx);
void app_next_station(int dir);
void app_set_notice(const char* text, uint16_t ms = 1800);
bool app_cmd(const char* cmd, const char* val);   /* WEB / 串口统一命令入口 */
/* ---- ★§8.45 三模式全静音排查：可观测 + 一键恢复 ----
 * stackFree 由 .ino 的 BOOT_STACK_FREE() 传入；传 0xFFFF = 未知（不判启动）。 */
AudioSnapshot app_audio_snapshot(uint32_t stackFree = 0xFFFFu);
void app_audio_boot_check(uint32_t stackFree);   /* 开机一次性打印，不受 quietLog 约束 */
String app_audio_fix();                          /* audiofix：执行修复并返回报告 */
void app_tick_1s();                       /* 时钟、信号、网络缓冲刷新 */
uint32_t app_current_freq_khz();
uint16_t app_current_step_khz();
