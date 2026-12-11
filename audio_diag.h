#pragma once
/* ==========================================================================
 * TriRadio-S3 · 音频全链路诊断（§8.45）
 * --------------------------------------------------------------------------
 * 三个模式（FM / AM / 网络电台）同时没声音时，问题一定不在某个解码器或
 * TEF 补丁，而在三条链路★共用★的那一节。本文件把「快照 → 判读 → 修复计划」
 * 抽成纯函数（header-only、无 Arduino 依赖），方便 PC 端真实编译回归；
 * I/O 部分（写 GPIO / I2C / setMute / 重连）由 app_state.cpp 执行。
 *
 * 四个共同根因，按现场概率排序：
 *   ① cfg.muted = true      → GPIO45 + TEF 软静音 + audioI2S setMute 三重静音
 *   ② GPIO45 工作电平不对   → ★§8.47 实机确认 LOW=工作 / HIGH=静音★；
 *      旧版宏猜反了，出厂把脚钉在 HIGH，三模式全无声。
 *      未静音时 digitalRead(GPIO45) 必须 == AMP_WORK_LEVEL(LOW)，
 *      不等就是极性或接线错，开机自检现在会直接点出来。
 *   ③ cfg.volume = 0        → gain=0 → TEF -60dB / setVolume(0)，两条链路全哑
 *   ④ 启动未完成            → §8.35 的 Guru Meditation 还在反复重启，看栈水位
 *
 * 另外两个只影响单模式、但自检也要能看出来：
 *   ⑤ TEF 未 Active        → 只有 FM/AM 无声
 *   ⑥ 网络输出静音 / 0 台  → 只有网络电台无声
 * ========================================================================== */
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "config.h"

struct AudioSnapshot {
  bool     muted;            /* app.muted / cfg.muted */
  uint8_t  volume;           /* 0..100 */
  uint8_t  curve;            /* 0 线性 / 1 听感 / 2 增强 */
  bool     muteInvert;       /* GPIO45 MUTE 极性反转标志 */
  int      gpio45;           /* digitalRead(PIN_AMP_MUTE)：0 / 1 */
  bool     tefPresent;
  bool     tefInitOk;
  bool     tefActive;
  bool     tefSoftMute;      /* TEF AUDIO_Set_Mute 当前值 */
  bool     netWantPlay;      /* 用户是否想播 */
  bool     netUserMuted;     /* s_muted */
  bool     netPrerollMute;   /* s_prerollMute */
  bool     netOutputMuted;   /* s_muted || s_prerollMute（实际写给 setMute 的值） */
  uint16_t stationCount;
  uint8_t  mode;             /* 0 FM / 1 AM / 2 NET */
  uint32_t stackFree;        /* loopTask 栈余量，<1500 视为启动未稳 */
  uint8_t  gain;             /* 当前等效增益 0..100 */
};

struct AudioFixPlan {
  bool     clearMute;        /* 强制 muted=false */
  bool     restoreVolume;    /* volume==0 → 回 VOLUME_DEFAULT */
  uint8_t  targetVolume;
  bool     forceUnmuteNet;   /* 清 s_muted + s_prerollMute */
  bool     setTefSoftMute;   /* 重设 TEF 软静音 */
  bool     tefSoftMuteValue; /* 目标值：网络模式 true，其余 false */
  bool     fixGpio45;        /* ★§8.47 把极性归位到硬件真实（LOW=工作）★ */
  bool     retune;           /* FM/AM 重新调谐 */
  bool     reconnectNet;     /* 网络模式重新发起连接 */
  bool     suspicious;       /* 快照里有明显异常 */
  /* ★6 类异常叠加时中文警告约 600 字节，256 会被静默截断甚至切出半个
   * 汉字（UTF-8 乱码）。扩到 768 并在追加时按 UTF-8 边界收尾。★ */
  char     warn[768];        /* 开机 / audiodiag 的醒目提示（可空） */
};

/* 纯函数：由快照生成修复计划。不碰任何硬件，便于 PC 回归。
 * 设计原则：★只修「显然不是用户意图」的状态★ —— 静音、音量 0、
 * 卡住的预滚静音。§8.47 起硬件极性已实机确认（LOW=工作），所以
 * GPIO45 工作电平不对时也一并归位；换板仍可用 muteinv 现场翻转。 */
