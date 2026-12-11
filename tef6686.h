#pragma once
/* ===========================================================================
 * TEF6686 V102 (F8602 / Lithio) · I2C 驱动  ★重写版★
 *
 * 【为什么重写】
 * 上一版是我按「通用约定」猜的帧格式：0x00 + 8bit cmd + 4×16bit 参数，
 * 且 tef_init() 只发了一条 SET_MODE。但 TEF6686 V102 (Lithio) 上电后
 * 必须由 MCU 通过 I2C 下载固件补丁 (PatchBytes + LutBytes) 并执行一整张
 * 初始化命令表，否则芯片停在 Boot 状态：不解调、模拟输出恒静音、
 * Get_Quality 读回 0 —— 这正是「FM/AM 没声音 / 信号强度显示 0 dBμV」的根因。
 *
 * 【真实协议】（来自 NXP TEF668X UserManual + makserge/tef6686_radio）
 *   7-bit I2C 地址 0x64
 *   写 : [module][cmd][index=1][p1_hi][p1_lo][p2_hi][p2_lo]...
 *        module: FM=0x20  AM=0x21  AUDIO=0x30  APPL=0x40
 *   读 : 先写 [module][cmd][1]，再 requestFrom(0x64, N) 读 N 字节
 *   补丁: 每块以 0x1B 开头，后面最多 24 字节（必须 2 字节对齐切分）
 *
 *   常用命令：
 *     APPL(0x40) cmd 0x01 Set_OperationMode(0=上电 / 1=待机)
 *     APPL(0x40) cmd 0x04 Set_ReferenceClock(0x008C, 0xA000, 0)
 *                → 0x008CA000 = 9,216,000 Hz = 9.216 MHz（本机晶振）
 *     APPL(0x40) cmd 0x05 Activate(1)
 *     APPL(0x40) cmd 0x80 Get_Operation_Status → 2 字节（探测用）
 *     APPL(0x40) cmd 0x82 Get_Identification   → 6 字节
 *     FM(0x20)/AM(0x21) cmd 0x01 Tune_To(mode=1, freq)
 *                FM freq 单位 10 kHz（101.30 MHz → 10130）
 *                AM freq 单位  1 kHz（990 kHz → 990）
 *     FM/AM cmd 0x81 Get_Quality_Data → 4 字节 [status][level]
 *                level 为 int16 / 10 = dBμV
 *     FM  cmd 0x85 Get_Signal_Status → 2 字节，bit15 = stereo
 *     AUDIO(0x30) cmd 0x0B Set_Mute(0=解除 / 1=静音)
 *     AUDIO(0x30) cmd 0x0A Set_Volume(0 = 0 dB)
 *
 * 【参考】
 *   https://github.com/RTVDXRO/TEF6686-AM_FM_RDS-Radio （V102 手册/固件）
 *   https://github.com/makserge/tef6686_radio          （Lithio V102 p2.09）
 *   补丁数据见 tef6686_patch_v102.h，初始化表见 tef6686_init_v102.h
 * =========================================================================== */
#include "config.h"
#include <stddef.h>

/* 无硬件演示模式：1 = 跳过全部 I2C，场强/RDS 由固件模拟，方便先验证 UI/WEB。
 * 真机必须保持 0。 */
#define TEF_SIMULATE  0

/* I2C 时钟：以 config.h 的 TEF_I2C_HZ 为准（默认 100 kHz，最稳）。
 * TEF668X 支持 400 kHz；确认上拉可靠后可把 config.h 里改成 400000 提速。 */
#ifndef TEF_I2C_HZ
#define TEF_I2C_HZ  100000
#endif

void tef_init();                       /* 完整初始化：探测→补丁→init 表→上电→调谐 */
bool tef_reinit();                     /* 现场重新初始化（WEB 命令 tefreinit） */
void tef_notify_mode(RadioMode m);     /* UI 切模式时同步 FM/AM 模块 */
void tef_tune(RadioMode mode, AmBand band, uint32_t freqKhz, uint16_t stepKhz);
void tef_set_band(RadioMode mode, AmBand band);
void tef_set_soft_mute(bool on);       /* AUDIO_Set_Mute，FM/AM 模拟输出软静音 */
void tef_set_volume_db(int8_t db);     /* ★ AUDIO_Set_Volume，FM/AM 真实音量 */
/* ★ §8.33 全频段搜台用：只读场强（4 字节 Get_Quality_Data），
 * 不碰 RDS / 立体声，供 fm_scan.cpp 每 100 kHz 采样一次。
 * 返回 false = I2C 读失败，该频点按无效处理。 */
bool tef_read_quality(float& dbuv);
void tef_read_status(float& dbuv, bool& stereo,
                     char* ps, size_t psLen, char* rt, size_t rtLen);
bool tef_probe(char* out, size_t outLen);      /* fmdlag 1 出声链路自检报告 */
String tef_diag();                              /* tefdiag：I2C 扫描 + 状态详情 */
bool tef_present();
uint8_t tef_i2c_addr();                         /* 最终生效的 7-bit 地址 */
bool tef_init_ok();                             /* init 表是否全部执行成功 */
/* ★§8.45：只读运行时状态，供开机音频自检 / audiodiag 判读★ */
bool tef_soft_muted();                          /* AUDIO_Set_Mute 当前值 */
bool tef_active();                              /* 补丁后复检是否进入 Active */
