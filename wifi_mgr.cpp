#include "wifi_mgr.h"
#include "settings.h"
#include "app_state.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <esp_wifi.h>       /* esp_wifi_set_ps / set_max_tx_power / AP beacon */
#include <time.h>
#include <stdio.h>
#include <string.h>

/* ===========================================================================
 * ★ WiFi 连接稳定性（§8.31）★
 *
 * 实机症状「WiFi 常掉、经常重连」对应四类根因，逐条落在这里：
 *
 *  ① 射频层：旧版默认 TX 只有 8.5 dBm（≈7 mW），FM/AM 下再降到 2 dBm。
 *     隔一堵墙 RSSI 就掉到 -75 以下，触发 201 BEACON_TIMEOUT / 205 NO_AP_FOUND。
 *     → effective_tx_level() 给「STA 在线」设 13 dBm 保底，2 dBm 彻底不再用。
 *
 *  ② 状态判定：旧版单次 WiFi.status() != WL_CONNECTED 就立刻认定掉线。
 *     扫描切信道、回写 AP 配置、AP+STA 换信道都会让 status 瞬时抖动，
 *     于是「掉线 → 重新 sync_tz → 15s 后 reconnect()」被无意义地反复触发。
 *     → WIFI_DROP_CONFIRM_MS 连续确认 + WIFI_SCAN_GRACE_MS 扫描宽限期。
 *
 *  ③ 重连策略：旧版 persistent(false) 下用 WiFi.reconnect() 每 15s 硬重试，
 *     既依赖内部缓存凭据（某些版本直接失效），又没有超时/退避/失败上限，
 *     AP 真的不在时就是一台 15s 一次的重连风暴机。
 *     → 底层 WiFi.setAutoReconnect(true) 做秒级快速接回（主通道）；应用层只做
 *       「长断线看门狗」兜底，指数退避 25s→50s→60s 封顶，成功后归零。
 *       ★两套重连不并发★：应用层几乎不触发，避免「连上又掉」的双抢。
 *
 *  ④ 双模顺序：§8.31 曾用「STA-first + 同信道起热点」缓解 AP+STA 抢射频。
 *
 * 另外：策略切换 / 保存配网不再整栈 stop→start（会连 mDNS、AP、IP 一起拆），
 * 改为只动需要动的那部分；扫描加 5s 节流 + 宽限期，避免狂点「搜索附近网络」
 * 把连接一次次打断。诊断计数由 wifi_mgr_diag() 输出到 WEB /api/status。
 *
 * ===========================================================================
 * ★§8.58 热点模式只发射热点（纯 AP 配网）★
 * ---------------------------------------------------------------------------
 * 实机要求：「热点模式只发射热点AP模式进入配网状态」。
 *
 * 旧行为：WIFI_AP 策略用 WIFI_AP_STA 双模，既发 SZ_Radio 热点又用已存
 * 凭据连外部 WiFi，还要「先连 STA、再按它的信道放 AP」。配网时手机连的
 * 热点信道会跟着外部路由器变，STA 掉线/重连也会牵动 AP；更关键的是
 * 「配网状态」里设备其实一直在尝试连别的 WiFi，状态栏可能常亮、IP 行
 * 可能显示外部路由器地址，和「专心配网」的语义不符。
 *
 * 新行为（仅 WIFI_AP 策略）：
 *   · WiFi.mode(WIFI_MODE_AP) —— ★只发射热点，STA 接口完全关闭★
 *   · 不 WiFi.begin()、不自动重连、不对时、不跑连接状态机；
 *     s_connected 恒 false → 状态栏恒三色呼吸、IP 恒 192.168.4.1
 *   · AP 固定 AP_CHANNEL，不再按 WiFi.channel() 跟随 STA；mDNS 在 AP
 *     起来时立即启动，http://sziradio-s3.local/ 在配网态就能解析
 *   · 保存配网只写 NVS，仍留在纯 AP 配网态、不踢掉正在配网的手机；
 *     切回「保持 / 收音」才关热点、启 STA、用新凭据连接
 *   · 「搜索附近信号」时临时切 WIFI_MODE_APSTA 开 STA ★接收口★
 *     （不 begin、不连接、不发射），扫完立刻恢复 WIFI_MODE_AP
 *   · WIFI_KEEP / WIFI_RADIO 仍是纯 WIFI_STA，绝不发射热点
 *
 * ★坑★：不能写 WiFi.mode(WIFI_AP) —— 那个 WIFI_AP 是 config.h 的
 * WifiMode 策略枚举（值也为 2），类型不对且会与库枚举混淆；一律用
 * ESP-IDF 的 WIFI_MODE_AP。PC 桩 _check/stubs/WiFi.h 提供等价数值。
 * =========================================================================== */

