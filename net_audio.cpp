#include "net_audio.h"
#include "app_state.h"
#include "settings.h"
#include <Audio.h>
#include <string.h>
#include <stdio.h>
#include <stdint.h>

/* ==========================================================================
 * ★ StreamTitle 获取不到信息 —— 根因与修复（§8.27）★
 *
 * ESP32-audioI2S 3.x 的 Audio::msg_t 有两个字符串字段：
 *     m.s    = 事件「来源标签」（如 "StreamTitle" / "icy" / "id3"）
 *     m.msg  = 事件「正文」，曲目名就在这里
 * 官方 wiki 的示例就是：Serial.printf("%s: %s\n", m.s, m.msg);
 *
 * 旧版把 m.s 直接写进 app.netTitle，等于把「标签词」当成曲目显示，
 * 于是屏上那行一直是占位/空白 —— 这就是「StreamTitle 获取不到信息」。
 *
 * 同时修掉 4 个叠加问题：
 *   ① evt_name / evt_icydescription / evt_id3data 无优先级，会把刚拿到的
 *      StreamTitle 覆盖掉 → 按 ICY > ID3 > 电台名 分级，低优先级只做兜底
 *   ② 部分版本给的是原始 ICY 块 "StreamTitle='xxx';StreamUrl='';"
 *      → 新增解析器，支持单/双引号、转义、裸值
 *   ③ netTitle[64] 用 snprintf 硬截断会切半个 UTF-8 汉字 → 按字符边界回退
 *   ④ quietLog 默认开，串口完全没有 ICY 线索 → 加诊断计数 + 首次成功日志
 *      （只打一行，不产生周期性 USB CDC 噪声，不破坏低噪声治理）
 * ========================================================================== */

#ifndef USE_ESP_MCLK
#define USE_ESP_MCLK 1   /* 1 = MCLK 由 ESP32 GPIO44 输出；0 = 外部 9.216 MHz 晶振直供 CS4345 */
#endif

static Audio s_audio;
static bool  s_muted = false;

/* CS4345 需要 Left-Justified(MSB-justified，无 Philips 的 1 bit 延迟)。
 * ESP32-audioI2S 3.x：setI2SCommFMT_LSB(true) 内部切换到
 * I2S_STD_MSB_SLOT_DEFAULT_CONFIG，正是 Left-Justified。
 * 用 SFINAE 兼容没有该 API 的旧版本（旧版请升级或在库内改 slot 配置）。 */
template <typename T>
static auto set_left_justified(T& a, int) -> decltype(a.setI2SCommFMT_LSB(true), void()) {
  a.setI2SCommFMT_LSB(true);
}
template <typename T>
static void set_left_justified(T&, long) {
  Serial.println("[CS4345] 当前 ESP32-audioI2S 缺少 setI2SCommFMT_LSB，请升级到 3.x");
}

/* ---- 运行时诊断：WEB /api/status 与串口都能读，用来区分
 *      「库根本没发事件」还是「我们取错字段」 ---- */
static NetIcyDiag s_icy;

const NetIcyDiag& net_audio_icy_diag() { return s_icy; }

/* 事件名。只列原工程已经引用过（且真机编译通过）的枚举，避免不同
 * 库版本枚举名差异导致编译失败；其余一律归到 "info"。 */
static const char* event_name(int e) {
  switch (e) {
    case Audio::evt_streamtitle:    return "streamtitle";
    case Audio::evt_id3data:        return "id3data";
    case Audio::evt_name:           return "name";
    case Audio::evt_icydescription: return "icydesc";
    case Audio::evt_bitrate:        return "bitrate";
    default:                        return "info";
  }
}

/* ★ 取正文：3.x 用 m.msg；旧版只有 m.s(内容) 时自动回退 ★
 * 与 set_left_justified 同一套 SFINAE 写法，两个库版本都能编译。 */
template <typename T>
static auto info_text(const T& m, int) -> decltype(m.msg, (const char*)nullptr) {
  return m.msg;                       /* 3.x：正文 */
}
template <typename T>
static const char* info_text(const T& m, long) {
  return m.s;                         /* 旧版：s 本身就是内容 */
}

static inline char lc_ascii(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }

static bool ci_prefix(const char* p, const char* key) {
  while (*key) {
    if (!*p || lc_ascii(*p) != lc_ascii(*key)) return false;
    p++; key++;
  }
  return true;
}
static const char* find_ci(const char* hay, const char* key) {
  if (!hay || !key) return nullptr;
  for (const char* p = hay; *p; p++) if (ci_prefix(p, key)) return p;
  return nullptr;
}

