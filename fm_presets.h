#pragma once
/* ===========================================================================
 * TriRadio-S3 · FM 预置台表（§8.33）
 *
 * 「全频段自动搜台 → 自动保存」的落点，也是后台 WEB 可编辑台名 / 导入导出
 * CSV 的数据源。与网络电台节目表（stations.cpp）完全独立：
 *   网络台 = name,url，30 KiB 文件 + 文件系统校验；
 *   FM 台  = freq,name，最多 64 台，整份规范 CSV 存进 NVS 单条字符串
 *            （64 台约 2.7 KB，远小于 NVS 单值上限），读回即用。
 *
 * CSV 格式（导出自带表头，CRLF）：
 *   freq,name\r\n
 *   101.10,中央 音乐之声\r\n
 *   98.00,"交通, 音乐台"\r\n
 *   freq 用 MHz 十进制；导入也兼容 kHz 整数（101100）。
 *   支持表头、# 注释行、空行、标准双引号与 "" 转义、单列（只有频率）。
 *
 * ★ 自动保存不丢名字 ★：commit_scan() 覆盖列表时，若同一频率已有用户
 * 在 WEB 编辑过的台名，沿用旧名；新频点才生成「FM 101.10」默认名。
 *
 * 存储层可注入（fm_presets_set_store）：PC 功能测试用内存实现验证
 * 「导入 → 模拟重启 → 列表不丢」，真机走默认的 Preferences 实现。
 * =========================================================================== */
#include "config.h"
#include <stddef.h>
#include "Arduino.h"

struct FmPreset {
  uint32_t freqKhz;                       /* ★§8.39：75000..108000★ */
  char     name[FM_PRESET_NAME_MAX + 1];  /* UTF-8，'\0' 结尾 */
};

/* 存储注入：save 返回是否落盘成功；load 返回 false 表示「无历史记录」 */
struct FmPresetStore {
  bool (*save)(const char* csv, void* ctx);
  bool (*load)(char* out, size_t cap, void* ctx);
  void* ctx;
  const char* name;
};

extern const FmPreset* fm_preset_list;
extern uint16_t        fm_preset_count;

void     fm_presets_init();
void     fm_presets_set_store(const FmPresetStore* s);   /* 仅 PC 测试注入 */
uint16_t fm_presets_count();
const FmPreset* fm_presets_list();
int      fm_presets_find(uint32_t freqKhz);              /* -1 = 未找到 */

String   fm_presets_export_csv();                       /* 含表头，CRLF */
size_t   fm_presets_csv_bytes();
bool     fm_presets_import_csv(const char* csv, size_t len,
                               char* report, size_t rlen);
bool     fm_presets_add(uint32_t freqKhz, const char* name,
                        char* report, size_t rlen);
bool     fm_presets_rename(uint16_t idx1, const char* name,
                           char* report, size_t rlen);
bool     fm_presets_set_freq(uint16_t idx1, uint32_t freqKhz,
                             char* report, size_t rlen);
bool     fm_presets_remove(uint16_t idx1, char* report, size_t rlen);
bool     fm_presets_clear(char* report, size_t rlen);

/* 搜台结束时提交结果：append=false 覆盖（保留同频旧名），true 追加新频点 */
bool     fm_presets_commit_scan(const uint32_t* freqs, uint16_t n, bool append,
                                char* report, size_t rlen);

bool        fm_presets_last_saved();
bool        fm_presets_last_verified();
const char* fm_presets_storage_name();