static bool     s_on = false, s_connected = false, s_timeDone = false, s_ap = false;
static bool     s_apOnly = false; /* ★§8.58 当前接口形态 = 纯 AP 配网（STA 关闭）★ */
static bool     s_mdns = false;   /* MDNS 是否已启动（AP 与 STA 两条路径共用） */
static int8_t   s_txEff = -1;     /* 当前已生效的 TX 功率档，避免重复写 */
static uint16_t s_beaconEff = 0;  /* 当前已生效的 AP beacon 间隔(TU) */
static uint32_t s_lastClockTry = 0;
static String   s_ssid, s_pass;

/* ---------- 连接状态机（毫秒回绕安全：一律用差值比较） ---------- */
static uint32_t s_upSince = 0;         /* 候选「连上」起点，用于 UP_CONFIRM */
static uint32_t s_downSince = 0;       /* 候选「掉线」起点，用于 DROP_CONFIRM */
/* ★ 用显式布尔而不是「s_xxxSince == 0」判断候选是否开始 ★
 * millis() 开机早期可能就是 0，用 0 当哨兵会把 now=0 的一轮误判成
 * 「还没开始」，导致确认窗口被无谓地多算一轮。 */
static bool     s_upCandidate = false;
static bool     s_downCandidate = false;
static uint32_t s_disconnectedAt = 0;  /* 确认离线时刻（看门狗起点） */
static uint32_t s_nextRetryAt = 0;     /* 下一次允许应用层显式 begin() 的时刻 */
static uint32_t s_backoffMs = WIFI_BACKOFF_FIRST_MS;
static uint32_t s_beginAt = 0;         /* 最近一次 begin() 时刻 */
static bool     s_beginPending = false;
static uint8_t  s_failStreak = 0;
static uint32_t s_scanGraceUntil = 0;  /* 扫描宽限期截止，期间不做掉线确认 */
static uint32_t s_lastScanAt = 0;
static String   s_scanCache;
static bool     s_scanCacheValid = false;
static WifiDiag s_diag = {};

/* millis() 回绕安全的「now 是否还在 t 之前」 */
static inline bool before(uint32_t now, uint32_t t) {
  return (int32_t)(t - now) > 0;
}
static inline bool elapsed(uint32_t now, uint32_t since, uint32_t ms) {
  return (uint32_t)(now - since) >= ms;
}

/* ★§8.58 唯一的「是否纯 AP 配网」判据★ */
static inline bool ap_only() { return cfg.wifiMode == WIFI_AP; }

static bool need_on() {
  /* ★§8.58：纯 AP 配网态恒在线，不因对时完成/切到 FM-AM 而关 WiFi★ */
  if (cfg.wifiMode == WIFI_KEEP || cfg.wifiMode == WIFI_AP) return true;
  /* WIFI_RADIO：网络电台保持连接；FM/AM 仅在对时完成前保持连接 */
  return (app.mode == MODE_NET) || !s_timeDone;
}

static void sync_tz() {
  char tz[24];
  /* POSIX TZ 符号与 UTC 偏移相反：UTC+8 写作 UTC-8 */
  snprintf(tz, sizeof(tz), "UTC%+d", -(int)cfg.tzHours);
  configTzTime(tz, "ntp.aliyun.com", "pool.ntp.org", "time.cloudflare.com");
  s_lastClockTry = 0;
}

/* ===========================================================================
 * ★ WiFi / USB 低噪声 ★
 * 「咕咚 / 咯噔」周期性脉冲音的三个软件侧来源：
 *  ① modem sleep 按 DTIM 周期唤醒 RF（100ms / 1s）→ 电源上出现周期性尖峰，
 *     经共享 LDO 耦合进 TEF6686 模拟输出与功放。
 *  ② softAP beacon 每 100 TU(≈102ms) 发一次 + STA 满功率 TX(19.5dBm)，
 *     发射瞬间电流跳变几百 mA。
 *  ③ 旋钮/状态每动一次就 Serial.printf → USB CDC 中断与 USB 5V 上的纹波。
 *
 * 对策（全部运行时可切，不用重新编译）：
 *  - esp_wifi_set_ps(WIFI_PS_NONE) 关掉 modem sleep，RF 常开但电流平稳
 *    ★这一条同时也是 WiFi 稳定性的官方首要排查项，低噪声与稳定在这里一致★
 *  - esp_wifi_set_max_tx_power()：★§8.31 起加稳定保底，不再砍到 2 dBm★
 *  - AP beacon_interval 拉长，但收到 150/200 TU，不越客户端 beacon timeout
 *  - FM/AM（不依赖网络流）时允许再降一档
 *  - quietLog 见 tef6686.cpp / net_audio.cpp：抑制高频串口打印
 *
 * 注意：软件只能缓解，根子在电源/地。硬件侧必做项见 NOISE.md。
 * =========================================================================== */
static const int8_t TX_QUARTER_DBM[4] = { 8, 34, 52, 78 };  /* 2 / 8.5 / 13 / 19.5 dBm */

/* ★ STA 是否「必须保住在线」★
 * 网络电台、对时未完成、或用户选了保持/热点策略 → 是。
 * 只有 WIFI_RADIO 策略下 FM/AM 且对时已完成时才算「可以放松」，
 * 而那种情况 need_on() 马上就会把 WiFi 整个关掉，降功率其实没有意义。 */
