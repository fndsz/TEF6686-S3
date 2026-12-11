#include "web.h"
#include "web_page.h"
#include "app_state.h"
#include "settings.h"
#include "wifi_mgr.h"
#include "tef6686.h"
#include "stations.h"
#include "net_audio.h"
#include "fm_presets.h"
#include "fm_scan.h"
#include "statusbar.h"    /* ★§8.49 WiFi 图标动效回显★ */
#include "rds_ps.h"       /* ★§8.50 RDS 占位归一化★ */
#include "screen_sleep.h"  /* ★§8.53 息屏状态回显★ */
#include <WebServer.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

extern char g_last_cmd_report[256];

static WebServer server(80);

static String jstr(const char* s) {
  String out = "\"";
  for (const char* p = s ? s : ""; *p; p++) {
    if (*p == '"' || *p == '\\') { out += '\\'; out += *p; }
    else if ((uint8_t)*p < 0x20) { char t[8]; snprintf(t, sizeof(t), "\\u%04x", *p); out += t; }
    else out += *p;
  }
  out += "\"";
  return out;
}

static String status_json() {
  char freqText[96];   /* 与 app.netPs 同步：CSV 长台名不在状态 JSON 里被截断 */
  uint32_t f = app_current_freq_khz();
  if (app.mode == MODE_FM)
    snprintf(freqText, sizeof(freqText), "%lu.%02lu",
             (unsigned long)(f / 1000), (unsigned long)((f % 1000) / 10));
  else if (app.mode == MODE_AM)
    snprintf(freqText, sizeof(freqText), "%lu", (unsigned long)f);
  else
    snprintf(freqText, sizeof(freqText), "%s", app.netPs);

  String j = "{";
  j += "\"fw\":" + jstr(TRIRADIO_VERSION);
  j += ",\"mode\":" + jstr(mode_name(app.mode));
  j += ",\"freqKhz\":" + String(f);
  j += ",\"freq\":" + jstr(freqText);
  j += ",\"station\":" + jstr(app.netPs);
  j += ",\"band\":" + jstr(app.mode == MODE_NET ? "网络" : band_name(app.amBand));
  j += ",\"step\":" + String(app_current_step_khz());
  j += ",\"signal\":" + String((int)app.signalDbuV);
  j += ",\"stereo\":" + String(app.stereo ? "true" : "false");
  j += ",\"volume\":" + String(app.volume);
  j += ",\"muted\":" + String(app.muted ? "true" : "false");
  /* ★§8.50 归一化：旧设备残留的截断占位也回显完整 6 字★ */
  j += ",\"rds\":" + jstr(app.mode == MODE_FM ? rds_ps_normalize(app.rdsPs) : "");
  j += ",\"rdsWaitShow\":" + String(cfg.rdsWaitShow ? "true" : "false");
  j += ",\"netIndex\":" + String(app.netIndex);
  j += ",\"netPlaying\":" + String(app.netPlaying ? "true" : "false");
  j += ",\"netTitle\":" + jstr(app.netTitle);
  /* ★ StreamTitle 诊断（§8.27）：一眼区分「库没发事件」与「取错字段」★ */
  {
    const NetIcyDiag& d = net_audio_icy_diag();
    j += ",\"icyRx\":" + String(d.rx);
    j += ",\"icyTitles\":" + String(d.titles);
    j += ",\"icyEvent\":" + jstr(d.lastEvent);
    j += ",\"icyRaw\":" + jstr(d.lastRaw);
    j += ",\"icySource\":" + jstr(d.source);
    j += ",\"icyPriority\":" + String((unsigned)d.priority);
    j += ",\"icyAgeMs\":" + String(millis() - d.lastAt);
  }
  j += ",\"netBuffer\":" + String(app.netBufferPct);
  j += ",\"netBitrate\":" + String(app.netBitrate);
  j += ",\"netSampleRate\":" + String(app.netSampleRate);
  j += ",\"netCodec\":" + jstr(app.netCodec);
  j += ",\"netElapsed\":" + String(app.netElapsed);
  j += ",\"wifiMode\":" + jstr(wifi_mode_name(app.wifiMode));
  j += ",\"wifiOn\":" + String(app.wifiOn ? "true" : "false");
  j += ",\"wifiConnected\":" + String(app.wifiConnected ? "true" : "false");
  /* ★§8.58：接口形态回显，WEB 配网页据此提示「纯 AP 不连接」★ */
  j += ",\"wifiApOnly\":" + String(wifi_mgr_is_ap_only() ? "true" : "false");
  j += ",\"wifiApActive\":" + String(wifi_mgr_is_ap_active() ? "true" : "false");
  j += ",\"wifiIfMode\":" + jstr(wifi_mgr_if_name());
  j += ",\"wifiApChannel\":" + String((int)AP_CHANNEL);
  /* ★§8.49 屏上 WiFi 图标动效：热点模式呼吸 / 连接上常亮，WEB 每秒可读★ */
  j += ",\"wifiMotion\":" + jstr(sb_wifi_motion_name(app.wifiConnected, app.wifiMode));
  j += ",\"wifiIconOpa\":" + String((unsigned)sb_wifi_opa(app.wifiConnected, app.wifiMode, millis()));
  /* ★§8.54：屏上 WiFi 图标实际颜色（与 ui.cpp 共用统一决策）+ 热点三色★
   * 热点呼吸态下 wifiIconColor 会跟着 2s 一次的三色循环变化，
   * wifiApColorIndex / Name / wifiTriBreath 让 WEB 每秒读得到当前档。 */
  {
    uint32_t now = millis();
    uint32_t wc = sb_wifi_display_color(app.wifiConnected, app.wifiMode,
                                        app.wifiRssi, sb_badge_color(app.mode),
                                        now);
    char hex[16];
    snprintf(hex, sizeof(hex), "#%06X", (unsigned)(wc & 0xFFFFFFu));
    j += ",\"wifiIconColor\":" + jstr(hex);
    j += ",\"badgeColor\":" + jstr(mode_name(app.mode));
    j += ",\"wifiSignal\":" + jstr(sb_wifi_color_name(app.wifiConnected, app.wifiRssi));
    j += ",\"wifiTriBreath\":" +
         String(sb_wifi_motion(app.wifiConnected, app.wifiMode) ==
                SB_WIFI_MOTION_BREATH ? "true" : "false");
    j += ",\"wifiApColorIndex\":" +
         String((unsigned)sb_wifi_ap_color_index(now));
    j += ",\"wifiApColorName\":" + jstr(sb_wifi_ap_color_name(now));
  }
  j += ",\"rssi\":" + String(app.wifiRssi);
  j += ",\"ip\":" + jstr(app.ipStr);
  j += ",\"clock\":" + jstr(app.clockStr);
  j += ",\"brightness\":" + String(cfg.brightness);
  j += ",\"volumeMax\":" + String(VOLUME_MAX);
  /* ★ 100% 显示 MAX，与屏上底栏 / volget 共用 volume_label()（§8.28）★ */
  char vlab[16]; volume_label(app.volume, vlab, sizeof(vlab));
  j += ",\"volumeText\":" + jstr(vlab);
  j += ",\"volumeDb\":" + String((int)volume_to_tef_db(cfg.volume, cfg.fmAttenDb, cfg.volCurve));
  j += ",\"volumeTargetDb\":" + String((int)volume_to_db(cfg.volume, cfg.volCurve));
  /* ★§8.41：netVolumeSteps 现在写的是「等效增益 gain」，不再是屏显刻度 v★ */
  j += ",\"netVolumeSteps\":" + String((unsigned)volume_gain(cfg.volume, cfg.volCurve));
  j += ",\"volumeGain\":" + String((unsigned)volume_gain(cfg.volume, cfg.volCurve));
  j += ",\"volCurve\":" + String((unsigned)cfg.volCurve);
  j += ",\"volCurveName\":" + jstr(volume_curve_name(cfg.volCurve));
  j += ",\"fmAttenDb\":" + String((unsigned)cfg.fmAttenDb);
  j += ",\"wifiLowNoise\":" + String(cfg.wifiLowNoise ? "true" : "false");
  j += ",\"wifiTxLevel\":" + String((unsigned)cfg.wifiTxLevel);
  j += ",\"wifiTxName\":" + jstr(wifi_mgr_tx_level_name());
  /* ★§8.33 FM 预置台 / 全局搜台诊断字段（不改动任何既有字段）★ */
  j += ",\"fmPresetCount\":" + String((unsigned)app.fmPresetCount);
  j += ",\"fmPresetIndex\":" + String((int)app.fmPresetIndex);
  j += ",\"fmPresetName\":" + jstr(app.fmPresetName);
  j += ",\"fmPresetFreqKhz\":" + String(app.fmPresetFreqKhz);
  j += ",\"fmScanActive\":" + String(app.fmScanActive ? "true" : "false");
  j += ",\"fmScanPct\":" + String((unsigned)app.fmScanPct);
  j += ",\"fmScanFound\":" + String((unsigned)app.fmScanFound);
  j += ",\"fmScanFreqKhz\":" + String(app.fmScanFreqKhz);
  j += ",\"fmScanThreshold\":" + String((unsigned)(fm_scan_threshold_dbuV_x10() / 10));
  j += ",\"fmCsvBytes\":" + String((unsigned)fm_presets_csv_bytes());
  j += ",\"fmSaved\":" + String(fm_presets_last_saved() ? "true" : "false");
  j += ",\"fmVerified\":" + String(fm_presets_last_verified() ? "true" : "false");
  j += ",\"fmStorage\":" + jstr(fm_presets_storage_name());
  /* ★ 连接稳定性诊断（§8.31）★ 新增字段，不改动任何既有字段，
   * 用来一眼区分「真掉线」/「应用层兜底也接不回」/「只是瞬时抖动」。 */
  {
    const WifiDiag& d = wifi_mgr_diag();
    j += ",\"wifiDrops\":" + String(d.drops);
    j += ",\"wifiReconnects\":" + String(d.reconnects);
    j += ",\"wifiLastDropStatus\":" + String(d.lastDropStatus);
    j += ",\"wifiLastDropAgeMs\":" + String(d.lastDropAt ? millis() - d.lastDropAt : 0);
    j += ",\"wifiUpMs\":" + String(wifi_mgr_up_ms());
    j += ",\"wifiBackoffMs\":" + String(d.backoffMs);
    j += ",\"wifiFailStreak\":" + String((unsigned)d.failStreak);
    j += ",\"wifiScanThrottles\":" + String(d.scanThrottles);
    j += ",\"wifiApDeferred\":" + String(d.apDeferred);
  }
  /* ★§8.42 网络电台流韧性诊断：与「连接稳定性」卡片分开，
   * 一个看 WiFi 链路、一个看 HTTP 流本身，排查时互不混淆。 */
  {
    const NetStabilityDiag& d = net_audio_stability_diag();
    j += ",\"netState\":" + jstr(d.state);
    j += ",\"netLastReason\":" + jstr(d.lastReason);
    j += ",\"netConnects\":" + String(d.connects);
    j += ",\"netAutoRetries\":" + String(d.autoRetries);
    j += ",\"netStalls\":" + String(d.stalls);
    j += ",\"netEof\":" + String(d.eof);
    j += ",\"netInfoErrors\":" + String(d.infoErrors);
    j += ",\"netWifiPauses\":" + String(d.wifiPauses);
    j += ",\"netWifiResumes\":" + String(d.wifiResumes);
    j += ",\"netPlayMs\":" + String(d.playMs);
    j += ",\"netFailStreak\":" + String((unsigned)d.failStreak);
    j += ",\"netBackoffMs\":" + String(d.backoffMs);
    j += ",\"netWantPlay\":" + String(net_audio_want_play() ? "true" : "false");
    j += ",\"netRecovering\":" + String(net_audio_recovering() ? "true" : "false");
    j += ",\"netAutoRec\":" + String(cfg.netAutoRec ? "true" : "false");
  }
  /* ★§8.46 电池采样：屏上状态栏同款数据，WEB 每秒可读★
   * batPct=-1 表示 ADC 未接 / 浮空 / 越界（屏上显示空电池 + "--"）。 */
  {
    char nb[32];
    snprintf(nb, sizeof(nb), "%.2f", (double)app.batVolt);
    j += ",\"batVolt\":" + jstr(nb);
    snprintf(nb, sizeof(nb), "%.2f", (double)cfg.batDiv);
    j += ",\"batDiv\":" + jstr(nb);
    snprintf(nb, sizeof(nb), "%.3f", (double)cfg.batCal);
    j += ",\"batCal\":" + jstr(nb);
    j += ",\"batRaw\":" + String((unsigned)app.batRaw);
    j += ",\"batPct\":" + String(app.batValid ? (int)app.batPct : -1);
    j += ",\"batValid\":" + String(app.batValid ? "true" : "false");
    j += ",\"batLevel\":" + jstr(bat_level_name(bat_level(app.batPct, app.batValid)));
    j += ",\"batGpio\":" + String(PIN_BAT_ADC);
  }
  /* ★§8.53 息屏：屏上设置页与 WEB 共用同一份状态，每秒可读★ */
  {
    char lb[24];
    screen_off_label(cfg.screenOffSec, lb, sizeof(lb));
    j += ",\"screenOffSec\":" + String((unsigned)cfg.screenOffSec);
    j += ",\"screenOffLabel\":" + jstr(lb);
    j += ",\"screenActive\":" + String(screen_sleep_active() ? "true" : "false");
    j += ",\"screenState\":" + jstr(screen_sleep_state_name());
    j += ",\"screenIdleMs\":" + String((unsigned long)screen_sleep_idle_ms());
    j += ",\"screenRemainMs\":" + String((unsigned long)screen_sleep_remaining_ms());
    j += ",\"screenBrightness\":" +
         String((unsigned)(screen_sleep_active() ? 0 : cfg.brightness));
  }
  j += ",\"quietLog\":" + String(cfg.quietLog ? "true" : "false");
  j += ",\"webEnabled\":" + String(cfg.webEnabled ? "true" : "false");
  j += ",\"tefPresent\":" + String(tef_present() ? "true" : "false");
  /* ★§8.47 四项出厂默认回显，WEB 状态行与 defget 一致★ */
  j += ",\"defBrightness\":" + String((unsigned)DEF_BRIGHTNESS);
  j += ",\"defVolume\":" + String((unsigned)VOLUME_DEFAULT);
  j += ",\"defEncReverse\":" + String(DEF_ENC_REVERSE ? "true" : "false");  /* 兼容旧字段 = B */
  /* ★§8.51：A / B 默认分开回显，不再用一个含糊的布尔★ */
  j += ",\"defEncAReverse\":" + String(DEF_ENC_A_REVERSE ? "true" : "false");
  j += ",\"defEncBReverse\":" + String(DEF_ENC_B_REVERSE ? "true" : "false");
  j += ",\"encAReverse\":" + String(cfg.encAReverse ? "true" : "false");
  j += ",\"encBReverse\":" + String(cfg.encBReverse ? "true" : "false");
  j += ",\"workLevel\":" + String(AMP_WORK_LEVEL);
  /* ★§8.45 三模式全静音：状态行每秒带出共用链路结论★ */
  {
    AudioSnapshot a = app_audio_snapshot();
    j += ",\"audioVerdict\":" + jstr(audio_boot_verdict(a));
    j += ",\"audioGpio45\":" + String(a.gpio45);
    j += ",\"audioMuteInvert\":" + String(a.muteInvert ? "true" : "false");
    j += ",\"audioTefActive\":" + String(a.tefActive ? "true" : "false");
    j += ",\"audioTefSoftMute\":" + String(a.tefSoftMute ? "true" : "false");
    j += ",\"audioNetOutputMute\":" + String(a.netOutputMuted ? "true" : "false");
    j += ",\"audioGain\":" + String((unsigned)a.gain);
  }
  j += "}";
  return j;
}