static void trim_copy(const char* src, size_t n, char* dst, size_t cap) {
  while (n && (src[0] == ' ' || src[0] == '\t' || src[0] == '\r' || src[0] == '\n')) { src++; n--; }
  while (n && (src[n - 1] == ' ' || src[n - 1] == '\t' || src[n - 1] == '\r' || src[n - 1] == '\n')) n--;
  if (n >= cap) {
    n = cap - 1;
    /* ★ UTF-8 安全：回退到完整字符边界，绝不切出半个汉字 ★ */
    while (n > 0 && ((uint8_t)src[n] & 0xC0) == 0x80) n--;
  }
  for (size_t i = 0; i < n; i++) {
    uint8_t c = (uint8_t)src[i];
    dst[i] = (c < 0x20 && c != 0) ? ' ' : src[i];   /* 控制字符→空格 */
  }
  dst[n] = '\0';
}

/* 从 ICY 原始块 / 库回调正文里提取曲目名。
 * 兼容三种形态：
 *   StreamTitle='Artist - Title';StreamUrl='http://...';
 *   StreamTitle="Artist - Title";
 *   StreamTitle=Artist - Title;        （裸值）
 *   Artist - Title                     （库已解析好，直接给正文）
 * 空标题（常见：StreamTitle='';）返回 false，不覆盖已有曲目。 */
static bool extract_stream_title(const char* raw, char* out, size_t cap) {
  if (!raw || !*raw || !out || cap < 2) return false;
  const char* p = find_ci(raw, "StreamTitle=");
  if (!p) {
    /* 没有键名：可能是原始块里只有 StreamUrl，或库已解析好的纯正文 */
    if (find_ci(raw, "StreamUrl=")) return false;
    /* 去掉常见的 "Title: " / "StreamTitle: " 前缀 */
    const char* t = raw;
    const char* c = find_ci(raw, "streamtitle:");
    if (c) t = c + 12;
    else { c = find_ci(raw, "title:"); if (c) t = c + 6; }
    trim_copy(t, strlen(t), out, cap);
    return out[0] != '\0';
  }
  p += 12;                                   /* 跳过 "StreamTitle=" */
  char quote = 0;
  if (*p == '\'' || *p == '"') { quote = *p; p++; }
  char tmp[256];
  size_t n = 0;
  while (*p && n + 1 < sizeof(tmp)) {
    char c = *p;
    if (c == '\\' && p[1]) {               /* \' \" \; \\ 转义 */
      char d = p[1];
      if (d == '\'' || d == '"' || d == ';' || d == '\\') { tmp[n++] = d; p += 2; continue; }
    }
    if (quote) { if (c == quote) break; }
    else if (c == ';') break;
    tmp[n++] = c;
    p++;
  }
  tmp[n] = '\0';
  if (!n) return false;                     /* StreamTitle=''; 空块 */
  trim_copy(tmp, n, out, cap);
  return out[0] != '\0';
}

/* 来源优先级：曲目 > ID3 > 电台名/描述 > 占位 */
enum { PRIO_PLACE = 0, PRIO_DESC = 1, PRIO_ID3 = 2, PRIO_ICY = 3 };

static void set_net_title(const char* text, uint8_t prio, const char* src) {
  if (!text || !*text) return;
  if (prio < s_icy.priority) return;        /* 低优先级不许覆盖曲目 */
  if (strcmp(app.netTitle, text) == 0) {   /* 同一首歌重复推送，不重绘 */
    s_icy.priority = prio;
    snprintf(s_icy.source, sizeof(s_icy.source), "%s", src);
    return;
  }
  snprintf(app.netTitle, sizeof(app.netTitle), "%s", text);
  s_icy.priority = prio;
  s_icy.titles++;
  s_icy.lastAt = millis();
  snprintf(s_icy.source, sizeof(s_icy.source), "%s", src);
  /* 每次连接首次拿到曲目只打一行日志（换台才重置 titles）。
   * 不是每个 metaint 都打，不构成周期性 USB CDC 噪声；
   * quietLog 打开时也要打，否则用户串口完全看不到线索。 */
  if (s_icy.titles == 1)
    Serial.printf("[ICY] 首次收到 %s：%s\n", src, app.netTitle);
}