static inline AudioFixPlan audio_plan_fix(const AudioSnapshot& s) {
  AudioFixPlan p;
  memset(&p, 0, sizeof(p));
  p.targetVolume = s.volume;

  p.clearMute = s.muted;
  if (s.volume == 0) { p.restoreVolume = true; p.targetVolume = (uint8_t)VOLUME_DEFAULT; }
  p.forceUnmuteNet = (s.netUserMuted || s.netPrerollMute || s.netOutputMuted) && !s.muted;
  /* 若用户静音，解除后 net_audio_set_mute(false) 会自己清 s_muted；
   * 这里仍置位，确保预滚残留一并清掉。 */
  if (s.muted) p.forceUnmuteNet = true;

  p.setTefSoftMute = true;
  /* 网络模式下 TEF 模拟直出必须保持软静音，避免在功放前与 CS4345 串音；
   * FM/AM 下必须解除，否则两条模拟链路永远没声。 */
  p.tefSoftMuteValue = (s.mode == 2);

  p.retune        = (s.mode != 2);
  p.reconnectNet  = (s.mode == 2) && (s.stationCount > 0);
  /* ★§8.47：未静音时 GPIO45 必须是 LOW(AMP_WORK_LEVEL)。实测不是 →
   * 极性标志被旧 NVS / 手工 ampmute 带偏，归位到硬件真实。★ */
  p.fixGpio45     = (!s.muted && s.gpio45 != AMP_WORK_LEVEL);

  /* ---- 判读文案：把四个共同根因和单模式根因一次说清 ---- */
  char* w = p.warn;
  size_t n = 0;
  auto add = [&](const char* t) {
    size_t len = strlen(t);
    size_t cap = sizeof(p.warn) - 1;
    if (n >= cap) return;
    if (n + len > cap) len = cap - n;
    /* 截断时回退到 UTF-8 字符边界，绝不留下半截多字节汉字 */
    while (len > 0 && ((uint8_t)t[len] & 0xC0) == 0x80) len--;
    if (!len) return;
    memcpy(w + n, t, len); n += len; w[n] = '\0';
  };

  if (s.stackFree < 1500) {
    p.suspicious = true;
    add("★启动未稳（栈余量极低/可能仍在反复重启）→ 先看 [BOOT] 四行与 Guru Meditation；");
  }
  if (s.muted) {
    p.suspicious = true;
    add("★静音已开启：GPIO45 + TEF + 解码器三重静音，三个模式必然全无声 → audiofix / mute 0；");
  }
  if (p.fixGpio45) {
    p.suspicious = true;
    char g[256];   /* 中文警告约 170 字节，96 会被 snprintf 截断 */
    snprintf(g, sizeof(g),
             "★GPIO45 工作电平错误：未静音时应为 LOW(0)，实测 %d → 三模式全无声，"
             "audiofix 会把极性归位到「高电平静音 / 低电平工作」；",
             (int)s.gpio45);
    add(g);
  }
  if (s.volume == 0 || s.gain == 0) {
    p.suspicious = true;
    add("★音量=0（gain=0）：TEF -60dB 且 setVolume(0)，三个模式必然全无声 → audiofix / vol 57；");
  }
  if (!s.tefPresent || !s.tefActive) {
    p.suspicious = true;
    add("★TEF 未就绪：FM/AM 无声，看 [TEF] 补丁/init 后复检行；");
  }
  if (s.tefSoftMute && s.mode != 2) {
    p.suspicious = true;
    add("★TEF 软静音未解除（非网络模式）：FM/AM 无声 → audiofix；");
  }
  if (s.netOutputMuted) {
    p.suspicious = true;
    add("★解码器输出静音：网络电台无声 → audiofix；");
  }
  if (s.mode == 2 && s.stationCount == 0) {
    p.suspicious = true;
    add("★电台列表 0 台：网络电台无声 → WEB 导入 CSV；");
  }
  if (!p.suspicious) {
    add("软件侧未发现异常（GPIO45 已确认 LOW=工作）：三模式仍无声 → 查功放供电 / 3.3V 瞬态压降 / 扬声器接线；换板极性不同才用 muteinv 翻转。");
  }
  return p;
}

/* 开机自检的「一句话结论」，供串口与 /api/audio 共用 */
static inline const char* audio_boot_verdict(const AudioSnapshot& s) {
  if (s.stackFree < 1500) return "启动未稳（疑似反复重启）";
  if (s.muted)            return "静音已开启 → 三模式全无声";
  if (!s.muted && s.gpio45 != AMP_WORK_LEVEL)
                          return "GPIO45 工作电平错误 → 三模式全无声";
  if (s.volume == 0 || s.gain == 0) return "音量为 0 → 两条链路全静音";
  if (!s.tefPresent || !s.tefActive) return "TEF 未就绪 → FM/AM 无声";
  if (s.tefSoftMute && s.mode != 2) return "TEF 软静音未解除 → FM/AM 无声";
  if (s.netOutputMuted)   return "解码器输出静音 → 网络电台无声";
  if (s.mode == 2 && s.stationCount == 0) return "电台列表为空 → 网络电台无声";
  return "软件侧正常（GPIO45=LOW 工作；若仍无声查功放供电）";
}