/* ★§8.45 /api/audio：完整音频链路快照 + 判读 + 修复计划。
 * 「三模式都没声音」卡片点「读取全链路」时拉这个接口，不用看串口。 */
static String audio_json() {
  AudioSnapshot s = app_audio_snapshot();
  AudioFixPlan  p = audio_plan_fix(s);
  String j = "{";
  j += "\"verdict\":" + jstr(audio_boot_verdict(s));
  j += ",\"warn\":" + jstr(p.warn);
  j += ",\"suspicious\":" + String(p.suspicious ? "true" : "false");
  j += ",\"muted\":" + String(s.muted ? "true" : "false");
  j += ",\"volume\":" + String((unsigned)s.volume);
  j += ",\"curve\":" + String((unsigned)s.curve);
  j += ",\"gain\":" + String((unsigned)s.gain);
  j += ",\"muteInvert\":" + String(s.muteInvert ? "true" : "false");
  j += ",\"gpio45\":" + String(s.gpio45);
  j += ",\"tefPresent\":" + String(s.tefPresent ? "true" : "false");
  j += ",\"tefInitOk\":" + String(s.tefInitOk ? "true" : "false");
  j += ",\"tefActive\":" + String(s.tefActive ? "true" : "false");
  j += ",\"tefSoftMute\":" + String(s.tefSoftMute ? "true" : "false");
  j += ",\"netWantPlay\":" + String(s.netWantPlay ? "true" : "false");
  j += ",\"netUserMuted\":" + String(s.netUserMuted ? "true" : "false");
  j += ",\"netPrerollMute\":" + String(s.netPrerollMute ? "true" : "false");
  j += ",\"netOutputMuted\":" + String(s.netOutputMuted ? "true" : "false");
  j += ",\"stationCount\":" + String((unsigned)s.stationCount);
  j += ",\"mode\":" + jstr(mode_name(app.mode));
  j += ",\"tefDb\":" + String((int)volume_to_tef_db(s.volume, cfg.fmAttenDb, s.curve));
  j += ",\"i2sSteps\":" + String((unsigned)s.gain);
  j += ",\"fix\":{\"clearMute\":" + String(p.clearMute ? "true" : "false");
  j += ",\"restoreVolume\":" + String(p.restoreVolume ? "true" : "false");
  j += ",\"targetVolume\":" + String((unsigned)p.targetVolume);
  j += ",\"forceUnmuteNet\":" + String(p.forceUnmuteNet ? "true" : "false");
  j += ",\"tefSoftMuteValue\":" + String(p.tefSoftMuteValue ? "true" : "false");
  j += ",\"retune\":" + String(p.retune ? "true" : "false");
  j += ",\"reconnectNet\":" + String(p.reconnectNet ? "true" : "false");
  j += ",\"fixGpio45\":" + String(p.fixGpio45 ? "true" : "false");
  j += ",\"workLevel\":" + String(AMP_WORK_LEVEL);
  j += "}}";
  return j;
}