/* 换台 / 清空列表：清空计数与来源，标题回到占位，优先级归零。
 * 全部归零才能让低优先级的电台名兜底在新连接上生效；WEB 诊断卡
 * 显示的是「本次连接」的 rx/titles，方便逐台判断有没有 ICY 元数据。 */
void net_audio_icy_reset() {
  s_icy.rx = 0;
  s_icy.titles = 0;
  s_icy.lastAt = millis();
  s_icy.priority = PRIO_PLACE;
  s_icy.lastEvent[0] = '\0';
  s_icy.lastRaw[0] = '\0';
  snprintf(s_icy.source, sizeof(s_icy.source), "none");
  snprintf(app.netTitle, sizeof(app.netTitle), "%s", NET_TITLE_PLACEHOLDER);
}

/* WEB 命令 icytest：注入一条假 StreamTitle，用来一键区分
 * 「库没给元数据」和「屏上那行不刷新」。走的是与真实回调完全相同的
 * 解析 + UTF-8 截断 + 优先级链路。 */
bool net_audio_icy_inject(const char* s) {
  if (!s || !*s) return false;
  char title[128];
  if (!extract_stream_title(s, title, sizeof(title))) return false;
  char safe[sizeof(app.netTitle)];
  trim_copy(title, strlen(title), safe, sizeof(safe));
  if (!safe[0]) return false;
  s_icy.rx++;
  s_icy.lastAt = millis();
  snprintf(s_icy.lastEvent, sizeof(s_icy.lastEvent), "icytest");
  trim_copy(s, strlen(s), s_icy.lastRaw, sizeof(s_icy.lastRaw));
  set_net_title(safe, PRIO_ICY, "test");
  return true;
}

/* ==========================================================================
 * ★§8.42 网络流韧性：用户意图 / 库运行态分离 + 非阻塞看门狗 ★
 *
 * s_wantPlay 只在 net_audio_play() / net_audio_retry_now() 置 true，
 * 只在 net_audio_stop() 置 false。app_tick_1s() 每 1s 用
 * net_audio_running() 镜像「实际是否在出声」到 app.netPlaying，两者
 * 故意不同：退避重连期间 app.netPlaying=false 但 s_wantPlay 仍为 true，
 * 看门狗继续恢复；用户主动停止后 s_wantPlay=false，绝不自动又播起来。
 * 所有判定都在 250ms 节流的 watchdog() 里，s_audio.loop() 仍每轮高频调用。
 * ========================================================================== */
enum NetRunState { NET_IDLE = 0, NET_CONNECTING, NET_PLAYING, NET_BACKOFF, NET_WIFI_PAUSE };
static const char* NET_STATE_NAME[5] = {
  "idle", "connecting", "playing", "backoff", "wifi-pause"
};

static NetStabilityDiag s_sd;
static NetRunState s_state = NET_IDLE;
static bool     s_wantPlay = false;
static int      s_curIdx = -1;
static bool     s_pendingConnect = false;
static char     s_pendingReason[20] = {0};
static uint32_t s_lastProbeMs = 0;
static uint32_t s_lastProgressMs = 0;
static uint32_t s_lastBufFill = 0;
static uint32_t s_lastElapsed = 0;
static uint32_t s_lastEofMs = 0;
static uint32_t s_lastConnectMs = 0;
static uint32_t s_nextRetryMs = 0;
static uint8_t  s_failStreak = 0;
static bool     s_wifiPaused = false;
static bool     s_wifiEverUp = false;
static bool     s_prerollMute = false;

const NetStabilityDiag& net_audio_stability_diag() { return s_sd; }
bool net_audio_want_play() { return s_wantPlay; }
bool net_audio_recovering() {
  return s_wantPlay && (s_state == NET_CONNECTING || s_state == NET_BACKOFF ||
                        s_state == NET_WIFI_PAUSE);
}