static bool sta_needs_stability() {
  return (cfg.wifiMode != WIFI_RADIO) || (app.mode == MODE_NET) || !s_timeDone;
}

/* ★ 稳定优先的生效 TX 档（§8.31）★
 *  - 关低噪声                     → 满功率 19.5 dBm
 *  - 需要 STA 在线                → 不低于 WIFI_TX_STABLE_FLOOR (13 dBm)
 *  - FM/AM 且 WiFi 马上要关       → 允许再降一档，但绝对不低于 8.5 dBm
 * 把 WIFI_TX_STABLE_FLOOR / WIFI_TX_MIN_ONLINE 都改成 0 可回到旧版激进降功率。 */
static uint8_t effective_tx_level(bool fmAmQuiet) {
  uint8_t lvl = cfg.wifiTxLevel > 3 ? WIFI_TX_DEFAULT_LEVEL : cfg.wifiTxLevel;
  if (!cfg.wifiLowNoise) return 3;                 /* 关低噪声 = 满功率 */
  bool stable = !fmAmQuiet || sta_needs_stability();
  uint8_t floor = stable ? (uint8_t)WIFI_TX_STABLE_FLOOR : (uint8_t)WIFI_TX_MIN_ONLINE;
  if (lvl < floor) lvl = floor;
  if (!stable && lvl > (uint8_t)WIFI_TX_MIN_ONLINE) lvl--;
  return lvl > 3 ? 3 : lvl;
}

const char* wifi_mgr_tx_level_name() {
  static const char* n[4] = { "2dBm", "8.5dBm", "13dBm", "19.5dBm" };
  /* ★ 显示「当前生效档」而不是 NVS 里存的配置档：老设备 NVS 里是 8.5，
   * 但运行时保底会抬到 13，日志/WEB 说 8.5 会误导排查。 */
  return n[effective_tx_level(app.mode != MODE_NET)];
}

/* effective=true 时按当前模式再降一档（FM/AM 用） */
static void apply_low_noise_inner(bool fmAmQuiet) {
  if (!s_on) return;
  bool low = cfg.wifiLowNoise;

  /* ① modem sleep：低噪声时关闭；关闭低噪声时恢复最小 modem sleep。
   * 关 modem sleep 对「周期掉线」同样是最有效的一招，默认低噪声=true 即生效。 */
  if (low) esp_wifi_set_ps(WIFI_PS_NONE);
  else     esp_wifi_set_ps(WIFI_PS_MIN_MODEM);

  /* ② TX 功率：走稳定优先的保底规则，避免弱信号触发 201/205 掉线 */
  uint8_t lvl = effective_tx_level(fmAmQuiet);
  if ((int8_t)lvl != s_txEff) {
    esp_wifi_set_max_tx_power(TX_QUARTER_DBM[lvl]);
    s_txEff = (int8_t)lvl;
  }

  /* ③ AP beacon：旧版 300/500 TU 会让连热点的客户端判定 AP 消失。
   * 收到 150 / 200 TU，兼顾低噪声与客户端保活。 */
  uint16_t beacon = !low ? WIFI_BEACON_DEFAULT_TU
                         : (fmAmQuiet ? WIFI_BEACON_FMAM_TU : WIFI_BEACON_LOW_TU);
  if (s_ap && beacon != s_beaconEff) {
    wifi_config_t conf = {};
    if (esp_wifi_get_config(WIFI_IF_AP, &conf) == 0 /* ESP_OK */ &&
        (conf.ap.ssid_len > 0 || conf.ap.ssid[0] != 0)) {
      /* 只改 beacon_interval，其它字段原样回写。
       * 读回为空时不写，避免把 SSID/密码冲掉导致热点消失。 */
      conf.ap.beacon_interval = beacon;
      esp_wifi_set_config(WIFI_IF_AP, &conf);
      s_beaconEff = beacon;
    }
  }
}

void wifi_mgr_apply_low_noise() {
  /* 供 settings_apply() 调用：按当前 UI 模式决定是否 FM/AM 降档 */
  apply_low_noise_inner(app.mode != MODE_NET);
  if (!cfg.quietLog)
    Serial.printf("[WiFi] 低噪声 %s · 生效 TX %s · modem sleep %s · AP beacon %u TU\n",
                  cfg.wifiLowNoise ? "开" : "关", wifi_mgr_tx_level_name(),
                  cfg.wifiLowNoise ? "关" : "开",
                  (unsigned)(s_beaconEff ? s_beaconEff : WIFI_BEACON_LOW_TU));
}

void wifi_mgr_set_low_noise(bool on) {
  cfg.wifiLowNoise = on;
  settings_save();
  s_txEff = -1; s_beaconEff = 0;           /* 强制重写 */
  wifi_mgr_apply_low_noise();
  Serial.printf("[WiFi] 低噪声模式 -> %s（立即生效并保存）\n", on ? "开" : "关");
}