static String stations_json() {
  String j = "[";
  for (int i = 0; i < station_count; i++) {
    if (i) j += ",";
    j += "{\"i\":" + String(i + 1);
    j += ",\"name\":" + jstr(station_list[i].name);
    j += ",\"url\":" + jstr(station_list[i].url);
    j += "}";
  }
  j += "]";
  return j;
}

static void send_json(const String& body) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json; charset=utf-8", body);
}

static void handle_root() {
  server.send(200, "text/html; charset=utf-8", WEB_PAGE_HTML);
}

static void handle_cmd() {
  String c = server.arg("cmd");
  String v = server.arg("val");
  bool ok;
  /* ★ StreamTitle 自检命令（§8.27）★ 在 app_cmd 之前拦截，不污染状态机。
   * icytest 注入一条假标题，走与真实回调完全相同的解析链路：
   *   屏上变了 → 库/流没给元数据；屏上没变 → 显示链路有问题。
   * icydiag 把诊断计数打到串口 + 回显，手动命令不受 quietLog 约束。 */
  const char* cs = c.c_str();
  if (strcmp(cs, "icytest") == 0) {
    const char* s = v.length() ? v.c_str() : "StreamTitle='Fndsz Radio · 测试曲目';";
    ok = net_audio_icy_inject(s);
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "icytest %s → 当前曲目：%s", ok ? "OK" : "解析失败", app.netTitle);
  } else if (strcmp(cs, "icydiag") == 0) {
    const NetIcyDiag& d = net_audio_icy_diag();
    snprintf(g_last_cmd_report, sizeof(g_last_cmd_report),
             "ICY rx=%u titles=%u last=%s src=%s prio=%u age=%ums raw=[%s]",
             (unsigned)d.rx, (unsigned)d.titles, d.lastEvent, d.source,
             (unsigned)d.priority, (unsigned)(millis() - d.lastAt), d.lastRaw);
    Serial.printf("[ICY] %s\n", g_last_cmd_report);
    ok = true;
  } else {
    ok = app_cmd(c.c_str(), v.c_str());
  }
  String j = "{\"ok\":" + String(ok ? "true" : "false");
  j += ",\"cmd\":" + jstr(c.c_str());
  j += ",\"val\":" + jstr(v.c_str());
  j += ",\"report\":" + jstr(g_last_cmd_report);
  j += ",\"status\":" + status_json() + "}";
  send_json(j);
}