static void on_audio_info(Audio::msg_t m) {
  const char* text = info_text(m, 0);       /* ★ 取 m.msg，不是 m.s ★ */
  const char* tag  = m.s ? m.s : "";        /* 3.x 里是来源标签，仅用于诊断 */
  const char* ev   = event_name((int)m.e);

  /* ★§8.42：流结束 / 连接失败事件只做「诊断 + 快速路径标记」，
   * 绝不在这里直接 connecttohost —— 不同库版本在 HLS 分片边界也会发
   * evt_eof，立刻重连会把正在播的流反复打断。统一交给看门狗按
   * !isRunning() 判定，并用 NET_EOF_GRACE_MS 加速，安全且不会风暴。 */
  if (m.e == Audio::evt_eof) {
    s_sd.eof++;
    s_lastEofMs = millis();
    return;
  }
  if (m.e == Audio::evt_info && text) {
    /* 只累加计数、不改状态机：库版本文案差异很大，误判最多多一个计数，
       不会造成误重连。真正的恢复由缓冲/运行态看门狗负责。 */
    if (find_ci(text, "fail") || find_ci(text, "error") ||
        find_ci(text, "unable") || find_ci(text, "timeout") ||
        find_ci(text, "refused") || find_ci(text, "closed")) s_sd.infoErrors++;
  }
  bool isMeta = (m.e == Audio::evt_streamtitle || m.e == Audio::evt_id3data ||
                 m.e == Audio::evt_name || m.e == Audio::evt_icydescription);

  if (isMeta) {
    s_icy.rx++;
    s_icy.lastAt = millis();
    snprintf(s_icy.lastEvent, sizeof(s_icy.lastEvent), "%s", ev);
    /* 原始串留档：优先正文，正文空才用标签；UTF-8 安全截断 */
    const char* raw = (text && *text) ? text : tag;
    trim_copy(raw, strlen(raw), s_icy.lastRaw, sizeof(s_icy.lastRaw));
  }

  if (m.e == Audio::evt_bitrate) {
    /* 库会另外通过 getBitRate() 提供，这里仅记录日志。
     * quietLog 时不开口：bitrate 事件频繁，USB CDC 每次都是一次中断 +
     * 5V 纹波，正是「咕咚脉冲音」的软件侧来源之一。 */
    if (!cfg.quietLog) Serial.printf("[ICY] bitrate %s\n", text ? text : tag);
    return;
  }
  if (!isMeta || !text || !*text) return;

  char title[128];
  if (!extract_stream_title(text, title, sizeof(title))) return;
  char safe[sizeof(app.netTitle)];
  trim_copy(title, strlen(title), safe, sizeof(safe));   /* UTF-8 边界安全 */
  if (!safe[0]) return;

  if (m.e == Audio::evt_streamtitle)      set_net_title(safe, PRIO_ICY,  "icy");
  else if (m.e == Audio::evt_id3data)     set_net_title(safe, PRIO_ID3,  "id3");
  else if (m.e == Audio::evt_name)        set_net_title(safe, PRIO_DESC, "name");
  else if (m.e == Audio::evt_icydescription) set_net_title(safe, PRIO_DESC, "desc");
}

static void sd_set_state(NetRunState st, const char* why) {
  s_state = st;
  snprintf(s_sd.state, sizeof(s_sd.state), "%s", NET_STATE_NAME[st]);
  if (why && *why) snprintf(s_sd.lastReason, sizeof(s_sd.lastReason), "%s", why);
  s_sd.failStreak = s_failStreak;
}

static uint32_t backoff_for(uint8_t streak) {
  uint8_t i = streak ? (uint8_t)(streak - 1) : 0;
  if (i >= NET_RETRY_STEPS) i = NET_RETRY_STEPS - 1;
  return NET_RETRY_BACKOFF_MS[i];
}

/* 输出静音 = 用户静音 OR 重连瞬间的预滚静音（避免缓冲未填满时的爆音/断续）。
 * 两者解耦，解除预滚时不会误把用户静音打开。 */
static void apply_output_mute() {
  s_audio.setMute(s_muted || s_prerollMute);
}

/* connecttohost 在 3.x 返回 bool、旧版 void；与 set_left_justified /
 * info_text 同一套 SFINAE，两个版本都能编译，不硬依赖库版本。 */
template <typename T>
static auto call_connect_impl(T& a, const char* u, int) -> decltype(a.connecttohost(u), bool()) {
  return (bool)a.connecttohost(u);
}
template <typename T>
static bool call_connect_impl(T& a, const char* u, long) { a.connecttohost(u); return true; }
static bool call_connect(const char* u) { return call_connect_impl(s_audio, u, 0); }

/* 延迟一拍发起连接：本帧先 stopSong()，下一帧 s_audio.loop() 消化旧连接
 * 资源后再 connecttohost()。旧版同一帧 stop→connect，某些库版本会残留
 * 上一路 HTTP client，表现为切台后偶发无声或卡死。 */
