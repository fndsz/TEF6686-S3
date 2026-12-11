#pragma once
/* HTTP / ICY / HLS → WiFi → ESP32-audioI2S 解码 → I2S-TX → CS4345 → 模拟 → 功放
 * 参照 e2002/yoradio 的播放/控制模型（prev / next / toggle / vol / play x） */
#include "config.h"
#include <stdint.h>
#include <stddef.h>

/* 无曲目信息时的占位（6 字 80px，能被 138px 标签完整显示） */
#define NET_TITLE_PLACEHOLDER  "等待曲目…"

/* StreamTitle 运行时诊断，WEB /api/status 与串口 icydiag 都读它。
 * 用来一眼区分：库没发元数据事件 / 发的事件没正文 / 我们解析失败。 */
struct NetIcyDiag {
  uint32_t rx;              /* 收到的元数据事件总数 */
  uint32_t titles;          /* 成功写入曲目的次数 */
  uint32_t lastAt;          /* 最后一次事件 millis() */
  char     lastEvent[16];   /* 最后一次事件名 */
  char     lastRaw[96];     /* 最后一次原始串（UTF-8 安全截断） */
  char     source[12];      /* 当前标题来源：icy / id3 / name / desc / none */
  uint8_t  priority;        /* 当前标题优先级 0..3 */
};

/* ==========================================================================
 * ★ 网络流稳定性诊断（§8.42）★
 * WEB /api/status 与「网络电台稳定性」卡片读它，用来一眼区分：
 *   - eof/stalls 一直涨 → 流服务端不稳定或 URL 失效（换台验证）
 *   - wifiPauses 一直涨 → WiFi 侧问题（看 §8.31 的 wifiDrops / rssi）
 *   - autoRetries 一直涨但 playMs 不涨 → 再也接不回，检查 URL / 出网
 *   - 三者都不涨且 playMs 持续增长 → 链路稳定
 * ========================================================================== */
struct NetStabilityDiag {
  uint32_t connects;      /* 发起 connecttohost 总次数（含手动与自动） */
  uint32_t autoRetries;   /* 其中由看门狗自动发起的重连次数 */
  uint32_t eof;           /* 库回调 evt_eof 次数 */
  uint32_t stalls;        /* 看门狗判定连接失败 / 解码卡死次数 */
  uint32_t infoErrors;    /* evt_info 里含失败关键词的次数（仅诊断） */
  uint32_t wifiPauses;    /* WiFi 掉线暂停解码次数 */
  uint32_t wifiResumes;   /* WiFi 恢复续播次数 */
  uint32_t playMs;        /* 本次连续稳定播放时长(ms)，重连归零 */
  uint32_t lastConnectAt; /* 最近一次发起连接 millis() */
  uint32_t nextRetryAt;   /* 下次自动重连 millis()，0 = 不在退避 */
  uint32_t backoffMs;     /* 当前退避间隔 */
  uint8_t  failStreak;    /* 连续失败次数，成功后归零 */
  char     state[12];     /* idle / connecting / playing / backoff / wifi-pause */
  char     lastReason[20];/* 最近一次状态迁移原因 */
};

const NetStabilityDiag& net_audio_stability_diag();
bool net_audio_want_play();          /* ★用户意图：true=想播，false=用户已停止★ */
bool net_audio_recovering();         /* 正在退避/重连，屏上显示「重连中」 */
void net_audio_retry_now();          /* netretry：清零退避立即重连当前台 */
void net_audio_set_auto_rec(bool on);/* netrec 0/1：运行时开关（由 app_cmd 落盘） */

const NetIcyDiag& net_audio_icy_diag();
void net_audio_icy_reset();                 /* 换台时清空状态与占位 */
bool net_audio_icy_inject(const char* s);   /* WEB icytest：注入一条假标题验证屏显链路 */

void net_audio_init();
void net_audio_loop();                 /* 必须每 loop 调用 */
void net_audio_play(int idx);          /* 0-based */
void net_audio_stop();
void net_audio_toggle();
void net_audio_set_volume(uint8_t v);
void net_audio_set_mute(bool m);
/* ★§8.45 三模式全静音排查★：强制清掉用户静音与卡住的预滚静音，
 * 并把 setMute(false) 真正写给库；另提供只读快照供 audio_diag.h 判读。 */
void net_audio_force_unmute();
void net_audio_mute_state(bool& userMuted, bool& preroll, bool& outputMuted);
void net_audio_read_stats(uint8_t& bufPct, uint32_t& bitrate,
                          uint32_t& sampleRate, uint32_t& elapsed,
                          uint32_t& duration, char* codec, size_t codecLen);
bool net_audio_running();