static void handle_settings() {
  if (server.hasArg("bright"))   app_cmd("bright",  server.arg("bright").c_str());
  if (server.hasArg("fmstep"))   app_cmd("fmstep",  server.arg("fmstep").c_str());
  if (server.hasArg("amstep"))   app_cmd("amstep",  server.arg("amstep").c_str());
  if (server.hasArg("enca"))     app_cmd("enca",    server.arg("enca").c_str());
  if (server.hasArg("encb"))     app_cmd("encb",    server.arg("encb").c_str());
  if (server.hasArg("wifimode")) app_cmd("wifimode",server.arg("wifimode").c_str());
  if (server.hasArg("tz"))       app_cmd("tz",      server.arg("tz").c_str());
  if (server.hasArg("web"))      app_cmd("web",     server.arg("web").c_str());
  String j = "{\"brightness\":" + String(cfg.brightness);
  j += ",\"fmStep\":" + String(cfg.fmStepKhz);
  j += ",\"amStep\":[" + String(cfg.amStepKhz[0]) + "," + String(cfg.amStepKhz[1]) + "," + String(cfg.amStepKhz[2]) + "]";
  j += ",\"encAReverse\":" + String(cfg.encAReverse ? "true" : "false");
  j += ",\"encBReverse\":" + String(cfg.encBReverse ? "true" : "false");
  j += ",\"wifiMode\":" + jstr(wifi_mode_name(cfg.wifiMode));
  j += ",\"tz\":" + String(cfg.tzHours);
  j += ",\"webEnabled\":" + String(cfg.webEnabled ? "true" : "false");
  j += "}";
  send_json(j);
}