static void request_connect(uint32_t now, const char* reason) {
  (void)now;
  s_pendingConnect = true;
  snprintf(s_pendingReason, sizeof(s_pendingReason), "%s", reason);
  s_prerollMute = false;
  s_audio.stopSong();
  apply_output_mute();
}

static void begin_connect(uint32_t now, const char* reason) {
  if (!s_wantPlay || station_count == 0) { sd_set_state(NET_IDLE, reason); return; }
  if (s_curIdx < 0 || s_curIdx >= (int)station_count) s_curIdx = 0;

  /* ★ 空 URL / 非 http(s) 不喂给库：connecttohost("") 会卡在内部状态机里，
   * 看门狗也拉不回来。直接判失败进退避，WEB 诊断能看到 bad-url。 */
  const char* url = station_list[s_curIdx].url;
  if (!url || !url[0] || strncmp(url, "http", 4) != 0) {
    s_failStreak++;
    s_sd.backoffMs  = backoff_for(s_failStreak);
    s_nextRetryMs   = now + s_sd.backoffMs;
    s_sd.nextRetryAt = s_nextRetryMs;
    sd_set_state(NET_BACKOFF, "bad-url");
    if (!cfg.quietLog || s_failStreak <= 2)
      Serial.printf("[NET] 第 %d 台 URL 无效，%lu ms 后重试\n",
                    s_curIdx + 1, (unsigned long)s_sd.backoffMs);
    return;
  }

  net_audio_icy_reset();                 /* 本次连接的 ICY 诊断重新开始 */
  app.netElapsed   = 0;
  app.netBufferPct = 0;
  s_prerollMute    = true;               /* 缓冲填满前静音，最长 4s */
  apply_output_mute();
  /* 重连后重申音量/曲线：部分库版本 connecttohost() 会重置内部增益状态 */
  s_audio.setVolume(volume_gain(cfg.volume, cfg.volCurve));

  bool ok = call_connect(url);
  s_sd.connects++;
  if (reason && strcmp(reason, "auto-retry") == 0) s_sd.autoRetries++;
  s_lastConnectMs  = now;
  s_sd.lastConnectAt = now;
  s_lastProgressMs = now;                /* 连接宽限从发起时刻起算 */
  s_lastBufFill    = 0;
  s_lastElapsed    = 0;
  s_lastEofMs      = 0;
  s_sd.playMs      = 0;
  sd_set_state(NET_CONNECTING, ok ? reason : "connect-fail");
  if (!cfg.quietLog)
    Serial.printf("[NET] connect #%lu %s (%s)\n", (unsigned long)s_sd.connects,
                  url, s_sd.lastReason);
}

static void mark_stall(uint32_t now, const char* reason) {
  s_sd.stalls++;
  s_failStreak++;
  s_sd.backoffMs   = backoff_for(s_failStreak);
  s_nextRetryMs    = now + s_sd.backoffMs;
  s_sd.nextRetryAt = s_nextRetryMs;
  sd_set_state(NET_BACKOFF, reason);
  s_prerollMute = false;
  s_audio.stopSong();
  apply_output_mute();
  /* 只在状态切换时打一行（退避期内不会重复），且长时间断网时再节流，
   * 避免周期性 USB CDC 打印重新引入「咕咚脉冲音」。 */
  if (!cfg.quietLog || s_failStreak <= 3 || (s_failStreak % 10) == 0)
    Serial.printf("[NET] %s · 第 %u 次重连，%lu ms 后\n", reason,
                  (unsigned)s_failStreak, (unsigned long)s_sd.backoffMs);
}