void wifi_mgr_set_tx_level(uint8_t lvl) {
  if (lvl > 3) lvl = WIFI_TX_DEFAULT_LEVEL;
  cfg.wifiTxLevel = lvl;
  cfg.wifiLowNoise = true;                 /* 选档即默认打开低噪声 */
  settings_save();
  s_txEff = -1;
  wifi_mgr_apply_low_noise();
  Serial.printf("[WiFi] TX 功率档 -> %u（生效 %s，已保存）\n",
                (unsigned)lvl, wifi_mgr_tx_level_name());
}

/* ---------- softAP：§8.58 纯 AP 配网的落点 ---------- */
static void start_softap(int channel) {
  if (s_ap) return;
  /* 纯 AP 不再按 WiFi.channel() 跟随 STA，固定用 AP_CHANNEL（见 config.h）。
   * 仍保留参数与 1..13 钳位，方便现场临时改信道而不动调用点。 */
  if (channel <= 0 || channel > 13) channel = 1;
  /* ★ AP_PASS 为空串 → softAP 以 WIFI_AUTH_OPEN 启动，免密码直连（§8.29）★
   * arduino-esp32 只在 passphrase 非空且 8..63 字节时启用 WPA2；
   * 传 ""/NULL 就是开放网络。保留宏作为唯一配置点。 */
  WiFi.softAP(AP_SSID, AP_PASS, channel);
  delay(100);                 /* 等 softAPIP 就绪 */
  s_ap = true;
  /* AP 起来就启 mDNS（★§8.58 纯 AP 配网下 WiFi.status() 永远不会是
   * WL_CONNECTED，绝不能只在「STA 连上」分支启，否则
   * http://sziradio-s3.local/ 在配网态解析不了★）。 */
  if (!s_mdns && MDNS.begin(MDNS_HOST)) {
    MDNS.addService("http", "tcp", 80);
    s_mdns = true;
  }
  /* ★ AP 起来时补一次低噪声参数（只改 beacon，不碰已生效的 TX / PS）★
   * §8.58 纯 AP 分支先置 s_on=true 再调用本函数，这里必定生效。 */
  if (s_on) {
    s_beaconEff = 0;
    apply_low_noise_inner(app.mode != MODE_NET);
  }
  char apAuth[80];
  if (AP_PASS[0]) snprintf(apAuth, sizeof(apAuth), "密码=%s", AP_PASS);
  else            snprintf(apAuth, sizeof(apAuth), "免密码(开放)");
  Serial.printf("[WEB] 热点 SSID=%s %s 信道=%d → 浏览器打开 http://%s/ （或 http://%s.local/）\n",
                AP_SSID, apAuth, channel, WiFi.softAPIP().toString().c_str(), MDNS_HOST);
}

/* ---------- 显式 begin：单一重连入口，绝不碰 AP / mDNS ---------- */
static void sta_begin_now(uint32_t now, const char* tag) {
  /* ★ 用 WiFi.begin(ssid, pass) 而不是 WiFi.reconnect() ★
   * persistent(false) 下 reconnect() 依赖内部缓存的 sta 配置，某些
   * arduino-esp32 版本直接返回失败；begin() 每次都重新写配置最可靠。
   * 它只操作 STA 接口，不会重建 softAP、不会停 mDNS、不会丢 WEB 连接。 */
  WiFi.begin(s_ssid.c_str(), s_pass.c_str());
  s_beginAt = now;
  s_beginPending = true;
  s_upSince = 0;
  s_downSince = 0;
  s_upCandidate = false;
  s_downCandidate = false;
  s_diag.reconnects++;
  Serial.printf("[WiFi] %s · 显式 begin(%s) · 次数 %lu\n",
                tag, s_ssid.c_str(), (unsigned long)s_diag.reconnects);
}

static void schedule_backoff(uint32_t now) {
  s_failStreak++;
  s_diag.failStreak = s_failStreak;
  /* 25s → 50s → 60s 封顶；加一点抖动避免多台设备同频重连 */
  s_backoffMs = (s_backoffMs >= WIFI_BACKOFF_MAX_MS / 2)
                  ? WIFI_BACKOFF_MAX_MS : s_backoffMs * 2;
  uint32_t jitter = now % WIFI_BACKOFF_JITTER_MS;
  s_nextRetryAt = now + s_backoffMs + jitter;
  s_diag.backoffMs = s_backoffMs;
}