static void handle_wifi_save() {
  String ssid = server.arg("ssid");
  String pass = server.arg("pass");
  bool ok = wifi_mgr_save(ssid.c_str(), pass.c_str());
  /* ★§8.58：纯 AP 配网态只写 NVS，不启 STA；把这点明确回给前端，
   * 免得 WEB 提示「正在重连」而实际还停在配网态。★ */
  bool apOnly = wifi_mgr_is_ap_only();
  String note = apOnly
    ? "已写入 NVS · 当前★纯 AP 配网★（STA 关闭）不会连接；把连接策略切到「保持/收音」后才连该 WiFi，页面可能随热点关闭而断开"
    : "已保存并触发 STA 重连";
  send_json(String("{\"ok\":") + (ok ? "true" : "false") +
            ",\"apOnly\":" + (apOnly ? "true" : "false") +
            ",\"ifMode\":" + jstr(wifi_mgr_if_name()) +
            ",\"note\":" + jstr(note.c_str()) +
            ",\"ssid\":" + jstr(ssid.c_str()) + "}");
}

/* ===========================================================================
 * ★ 网络电台 CSV 导入 / 导出 / 单台增 / 单台删 / 一键清除 ★
 * 只有 CSV 字节数上限 30K（STATIONS_CSV_MAX），台数不设上限。
 * 导入用 POST body（Content-Type: text/plain），ESP32 WebServer 会把它
 * 放进 arg("plain")；同时兼容 ?csv=… 参数，便于命令行调试。
 * =========================================================================== */