static void watchdog(uint32_t now) {
  /* ---------- ① WiFi 联动：掉线暂停、恢复立即续播 ---------- */
  bool wifiOk = app.wifiConnected;       /* app_tick_1s 每 1s 刷新的去抖后状态 */
  if (wifiOk) {
    s_wifiEverUp = true;
    if (s_wifiPaused) {
      s_wifiPaused = false;
      s_sd.wifiResumes++;
      s_failStreak = 0; s_sd.failStreak = 0;
      s_sd.backoffMs = 0; s_nextRetryMs = 0; s_sd.nextRetryAt = 0;
      if (s_wantPlay) request_connect(now, "wifi-resume");
      else sd_set_state(NET_IDLE, "wifi-resume");
      return;
    }
  } else if (s_wifiEverUp && s_wantPlay && !s_wifiPaused) {
    /* 曾经连上过、现在断了：主动 stopSong 让库内阻塞式 HTTP 读立即退出，
     * 否则主循环（LVGL / WiFi 重连 / WEB）会被一起拖住。保留 wantPlay，
     * 恢复时不需要用户再按一次播放。 */
    s_wifiPaused = true;
    s_sd.wifiPauses++;
    s_prerollMute = false;
    s_audio.stopSong();
    apply_output_mute();
    sd_set_state(NET_WIFI_PAUSE, "wifi-down");
    if (!cfg.quietLog) Serial.println("[NET] WiFi 断开，暂停解码等待恢复");
    return;
  }
  if (s_wifiPaused) return;             /* 等 WiFi，不发起任何连接 */

  /* ---------- ② 用户已停止：绝不自动重播 ---------- */
  if (!s_wantPlay) {
    if (s_state != NET_IDLE) sd_set_state(NET_IDLE, "user-stop");
    return;
  }

  /* ---------- ③ 退避到期 ---------- */
  if (s_state == NET_BACKOFF) {
    if ((int32_t)(now - s_nextRetryMs) < 0) return;
    if (!cfg.netAutoRec) { sd_set_state(NET_IDLE, "auto-rec-off"); return; }
    request_connect(now, "auto-retry");
    return;
  }

  /* ---------- ④ 采样库运行态（全是本项目已真机编译通过的 API） ---------- */
  bool     running = s_audio.isRunning();
  uint32_t fill    = s_audio.inBufferFilled();
  uint32_t br      = s_audio.getBitRate();
  uint32_t el      = s_audio.getAudioCurrentTime();
  bool changed = (fill != s_lastBufFill) || (el != s_lastElapsed);
  s_lastBufFill = fill;
  s_lastElapsed = el;

  if (running && (fill > 0 || br > 0)) {
    if (s_state != NET_PLAYING) {
      if (s_failStreak) {              /* 重连终于成功 → 清零退避 */
        Serial.printf("[NET] 已恢复播放（第 %u 次重连成功）\n", (unsigned)s_failStreak);
        s_failStreak = 0; s_sd.failStreak = 0;
        s_sd.backoffMs = 0; s_nextRetryMs = 0; s_sd.nextRetryAt = 0;
      }
      sd_set_state(NET_PLAYING, "playing");
    }
    if (changed) s_lastProgressMs = now;   /* 缓冲或播放时间有变化 = 解码在跑 */
  }
  if (s_state == NET_PLAYING) s_sd.playMs += NET_PROBE_MS;

  /* ---------- ⑤ 连接失败 / 解码卡死判定 ---------- */
  if (s_state == NET_CONNECTING) {
    if (now - s_sd.lastConnectAt > NET_CONNECT_TIMEOUT_MS) {
      mark_stall(now, "connect-timeout");
    } else if (!running && s_lastEofMs &&
               now - s_sd.lastConnectAt > NET_EOF_GRACE_MS) {
      mark_stall(now, "eof");
    }
    return;
  }
  if (s_state == NET_PLAYING) {
    if (!running) {
      /* 最近收到过 evt_eof → 2s 快速恢复；否则给 8s 宽限，
       * 避免直播流分片间隙 / 服务端短暂 keep-alive 被误判。 */
      uint32_t grace = (s_lastEofMs && now - s_lastEofMs < NET_EOF_RECENT_MS)
                       ? NET_EOF_GRACE_MS : NET_CONNECT_TIMEOUT_MS;
      if (now - s_lastProgressMs > grace)
        mark_stall(now, s_lastEofMs ? "eof" : "stream-down");
    } else if (now - s_lastProgressMs > NET_STALL_MS) {
      /* isRunning() 仍 true 但缓冲与播放时间连续 12s 毫无变化：
       * 典型表现是「屏上还写着播放，实际早没声了」。 */
      mark_stall(now, "stall");
    }
  }
}

