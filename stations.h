#pragma once
/* ===========================================================================
 * TriRadio-S3 · 网络电台节目表（运行时可编辑 + 掉电持久化）
 *
 * 与 e2002/yoradio 的 playlist.csv 同格式：
 *   name,url\r\n
 *   支持标准 CSV 双引号（字段含逗号 / 引号 / 换行时用 "" 转义）
 *   支持表头 name,url（自动跳过）、# 注释行、空行
 *   只有一列时视为 URL，台名自动填「电台 N」
 *
 * 容量口径：★ 只按 CSV 字节数限制 30 KiB（30720 B），不限制台数 ★
 * 台数由 30K 文件自然决定，运行时动态分配，没有 8/32/64 台之类的硬上限。
 *
 * ★ 持久化介质（v13 起）★
 *   主存 = 文件系统（自动探测 LittleFS / FFat），整份 CSV 写成一个文件，
 *   带魔数头 + FNV-1a 校验，原子替换 + 写后回读校验 → 导入后重启不丢。
 *   旧版把 32K 分成 16×2K 写进 NVS，而 ESP32 默认 nvs 分区只有 0x5000
 *   (20KB)，写到大列表时 putString 中途返回 0，csvn/csvlen 又最后才写，
 *   留下「旧块数 + 部分新块」的不一致状态 → 重启解析失败 → 回退默认清单。
 *   现在 NVS 只作为「分区表里没有任何文件系统」时的降级路径，容量限 12K。
 *   开机会自动把旧 NVS 列表迁移到文件，用户已导入的台不会丢。
 * =========================================================================== */
#include "config.h"
#include <stddef.h>
#include "Arduino.h"

#define STATIONS_CSV_MAX          30720u   /* 30 KiB 硬上限（导入文件大小） */

/* 磁盘内部格式（不是导出的标准 CSV）：16B 头 "TRS1"+len+hash+rsv + 原文 */
#define STATIONS_FILE             "/triradio-stations.csv"
#define STATIONS_FILE_TMP         "/triradio-stations.tmp"
#define STATIONS_FS_CAP          65536u   /* 文件系统路径的宽松上限 */

/* 降级路径：NVS 默认 20KB 分区，留足旧副本/碎片余量后保守取 12K */
#define STATIONS_NVS_CHUNK       2000u
#define STATIONS_NVS_MAX_CHUNKS  16u
#define STATIONS_NVS_CAP         (STATIONS_NVS_CHUNK * STATIONS_NVS_MAX_CHUNKS)
#define STATIONS_FALLBACK_CAP    12000u

void    stations_init();                   /* 开机载入：文件 → 旧NVS迁移 → 默认清单 */
size_t  stations_csv_bytes();              /* 当前规范 CSV 字节数 */
String  stations_export_csv();             /* 导出（含表头，CRLF） */

/* report 为 UTF-8 中文结果串，reportLen 建议 >= 224。返回 true = 解析成功 */
bool    stations_import_csv(const char* csv, size_t len,
                            char* report, size_t reportLen);
bool    stations_add(const char* name, const char* url,
                     char* report, size_t reportLen);
bool    stations_remove(uint16_t idx1,                 /* 1-based */
                        char* report, size_t reportLen);
bool    stations_clear(char* report, size_t reportLen);

/* ---- 持久化状态（WEB 用来当场显示「重启保留」凭据） ---- */
bool        stations_last_saved();      /* 落盘写入是否成功 */
bool        stations_last_verified();   /* 写后回读内容是否完全一致 */
const char* stations_storage_name();    /* "LittleFS" / "FFat" / "NVS(降级)" */
const char* stations_persist_path();    /* 实际文件路径，降级时为空串 */