static void after_stations_change() {
  if (station_count == 0) {
    app.netIndex = 0;
    app.netPlaying = false;
    snprintf(app.netPs, sizeof(app.netPs), "%s", "列表为空");
    /* ★ 先清掉上一次连接的曲目优先级与诊断计数 ★
     * 否则旧 PRIO_ICY=3 会挡住新流 evt_name / evt_id3data 的兜底，
     * 重新导入 CSV 后第一台的曲目信息可能被吞掉。 */
    net_audio_icy_reset();
    snprintf(app.netTitle, sizeof(app.netTitle), "%s", "请在 WEB 导入 CSV");
    net_audio_stop();
  } else if (app.netIndex >= station_count) {
    app.netIndex = station_count - 1;
  }
}

static String stations_result(bool ok, const char* report, size_t received = 0) {
  String j = "{\"ok\":" + String(ok ? "true" : "false");
  j += ",\"report\":" + jstr(report);
  j += ",\"count\":" + String((unsigned)station_count);
  j += ",\"bytes\":" + String((unsigned)stations_csv_bytes());
  j += ",\"maxBytes\":" + String((unsigned)STATIONS_CSV_MAX);
  j += ",\"saved\":" + String(stations_last_saved() ? "true" : "false");
  j += ",\"verified\":" + String(stations_last_verified() ? "true" : "false");
  j += ",\"storage\":" + jstr(stations_storage_name());
  j += ",\"path\":" + jstr(stations_persist_path());
  j += ",\"received\":" + String((unsigned)received);
  j += ",\"status\":" + status_json() + "}";
  return j;
}

static void handle_stations_import() {
  char report[256] = {0};
  String body = server.arg("plain");
  if (body.length() == 0) body = server.arg("csv");     /* 兼容 query 调试 */
  size_t len = body.length();

  /* ★ 防「静默截断」★
   * 标准 WebServer 会把 POST body 收进 arg("plain")，大 body 有可能被
   * 底层缓冲限制截断而看起来「导入成功但台数少」。用 Content-Length
   * 与实际收到长度比对，不一致就明确拒绝，不写入半份列表。 */
  String cl = server.header("Content-Length");
  long expect = cl.length() ? atol(cl.c_str()) : 0;
  if (expect > 0 && (size_t)expect != len) {
    snprintf(report, sizeof(report),
             "失败：请求声明 %ld 字节，实际只收到 %u 字节（POST body 被截断）；请重试或改用粘贴内容分批导入",
             expect, (unsigned)len);
    send_json(stations_result(false, report, len));
    return;
  }
  if (len == 0) {
    send_json(stations_result(false, "失败：CSV 内容为空", 0));
    return;
  }
  if (len > STATIONS_CSV_MAX) {
    snprintf(report, sizeof(report),
             "失败：%u 字节超过 30K（%u 字节）上限；台数不受限制，请精简 URL 或拆分文件",
             (unsigned)len, (unsigned)STATIONS_CSV_MAX);
    send_json(stations_result(false, report, len));
    return;
  }
  bool ok = stations_import_csv(body.c_str(), len, report, sizeof(report));
  after_stations_change();
  send_json(stations_result(ok, report, len));
}

static void handle_stations_export() {
  String csv = stations_export_csv();
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("Content-Disposition", "attachment; filename=\"triradio-stations.csv\"");
  server.send(200, "text/csv; charset=utf-8", csv);
}

static void handle_stations_add() {
  char report[256] = {0};
  String name = server.arg("name");
  String url  = server.arg("url");
  bool ok = stations_add(name.c_str(), url.c_str(), report, sizeof(report));
  after_stations_change();
  send_json(stations_result(ok, report));
}

static void handle_stations_remove() {
  char report[256] = {0};
  int idx = atoi(server.arg("idx").c_str());
  bool ok = stations_remove((uint16_t)(idx < 0 ? 0 : idx), report, sizeof(report));
  after_stations_change();
  send_json(stations_result(ok, report));
}

static void handle_stations_clear() {
  char report[256] = {0};
  bool ok = stations_clear(report, sizeof(report));
  after_stations_change();
  send_json(stations_result(ok, report));
}

static void handle_stations_info() {
  String j = "{\"count\":" + String((unsigned)station_count);
  j += ",\"bytes\":" + String((unsigned)stations_csv_bytes());
  j += ",\"maxBytes\":" + String((unsigned)STATIONS_CSV_MAX);
  j += ",\"saved\":" + String(stations_last_saved() ? "true" : "false");
  j += ",\"verified\":" + String(stations_last_verified() ? "true" : "false");
  j += ",\"storage\":" + jstr(stations_storage_name());
  j += ",\"path\":" + jstr(stations_persist_path());
  j += "}";
  send_json(j);
}

/* ===========================================================================
 * ★§8.33 FM 预置台 WEB API ★
 *   /api/fm/presets          列表 JSON [{i,freq,name}]
 *   /api/fm/export           导出 CSV（freq,name，freq 为 MHz 十进制）
 *   /api/fm/import           POST/GET 导入 CSV（body 或 ?csv=）
 *   /api/fm/rename           ?idx=1&name=xxx   ★编辑频率名称★
 *   /api/fm/setfreq          ?idx=1&freq=101.10
 *   /api/fm/add              ?freq=101.10&name=xxx
 *   /api/fm/remove           ?idx=1
 *   /api/fm/clear            清空
 *   /api/fm/info             持久化信息
 *   /api/fm/scan             ?mode=overwrite|append|stop  启动/中止全局搜台
 * =========================================================================== */
