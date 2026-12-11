#pragma once
/* ===========================================================================
 * TriRadio-S3 · FM 全频段自动搜台（§8.33）
 *
 * 非阻塞状态机：主循环每轮调 fm_scan_loop()，每次只做一个动作
 * （TUNE → SETTLE → READ），SETtle 期间直接返回，LVGL / WEB / 解码都不被卡住。
 * ★§8.39：75.0→108.0 MHz（331 点）★ 按 100 kHz 逐点调谐，读 Get_Quality_Data 的场强，
 * 用「局部峰值 + 最小台间距」判定有效电台，结束后一次性自动保存。
 * =========================================================================== */
#include "config.h"
#include <stddef.h>

typedef void (*FmScanDoneCb)(uint16_t found, uint16_t total, const char* report);

void     fm_scan_init();                     /* 注册完成回调由 app 层做 */
void     fm_scan_set_done_cb(FmScanDoneCb cb);
bool     fm_scan_start(bool append);         /* append=false 覆盖；true 追加 */
void     fm_scan_stop();                     /* 中止，不提交结果 */
void     fm_scan_loop();                     /* 主循环每轮调用 */
bool     fm_scan_active();
uint8_t  fm_scan_pct();                      /* 0..100 */
uint16_t fm_scan_found();                    /* 本次命中台数 */
/* ★§8.34 屏上标尺实时点亮：本次已命中的频点数组（长度 = fm_scan_found()），
 * 仅在 fm_scan_active() 期间有效；搜完由 fm_presets 接管正式标记。 */
const uint32_t* fm_scan_found_freqs();
uint32_t fm_scan_freq_khz();                 /* 当前采样频点 */
uint32_t fm_scan_threshold_dbuV_x10();       /* 限值 ×10，WEB 显示用 */
bool     fm_scan_set_threshold(uint8_t dbuv);/* 运行时可调 10..60 dBμV */