static void start_wifi() {
  if (s_on) return;
  WiFi.persistent(false);
  /* 底层自动重连是主通道：断开事件里由协议栈立刻 esp_wifi_connect()，
   * 比应用层 15s 轮询快得多。★纯 AP 配网态下 STA 接口不存在，此项不生效★。 */
  WiFi.setAutoReconnect(true);
  WiFi.setHostname(MDNS_HOST);

  uint32_t now = millis();
  s_ap    = false;
  s_apOnly = ap_only();

  /* =====================================================================
   * ★§8.58：热点策略 = 纯 AP 配网，只发射热点★
   * 不 WiFi.begin()、不看 WiFi.channel()、不等 STA、不跑连接状态机。
   * 先置 s_on=true 再 start_softap()，让里面的低噪声补写立即生效。
   * ===================================================================== */
  if (s_apOnly) {
    WiFi.mode(WIFI_MODE_AP);
    s_on = true;
    start_softap(AP_CHANNEL);          /* 立即放热点，不等任何人 */
    s_connected = false;
    s_upSince = 0;       s_downSince = 0;
    s_upCandidate = false; s_downCandidate = false;
    s_disconnectedAt = now;
    s_nextRetryAt = 0;                /* ★纯 AP 下无 STA 可重连★ */
    s_beginPending = false;
    s_backoffMs = WIFI_BACKOFF_FIRST_MS;
    s_failStreak = 0;
    s_diag.backoffMs = 0;
    s_diag.failStreak = 0;
    s_diag.upSince = 0;
    Serial.printf("[WiFi] 启动 模式=热点 · ★纯 AP 配网★（STA 关闭 · 不连接 · 不对时）· 热点 %s 信道=%d · 浏览器 http://192.168.4.1 或 http://%s.local/\n",
                  AP_SSID, AP_CHANNEL, MDNS_HOST);
    s_txEff = -1; s_beaconEff = 0;
    apply_low_noise_inner(app.mode != MODE_NET);
    return;
  }

  /* WIFI_KEEP / WIFI_RADIO：纯 STA 连已保存的外部 WiFi，★绝不发射热点★ */
  WiFi.mode(WIFI_STA);
  if (s_ssid.length() > 0) {
    WiFi.begin(s_ssid.c_str(), s_pass.c_str());
    s_beginAt = now;
    s_beginPending = true;
  }
  s_on = true;
  s_connected = false;
  s_upSince = 0;
  s_downSince = 0;
  s_upCandidate = false;
  s_downCandidate = false;
  s_disconnectedAt = now;
  s_nextRetryAt = s_ssid.length() ? (now + WIFI_CONNECT_TIMEOUT_MS) : 0;
  s_backoffMs = WIFI_BACKOFF_FIRST_MS;
  s_failStreak = 0;
  s_diag.backoffMs = 0;
  s_diag.failStreak = 0;
  s_diag.upSince = 0;

  Serial.printf("[WiFi] 启动 模式=%s STA_SSID=%s AP=off 自动重连=开\n",
                wifi_mode_name(cfg.wifiMode),
                s_ssid.length() ? s_ssid.c_str() : "(未配置)");
  /* ★ 低噪声参数必须在 s_on=true 之后、WiFi 完全起来后写入 ★ */
  s_txEff = -1; s_beaconEff = 0;
  apply_low_noise_inner(app.mode != MODE_NET);
  Serial.printf("[WiFi] 低噪声 %s · 生效 TX %s · modem sleep %s · AP beacon %u TU · 串口静默 %s\n",
                cfg.wifiLowNoise ? "开" : "关", wifi_mgr_tx_level_name(),
                cfg.wifiLowNoise ? "关" : "开",
                (unsigned)(s_beaconEff ? s_beaconEff : WIFI_BEACON_LOW_TU),
                cfg.quietLog ? "开" : "关");
}

static void stop_wifi() {
  if (!s_on) return;
  if (s_mdns) { MDNS.end(); s_mdns = false; }
  WiFi.disconnect(true);
  if (s_ap) WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  s_on = false;
  s_connected = false;
  s_ap = false;
  s_apOnly = false;
  s_beginPending = false;
  s_upSince = s_downSince = s_disconnectedAt = s_nextRetryAt = 0;
  s_upCandidate = s_downCandidate = false;
  s_scanGraceUntil = 0;
  s_txEff = -1; s_beaconEff = 0;
  s_diag.upSince = 0;
  Serial.println("[WiFi] 已关闭（收音模式 · FM/AM 对时完成）→ RF 噪声源消失，脉冲音应随之消失");
  /* ★§8.58：纯 AP 配网态 need_on() 恒 true，不会走到这里★ */
}

void wifi_mgr_begin() {
  settings_get_wifi(s_ssid, s_pass);
  s_diag.lastDropStatus = -1;      /* -1 = 开机以来从未确认掉线（WEB 显示「—」） */
  if (need_on()) start_wifi();
}