static String fm_presets_json() {
  String j = "[";
  const FmPreset* l = fm_presets_list();
  for (uint16_t i = 0; i < fm_presets_count(); i++) {
    if (i) j += ",";
    char f[16];
    snprintf(f, sizeof(f), "%lu.%02lu",
             (unsigned long)(l[i].freqKhz / 1000),
             (unsigned long)((l[i].freqKhz % 1000) / 10));
    j += "{\"i\":" + String((unsigned)(i + 1));
    j += ",\"freqKhz\":" + String(l[i].freqKhz);
    j += ",\"freq\":" + jstr(f);
    j += ",\"name\":" + jstr(l[i].name) + "}";
  }
  j += "]";
  return j;
}

static String fm_result(bool ok, const char* report, size_t received = 0) {
  String j = "{\"ok\":" + String(ok ? "true" : "false");
  j += ",\"report\":" + jstr(report ? report : "");
  j += ",\"count\":" + String((unsigned)fm_presets_count());
  j += ",\"bytes\":" + String((unsigned)fm_presets_csv_bytes());
  j += ",\"maxBytes\":" + String((unsigned)FM_PRESETS_CSV_MAX);
  j += ",\"received\":" + String((unsigned)received);
  j += ",\"saved\":" + String(fm_presets_last_saved() ? "true" : "false");
  j += ",\"verified\":" + String(fm_presets_last_verified() ? "true" : "false");
  j += ",\"storage\":" + jstr(fm_presets_storage_name());
  j += ",\"status\":" + status_json() + "}";
  return j;
}

/* 参数频率：支持 MHz 十进制（101.10）与 kHz 整数（101100） */
static bool parse_freq_arg(const char* s, uint32_t& out) {
  if (!s || !s[0]) return false;
  char* end = nullptr;
  double v = strtod(s, &end);
  if (end == s || v <= 0) return false;
  uint32_t f = (strchr(s, '.') || v < 1000.0)
                 ? (uint32_t)(v * 1000.0 + 0.5) : (uint32_t)v;
  if (f < FM_MIN_KHZ || f > FM_MAX_KHZ) return false;
  out = f;
  return true;
}

static void after_fm_change() { app_fm_sync_presets(); }

static void handle_fm_presets() { send_json(fm_presets_json()); }

static void handle_fm_export() {
  String csv = fm_presets_export_csv();
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("Content-Disposition",
                    "attachment; filename=\"triradio-fm-presets.csv\"");
  server.send(200, "text/csv; charset=utf-8", csv);
}

static void handle_fm_import() {
  char report[256] = {0};
  String body = server.arg("plain");
  if (body.length() == 0) body = server.arg("csv");
  size_t len = body.length();
  String cl = server.header("Content-Length");
  long expect = cl.length() ? atol(cl.c_str()) : 0;
  if (expect > 0 && (size_t)expect != len) {
    snprintf(report, sizeof(report),
             "失败：声明 %ld 字节，实际收到 %u 字节（请求被截断）", expect, (unsigned)len);
    send_json(fm_result(false, report, len)); return;
  }
  if (len == 0) { send_json(fm_result(false, "失败：CSV 内容为空")); return; }
  if (len >= FM_PRESETS_CSV_MAX) {
    snprintf(report, sizeof(report), "失败：%u 字节超过 %u 上限",
             (unsigned)len, (unsigned)FM_PRESETS_CSV_MAX);
    send_json(fm_result(false, report, len)); return;
  }
  bool ok = fm_presets_import_csv(body.c_str(), len, report, sizeof(report));
  after_fm_change();
  send_json(fm_result(ok, report, len));
}

static void handle_fm_rename() {
  char report[256] = {0};
  int idx = atoi(server.arg("idx").c_str());
  String name = server.arg("name");
  bool ok = fm_presets_rename((uint16_t)(idx < 0 ? 0 : idx), name.c_str(),
                              report, sizeof(report));
  after_fm_change();
  send_json(fm_result(ok, report));
}

static void handle_fm_setfreq() {
  char report[256] = {0};
  int idx = atoi(server.arg("idx").c_str());
  uint32_t f = 0;
  bool ok = parse_freq_arg(server.arg("freq").c_str(), f);
  if (!ok) snprintf(report, sizeof(report), "失败：频率须在 75.00~108.00 MHz");
  else ok = fm_presets_set_freq((uint16_t)(idx < 0 ? 0 : idx), f,
                                report, sizeof(report));
  after_fm_change();
  send_json(fm_result(ok, report));
}