void net_audio_init() {
  s_audio.setPinout(PIN_I2S_BCK, PIN_I2S_WS, PIN_I2S_DOUT,
                    USE_ESP_MCLK ? (int8_t)PIN_I2S_MCLK : (int8_t)I2S_GPIO_UNUSED);
  set_left_justified(s_audio, 0);
  /* ★ 双链路响度基准（§8.28）+ 听感曲线（§8.41）★
   * setVolumeSteps(100) 不变；写给库的是★等效增益 gain★而不是屏显刻度 v。
   * 重连时 begin_connect() 会再重申一次，防止库内部增益状态被重置。 */
  s_audio.setVolumeSteps(VOLUME_MAX);
  s_audio.setVolume(volume_gain(cfg.volume, cfg.volCurve));
  s_muted = cfg.muted;
  s_prerollMute = false;
  apply_output_mute();
  Audio::audio_info_callback = on_audio_info;
  net_audio_icy_reset();       /* source=none，标题置于占位 */

  /* ★§8.42 稳定性状态开机复位（cfg.netAutoRec 由 settings_load() 决定）★ */
  memset(&s_sd, 0, sizeof(s_sd));
  snprintf(s_sd.state, sizeof(s_sd.state), "idle");
  snprintf(s_sd.lastReason, sizeof(s_sd.lastReason), "init");
  s_state = NET_IDLE;  s_wantPlay = false;  s_curIdx = -1;
  s_pendingConnect = false; s_pendingReason[0] = '\0';
  s_lastProbeMs = s_lastProgressMs = s_lastBufFill = s_lastElapsed = 0;
  s_lastEofMs = s_lastConnectMs = s_nextRetryMs = 0;
  s_failStreak = 0; s_wifiPaused = false; s_wifiEverUp = false;

  Serial.printf("[I2S] BCK=%d WS=%d DOUT=%d MCLK=%s · CS4345 Left-Justified 16~24bit\n",
                PIN_I2S_BCK, PIN_I2S_WS, PIN_I2S_DOUT, USE_ESP_MCLK ? "GPIO44" : "外部晶振");
  Serial.println("[ICY] StreamTitle 走 m.msg（3.x 正文）；诊断：WEB「StreamTitle 诊断」卡 / icytest / icydiag");
  Serial.printf("[NET] 流韧性看门狗就绪 · 探测 %lums / 连接宽限 %lums / 卡死 %lums / 退避 %lu~%lu ms · 自动重连 %s\n",
                (unsigned long)NET_PROBE_MS, (unsigned long)NET_CONNECT_TIMEOUT_MS,
                (unsigned long)NET_STALL_MS, (unsigned long)NET_RETRY_MIN_MS,
                (unsigned long)NET_RETRY_MAX_MS, cfg.netAutoRec ? "开" : "关");
}

void net_audio_loop() {
  s_audio.loop();                       /* 解码循环：必须每轮高频调用，不能节流 */
  uint32_t now = millis();

  /* 延迟一拍的连接：上一帧 stopSong() 已被本帧的 loop() 消化 */
  if (s_pendingConnect) {
    s_pendingConnect = false;
    begin_connect(now, s_pendingReason);
    return;
  }

  if ((uint32_t)(now - s_lastProbeMs) < NET_PROBE_MS) return;
  s_lastProbeMs = now;

  /* 预滚静音：缓冲一起来就解除；最长 4s 无条件解除，绝不永远静音 */
  if (s_prerollMute) {
    if (s_audio.inBufferFilled() > 0 || s_audio.getBitRate() > 0 ||
        now - s_lastConnectMs > NET_PREROLL_MAX_MS) {
      s_prerollMute = false;
      apply_output_mute();
    }
  }
  watchdog(now);
}

void net_audio_play(int idx) {
  uint32_t now = millis();
  if (station_count == 0 || idx < 0 || idx >= (int)station_count) {
    /* 一键清除后 0 台 / 越界：不除零、不喂空 URL、不崩溃 */
    s_wantPlay = false;
    s_pendingConnect = false;
    s_audio.stopSong();
    sd_set_state(NET_IDLE, "no-station");
    return;
  }
  s_curIdx = idx;
  s_wantPlay = true;
  s_wifiPaused = false;
  s_failStreak = 0; s_sd.failStreak = 0;
  s_sd.backoffMs = 0; s_nextRetryMs = 0; s_sd.nextRetryAt = 0;
  s_lastProgressMs = now;
  snprintf(app.netPs, sizeof(app.netPs), "%s", station_list[idx].name);
  /* 换台必须清空上一次的曲目与优先级，否则 PRIO_ICY=3 会挡住新版兜底 */
  net_audio_icy_reset();
  app.netElapsed   = 0;
  app.netBufferPct = 0;
  request_connect(now, "user");         /* 下一帧才真正 connecttohost */
  Serial.printf("[NET] play %d %s\n", idx + 1, station_list[idx].url);
}