void wifi_mgr_loop() {
  if (!need_on()) {
    if (s_on) stop_wifi();
    return;
  }
  if (!s_on) { start_wifi(); return; }

  /* ★§8.58 纯 AP 配网态：STA 接口不存在，整段连接状态机全部跳过★
   * s_connected 恒 false → 状态栏恒三色呼吸、IP 行恒 192.168.4.1；
   * 掉线 / 兜底重连 / 对时 / SNTP 计数都不增长，也不会去连外部 WiFi。
   * 切回「保持 / 收音」由 wifi_mgr_set_mode() 重建接口形态，本分支不再进入。 */
  if (s_apOnly) return;

  uint32_t now = millis();
  /* 扫描宽限期：scanNetworks() 会逐信道跳频，期间 status 瞬时抖动是正常现象，
   * 既不算上线也不算掉线，更不触发兜底重连。 */
  bool inGrace = before(now, s_scanGraceUntil);
  int  wl = WiFi.status();
  bool conn = (wl == WL_CONNECTED);

  if (!inGrace) {
    if (conn) {
      s_downSince = 0;
      s_downCandidate = false;
      if (!s_connected) {
        if (!s_upCandidate) { s_upCandidate = true; s_upSince = now; }
        if (elapsed(now, s_upSince, WIFI_UP_CONFIRM_MS)) {
          /* ★ 确认上线：清退避、起 mDNS、对时，一次连接只做一次 ★ */
          s_connected = true;
          s_upCandidate = false;
          s_downCandidate = false;
          s_beginPending = false;
          s_failStreak = 0;
          s_backoffMs = WIFI_BACKOFF_FIRST_MS;
          s_nextRetryAt = 0;
          s_disconnectedAt = 0;
          s_diag.upSince = now;
          s_diag.backoffMs = 0;
          s_diag.failStreak = 0;
          if (!s_mdns && MDNS.begin(MDNS_HOST)) {
            MDNS.addService("http", "tcp", 80);
            s_mdns = true;
          }
          sync_tz();
          Serial.printf("[WiFi] 已连接 %s · %s · RSSI %d\n",
                        WiFi.localIP().toString().c_str(),
                        s_ap ? WiFi.softAPIP().toString().c_str() : "",
                        WiFi.RSSI());
        }
      }
    } else {
      s_upSince = 0;
      s_upCandidate = false;
      if (s_connected) {
        /* ★ 去抖：连续 WIFI_DROP_CONFIRM_MS 未连上才认定真掉线 ★ */
        if (!s_downCandidate) {
          s_downCandidate = true;
          s_downSince = now;
          s_diag.lastDropStatus = wl;
        }
        if (elapsed(now, s_downSince, WIFI_DROP_CONFIRM_MS)) {
          s_connected = false;
          s_downCandidate = false;
          s_downSince = 0;
          s_diag.drops++;
          s_diag.lastDropAt = now;
          s_diag.upSince = 0;
          s_disconnectedAt = now;
          s_beginPending = false;
          /* 先给底层自动重连 WIFI_WATCHDOG_MS，应用层不抢 */
          s_nextRetryAt = now + WIFI_WATCHDOG_MS;
          Serial.printf("[WiFi] 掉线 status=%d RSSI=%d · 已连续确认 %lums · 底层自动重连中\n",
                        wl, WiFi.RSSI(), (unsigned long)WIFI_DROP_CONFIRM_MS);
        }
      }
    }
  }

  /* §8.58：纯 AP 立即放热点，不再需要「等 STA 连上 / 8s 兜底」。
   * 这段历史逻辑已删除，配网页面开机即可访问。 */

  /* ★ 应用层看门狗：只有底层自动重连也接不回时才显式 begin()，且按退避 ★ */
  if (!s_connected && s_ssid.length() > 0 && s_nextRetryAt != 0 &&
      !before(now, s_nextRetryAt)) {
    sta_begin_now(now, "看门狗兜底重连");
    schedule_backoff(now);
    Serial.printf("[WiFi] 连续失败 %u 次 · 下次退避 %lus\n",
                  (unsigned)s_failStreak, (unsigned long)(s_backoffMs / 1000));
  }

  /* SNTP 对时（收音模式 FM/AM 对时成功后由 need_on() 自动关 WiFi） */
  if (!s_timeDone && conn && elapsed(now, s_lastClockTry, 1000UL)) {
    s_lastClockTry = now;
    struct tm ti;
    if (getLocalTime(&ti, 0) && ti.tm_year > 120) {
      s_timeDone = true;
      Serial.printf("[SNTP] 对时完成 %04d-%02d-%02d %02d:%02d\n",
                    ti.tm_year + 1900, ti.tm_mon + 1, ti.tm_mday, ti.tm_hour, ti.tm_min);
    }
  }
}