static void handle_fm_add() {
  char report[256] = {0};
  uint32_t f = 0;
  bool ok = parse_freq_arg(server.arg("freq").c_str(), f);
  if (!ok) snprintf(report, sizeof(report), "失败：频率须在 75.00~108.00 MHz");
  else ok = fm_presets_add(f, server.arg("name").c_str(), report, sizeof(report));
  after_fm_change();
  send_json(fm_result(ok, report));
}

static void handle_fm_remove() {
  char report[256] = {0};
  int idx = atoi(server.arg("idx").c_str());
  bool ok = fm_presets_remove((uint16_t)(idx < 0 ? 0 : idx), report, sizeof(report));
  after_fm_change();
  send_json(fm_result(ok, report));
}

static void handle_fm_clear() {
  char report[256] = {0};
  bool ok = fm_presets_clear(report, sizeof(report));
  after_fm_change();
  send_json(fm_result(ok, report));
}

static void handle_fm_info() {
  String j = "{\"count\":" + String((unsigned)fm_presets_count());
  j += ",\"bytes\":" + String((unsigned)fm_presets_csv_bytes());
  j += ",\"maxBytes\":" + String((unsigned)FM_PRESETS_CSV_MAX);
  j += ",\"saved\":" + String(fm_presets_last_saved() ? "true" : "false");
  j += ",\"verified\":" + String(fm_presets_last_verified() ? "true" : "false");
  j += ",\"storage\":" + jstr(fm_presets_storage_name());
  j += ",\"scanActive\":" + String(fm_scan_active() ? "true" : "false");
  j += ",\"scanPct\":" + String((unsigned)fm_scan_pct());
  j += ",\"scanFound\":" + String((unsigned)fm_scan_found());
  j += ",\"scanThreshold\":" + String((unsigned)(fm_scan_threshold_dbuV_x10() / 10));
  j += "}";
  send_json(j);
}

static void handle_fm_scan() {
  String mode = server.arg("mode");
  char report[192] = {0};
  bool ok = true;
  if (strcmp(mode.c_str(), "stop") == 0) {
    app_fm_scan_stop();
    snprintf(report, sizeof(report), "已中止 FM 全局搜台（结果不保存）");
  } else {
    bool append = (strcmp(mode.c_str(), "append") == 0);
    ok = app_fm_scan_start(append);
    snprintf(report, sizeof(report), "FM 全局搜台 %s · 75.0→108.0 MHz · %s自动保存",
             ok ? "已启动" : "未启动（已在进行中）", append ? "追加" : "覆盖并");
  }
  send_json(fm_result(ok, report));
}

void web_begin() {
  server.enableCORS(true);
  /* 让 server.header("Content-Length") 可用，用于导入 body 截断校验 */
  static const char* hdrs[] = {"Content-Length"};
  server.collectHeaders(hdrs, 1);
  server.on("/",              handle_root);
  server.on("/api/status",    []() { send_json(status_json()); });
  server.on("/api/stations",  []() { send_json(stations_json()); });
  server.on("/api/cmd",       handle_cmd);
  server.on("/api/tefdiag",   []() { send_json(tef_diag()); });
  server.on("/api/audio",     []() { send_json(audio_json()); });   /* ★§8.45★ */
  server.on("/api/settings",  handle_settings);
  server.on("/api/wifi/scan", []() { send_json(wifi_mgr_scan_json()); });
  server.on("/api/wifi/save", handle_wifi_save);
  /* ★ 电台 CSV 管理（同路径不区分 GET/POST，前端统一用 POST + 下载 GET） ★ */
  server.on("/api/stations/import", handle_stations_import);
  server.on("/api/stations/export", handle_stations_export);
  server.on("/api/stations/add",    handle_stations_add);
  server.on("/api/stations/remove", handle_stations_remove);
  server.on("/api/stations/clear",  handle_stations_clear);
  server.on("/api/stations/info",   handle_stations_info);
  /* ★§8.33 FM 预置台 / 自动搜台 API★ */
  server.on("/api/fm/presets", handle_fm_presets);
  server.on("/api/fm/export",  handle_fm_export);
  server.on("/api/fm/import",  handle_fm_import);
  server.on("/api/fm/rename",  handle_fm_rename);
  server.on("/api/fm/setfreq", handle_fm_setfreq);
  server.on("/api/fm/add",     handle_fm_add);
  server.on("/api/fm/remove",  handle_fm_remove);
  server.on("/api/fm/clear",   handle_fm_clear);
  server.on("/api/fm/info",    handle_fm_info);
  server.on("/api/fm/scan",    handle_fm_scan);
  server.onNotFound([]() {
    server.send(404, "application/json; charset=utf-8", "{\"ok\":false,\"err\":\"not found\"}");
  });
  server.begin();
  /* ★ MDNS_HOST 已改为 sziradio-s3 → 打印 http://sziradio-s3.local/（§8.29）★ */
  Serial.printf("[WEB] http://%s.local/ 就绪（status · audio · stations · fm/presets|import|export|rename|scan · cmd）\n",
                MDNS_HOST);
}

void web_loop() {
  if (cfg.webEnabled) server.handleClient();
}