void net_audio_stop() {
  s_wantPlay = false;
  s_pendingConnect = false;
  s_wifiPaused = false;
  s_prerollMute = false;
  s_failStreak = 0; s_sd.failStreak = 0;
  s_sd.backoffMs = 0; s_nextRetryMs = 0; s_sd.nextRetryAt = 0;
  s_audio.stopSong();
  apply_output_mute();
  sd_set_state(NET_IDLE, "user-stop");
}

void net_audio_toggle() {
  /* ★用「用户意图」而不是 app.netPlaying 判断：退避重连期间
   * app.netPlaying 被 1s 镜像成 false，旧逻辑会把「想停」误判成「再播一次」。 */
  if (net_audio_want_play()) net_audio_stop();
  else net_audio_play(app.netIndex);
}

void net_audio_retry_now() {
  if (station_count == 0) return;
  uint32_t now = millis();
  s_wantPlay = true;
  s_wifiPaused = false;
  s_failStreak = 0; s_sd.failStreak = 0;
  s_sd.backoffMs = 0; s_nextRetryMs = 0; s_sd.nextRetryAt = 0;
  request_connect(now, "manual");
  Serial.printf("[NET] 手动立即重连第 %d 台\n", s_curIdx + 1);
}

void net_audio_set_auto_rec(bool on) {
  cfg.netAutoRec = on ? 1 : 0;
  if (!cfg.quietLog)
    Serial.printf("[NET] 断流自动重连 → %s\n", on ? "开" : "关");
}

void net_audio_set_volume(uint8_t v) {
  if (v > VOLUME_MAX) v = VOLUME_MAX;
  /* ★§8.41：传「等效增益 gain」而不是屏显刻度 v★
   * 线性曲线下 gain==v（与 §8.28 完全一致）；听感/增强曲线下 gain>v，
   * 低段被抬起，实机不用再拧到 30 才出声。TEF 侧用同一个 gain 查 dB 表，
   * 两条链路继续同源。切模式 / 调音量 / 解除静音都会重新调到这里。 */
  s_audio.setVolume(volume_gain(v, cfg.volCurve));
}

void net_audio_set_mute(bool m) {
  s_muted = m;
  apply_output_mute();
}

/* ★§8.45：三模式同时没声音时，audiofix 会调这里。
 * 预滚静音原本靠「缓冲填满 / 4s 超时」在 net_audio_loop() 里解除；
 * 若解码器根本没起来或库内部状态异常，它会一直挂着 → setMute(true)
 * 永远不释放，屏上却显示「播放」。这里无条件清掉所有软件静音，
 * 让「是不是软件掐的」这一层被彻底排除，剩下的就只有 GPIO45 与功放。 */
void net_audio_force_unmute() {
  s_muted = false;
  s_prerollMute = false;
  apply_output_mute();
  /* 重申音量：部分库版本 setMute(false) 会把内部增益一并重置 */
  s_audio.setVolume(volume_gain(cfg.volume, cfg.volCurve));
}

void net_audio_mute_state(bool& userMuted, bool& preroll, bool& outputMuted) {
  userMuted    = s_muted;
  preroll      = s_prerollMute;
  outputMuted  = s_muted || s_prerollMute;
}

void net_audio_read_stats(uint8_t& bufPct, uint32_t& bitrate,
                          uint32_t& sampleRate, uint32_t& elapsed,
                          uint32_t& duration, char* codec, size_t codecLen) {
  uint32_t size = s_audio.getInBufferSize();
  uint32_t fill = s_audio.inBufferFilled();
  bufPct     = size ? (uint8_t)((uint64_t)fill * 100U / size) : 0;
  bitrate    = s_audio.getBitRate();
  sampleRate = s_audio.getSampleRate();
  elapsed    = s_audio.getAudioCurrentTime();
  duration   = s_audio.getAudioFileDuration();
  const char* c = s_audio.getCodecname();
  if (codec && codecLen) snprintf(codec, codecLen, "%s", c ? c : "—");
  if (bitrate == 0) bitrate = 128000;      /* UI 占位，流起来后会被真实值覆盖 */
  if (sampleRate == 0) sampleRate = 44100;
}

bool net_audio_running() {
  return s_audio.isRunning() && !s_muted && !s_prerollMute;
}