void wifi_mgr_set_mode(WifiMode m) {
  bool wasOn = need_on();
  cfg.wifiMode = m;
  app.wifiMode = m;
  bool nowOn = need_on();
  settings_save();

  if (!wasOn && nowOn) {
    start_wifi();
  } else if (wasOn && !nowOn) {
    stop_wifi();
  } else if (wasOn && nowOn) {
    /* 前后都需要在线但 WiFi 还没起来（首次开机 / 刚从关机恢复）→ 正常启动 */
    if (!s_on) { start_wifi(); }
    else {
      /* ★§8.58：策略切换 = 接口形态切换★
       * 进 WIFI_AP  → 停 STA、只留纯 AP 热点（保留 NVS 凭据 / mDNS / WEB）
       * 出 WIFI_AP  → 关热点、启 STA、用已存凭据连外部 WiFi
       * KEEP ↔ RADIO 形态都是纯 STA，不重建任何接口，只重算低噪声参数。
       * 全程不整栈 stop→start，mDNS 与正在配网的手机连接不被拆掉。 */
      bool wantApOnly = ap_only();
      if (wantApOnly != s_apOnly) {
        uint32_t now = millis();
        if (wantApOnly) {
          WiFi.disconnect(false);         /* 停 STA 连接，不擦已存凭据 */
          WiFi.mode(WIFI_MODE_AP);
          s_apOnly = true;
          if (!s_ap) start_softap(AP_CHANNEL);
          s_connected = false;
          s_upSince = 0;       s_downSince = 0;
          s_upCandidate = false; s_downCandidate = false;
          s_beginPending = false;
          s_nextRetryAt = 0;             /* 纯 AP 下无 STA 重连 */
          s_disconnectedAt = now;
          s_backoffMs = WIFI_BACKOFF_FIRST_MS;
          s_failStreak = 0;
          s_diag.backoffMs = 0;
          s_diag.failStreak = 0;
          s_diag.upSince = 0;
          Serial.printf("[WiFi] 进入★纯 AP 配网★：STA 已停 · 只发射 %s · 凭据保留，切回保持/收音后连接\\n",
                        AP_SSID);
        } else {
          if (s_ap) { WiFi.softAPdisconnect(true); s_ap = false; }
          WiFi.mode(WIFI_STA);
          s_apOnly = false;
          s_connected = false;
          s_upSince = 0;       s_downSince = 0;
          s_upCandidate = false; s_downCandidate = false;
          s_disconnectedAt = now;
          s_backoffMs = WIFI_BACKOFF_FIRST_MS;
          s_failStreak = 0;
          s_diag.backoffMs = 0;
          s_diag.failStreak = 0;
          s_diag.upSince = 0;
          if (s_ssid.length() > 0) {
            WiFi.begin(s_ssid.c_str(), s_pass.c_str());
            s_beginAt = now;
            s_beginPending = true;
            s_nextRetryAt = now + WIFI_CONNECT_TIMEOUT_MS;
          } else {
            s_beginPending = false;
            s_nextRetryAt = 0;
          }
          Serial.printf("[WiFi] 退出纯 AP 配网：热点已关 · STA 连接 %s\\n",
                        s_ssid.length() ? s_ssid.c_str() : "(未配置)");
        }
        /* 接口形态切换可能让 status 瞬断，重置去抖并给一段宽限 */
        s_scanGraceUntil = millis() + WIFI_SCAN_GRACE_MS;
      }
      apply_low_noise_inner(app.mode != MODE_NET);
    }
  }
  Serial.printf("[WiFi] 策略切换：%s（%s）· 接口 %s\\n",
                wifi_mode_name(m), (wasOn != nowOn) ? "整栈" : "局部",
                wifi_mgr_if_name());
}

void wifi_mgr_on_mode_changed(RadioMode m) {
  /* ★§8.58：纯 AP 配网态 need_on() 恒 true，切 FM/AM/网络电台都不会关热点★ */
  if (need_on()) { if (!s_on) start_wifi(); }
  else if (s_on) stop_wifi();
  /* ★ FM/AM 不依赖网络流，按新的稳定优先规则重算 TX 与 beacon。
   * 切回网络电台恢复保底 13 dBm。WEB 仍在线，只是 RF 尖峰更小。 */
  if (s_on) apply_low_noise_inner(m != MODE_NET);
}

const WifiDiag& wifi_mgr_diag() { return s_diag; }
uint32_t wifi_mgr_up_ms() {
  if (!s_connected) return 0;
  return millis() - s_diag.upSince;
}

bool wifi_mgr_force_reconnect() {
  /* ★§8.58：纯 AP 配网态没有 STA 接口，WEB「立即重连」应明确拒绝★ */
  if (!s_on || s_apOnly || s_ssid.length() == 0) return false;
  uint32_t now = millis();
  sta_begin_now(now, "手动立即重连");
  s_connected = false;
  s_upCandidate = false;
  s_downCandidate = false;
  s_diag.upSince = 0;
  s_disconnectedAt = now;
  s_backoffMs = WIFI_BACKOFF_FIRST_MS;      /* 手动重试重置退避 */
  s_failStreak = 0;
  s_diag.failStreak = 0;
  s_diag.backoffMs = 0;
  s_nextRetryAt = now + WIFI_WATCHDOG_MS;  /* 依旧先给底层自动重连时间 */
  s_scanGraceUntil = 0;
  return true;
}

bool wifi_mgr_is_on()        { return s_on; }
bool wifi_mgr_is_connected() { return s_connected; }
bool wifi_mgr_is_ap_only()   { return s_on && s_apOnly; }
bool wifi_mgr_is_ap_active() { return s_ap; }
const char* wifi_mgr_if_name() {
  if (!s_on) return "关闭";
  return s_apOnly ? "纯AP" : "STA";
}
int  wifi_mgr_rssi()         { return s_connected ? WiFi.RSSI() : 0; }

String wifi_mgr_ip() {
  /* 纯 AP 配网恒返回 softAPIP（192.168.4.1）；STA 形态才返回 localIP */
  if (s_apOnly || s_ap) return WiFi.softAPIP().toString();
  if (s_connected) return WiFi.localIP().toString();
  return String("0.0.0.0");
}

static String json_escape(const String& in) {
  String out;
  out.reserve(in.length() + 4);
  for (size_t i = 0; i < in.length(); i++) {
    char c = in[i];
    if (c == '"' || c == '\\') { out += '\\'; out += c; }
    else if ((uint8_t)c < 0x20) { char t[7]; snprintf(t, sizeof(t), "\\u%04x", c); out += t; }
    else out += c;
  }
  return out;
}

String wifi_mgr_scan_json() {
  uint32_t now = millis();
  /* ★ 扫描节流：同步扫 13 个信道要逐信道跳频，狂点「搜索附近网络」会把
   * 连接一次次打断。5s 内直接返回缓存，既不打断 STA 也不阻塞 loop。 */
  if (s_scanCacheValid && s_lastScanAt != 0 &&
      (uint32_t)(now - s_lastScanAt) < WIFI_SCAN_MIN_INTERVAL_MS) {
    s_diag.scanThrottles++;
    return s_scanCache;
  }
  bool wasOff = !s_on;
  /* ★§8.58 纯 AP 下扫描附近信号★：ESP-IDF 的 scan 需要 STA 接收接口，
   * 临时切 WIFI_MODE_APSTA，但★绝不 WiFi.begin()、不连接、不发射★；
   * 热点继续在 AP_CHANNEL 发射，扫完立刻恢复 WIFI_MODE_AP。
   * 这是整机唯一短暂出现 APSTA 的窗口，稳态始终「只发射热点」。 */
  bool wasApOnly = s_apOnly;
  if (wasOff) { WiFi.mode(WIFI_MODE_STA); delay(120); }
  else if (wasApOnly) { WiFi.mode(WIFI_MODE_APSTA); }
  s_scanGraceUntil = now + WIFI_SCAN_GRACE_MS;
  int n = WiFi.scanNetworks(false, true);
  if (n < 0) n = 0;
  String out = "[";
  for (int i = 0; i < n && i < 16; i++) {
    if (i) out += ",";
    out += "{\"ssid\":\"" + json_escape(WiFi.SSID(i)) + "\"";
    out += ",\"rssi\":" + String(WiFi.RSSI(i));
    out += ",\"enc\":" + String(WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "false" : "true");
    out += "}";
  }
  out += "]";
  WiFi.scanDelete();
  if (wasOff) WiFi.mode(WIFI_MODE_NULL);
  else if (wasApOnly) WiFi.mode(WIFI_MODE_AP);   /* ★恢复纯 AP，STA 接口关闭★ */
  s_lastScanAt = millis();
  s_scanCache = out;
  s_scanCacheValid = true;
  if (!wasOff) {
    /* 扫描结束后把去抖清零、再续一段宽限，交给底层自动重连接回，
     * 不让这次人为跳频被记成一次「掉线」。 */
    s_downSince = 0;
    s_downCandidate = false;
    s_scanGraceUntil = s_lastScanAt + WIFI_SCAN_GRACE_MS;
  }
  return out;
}

bool wifi_mgr_save(const char* ssid, const char* pass) {
  if (!ssid || !ssid[0]) return false;
  settings_save_wifi(ssid, pass ? pass : "");
  s_ssid = String(ssid);
  s_pass = String(pass ? pass : "");
  if (!s_on) { start_wifi(); return true; }
  /* ★§8.58：纯 AP 配网态只写 NVS，不启 STA、不重连、不踢手机★
   * 用户点「保存并连接」后由 WEB 再发 wifimode=keep/radio 切回 STA 形态，
   * 那时才用新凭据连接；若策略仍选「热点」，就继续留在配网态。 */
  if (ap_only()) {
    Serial.printf("[WiFi] 配网已保存 %s · 仍保持纯 AP 配网（STA 关闭）· 切到「保持/收音」后自动连接\n",
                  s_ssid.c_str());
    return true;
  }
  /* ★ 只重连 STA：保留 softAP / mDNS / WEB，不再整栈 stop→start（§8.31）★
   * 旧版保存配网会把热点一起拆掉，手机正在配网页面上就被踢下线。 */
  uint32_t now = millis();
  sta_begin_now(now, "保存配网后重连");
  s_connected = false;
  s_upCandidate = false;
  s_downCandidate = false;
  s_diag.upSince = 0;
  s_disconnectedAt = now;
  s_nextRetryAt = now + WIFI_CONNECT_TIMEOUT_MS;
  s_backoffMs = WIFI_BACKOFF_FIRST_MS;
  s_failStreak = 0;
  s_diag.failStreak = 0;
  s_diag.backoffMs = 0;
  s_scanGraceUntil = 0;
  return true;
}
