#include "settings.h"
#include "enc_default.h"   /* ★§8.51 A 正向 / B 反向 + cfgv3 迁移决策★ */
#include "screen_sleep.h"  /* ★§8.53 息屏档位归一 / 息屏态保护★ */
#include "display.h"
#include "encoder.h"
#include "net_audio.h"
#include "wifi_mgr.h"
#include "tef6686.h"
#include <Preferences.h>

Settings cfg;
static Preferences prefs;
static const char* NS = "triradio";

void settings_factory_defaults(bool save) {
  cfg = {};
  cfg.brightness      = DEF_BRIGHTNESS;  /* ★§8.47 默认 25%★ */
  cfg.fmStepKhz       = 100;
  cfg.amStepKhz[AM_LW] = 3;
  cfg.amStepKhz[AM_MW] = 9;
  cfg.amStepKhz[AM_SW] = 5;
  cfg.encAReverse     = DEF_ENC_A_REVERSE ? true : false;  /* ★§8.51 A 正向★ */
  cfg.encBReverse     = DEF_ENC_B_REVERSE ? true : false;  /* B 保持反向★ */
  cfg.wifiMode        = WIFI_RADIO;
  cfg.webEnabled      = true;
  cfg.tzHours         = 8;
  cfg.volume          = VOLUME_DEFAULT;   /* 0..100，100 = MAX = 0 dB */
  cfg.fmAttenDb       = 0;                /* ★ 双链路默认已对齐，无需额外衰减 ★ */
  cfg.volCurve        = VOL_CURVE_DEFAULT;/* ★§8.41 默认听感曲线，低段不再要开到 30★ */
  cfg.netAutoRec      = 1;                /* ★§8.42 断流自动重连默认开★ */
  cfg.rdsWaitShow     = true;             /* ★§8.50 占位默认完整显示★ */
  cfg.screenOffSec    = SCREEN_OFF_DEFAULT_SEC;  /* ★§8.53 默认常亮，升级零行为变化★ */
  cfg.muted           = false;
  cfg.muteInvert      = DEF_MUTE_INVERT ? true : false; /* ★§8.47 默认极性 = 硬件真实★ */
  cfg.wifiLowNoise    = true;    /* 默认开：关 modem sleep + 降 TX + 拉长 beacon */
  cfg.wifiTxLevel     = WIFI_TX_DEFAULT_LEVEL;
  cfg.batDiv          = BAT_DIV_RATIO;   /* ★§8.46 电池分压比（现场可改）★ */
  cfg.batCal          = BAT_ADC_CAL;     /* ★§8.46 ADC 校准系数（现场可改）★ */
  cfg.quietLog        = true;    /* 默认开：运行时不刷串口，减少 USB CDC 干扰 */
  cfg.lastMode        = MODE_FM;
  cfg.lastAmBand      = AM_MW;
  cfg.fmFreqKhz       = 101100;
  cfg.amFreqKhz[AM_LW] = 198;
  cfg.amFreqKhz[AM_MW] = 990;
  cfg.amFreqKhz[AM_SW] = 7200;
  cfg.netIndex        = 0;
  cfg.fmPresetIndex    = 0;                /* ★§8.33 开机选中第 1 个 FM 预置★ */
  if (save) settings_save();
}

void settings_load() {
  settings_factory_defaults(false);
  prefs.begin(NS, false);
  cfg.brightness  = prefs.getUChar("br", cfg.brightness);
  cfg.fmStepKhz   = prefs.getUShort("fmstep", cfg.fmStepKhz);
  cfg.amStepKhz[0] = prefs.getUShort("amstep0", cfg.amStepKhz[0]);
  cfg.amStepKhz[1] = prefs.getUShort("amstep1", cfg.amStepKhz[1]);
  cfg.amStepKhz[2] = prefs.getUShort("amstep2", cfg.amStepKhz[2]);
  cfg.encAReverse = prefs.getBool("enca", cfg.encAReverse);
  cfg.encBReverse = prefs.getBool("encb", cfg.encBReverse);
  cfg.wifiMode    = (WifiMode)prefs.getUChar("wifi", (uint8_t)cfg.wifiMode);
  cfg.webEnabled  = prefs.getBool("web", cfg.webEnabled);
  cfg.rdsWaitShow = prefs.getBool("rdswait", cfg.rdsWaitShow);  /* ★§8.50★ */
  cfg.screenOffSec = prefs.getUShort("scrtim", cfg.screenOffSec);  /* ★§8.53★ */
  cfg.tzHours     = (int8_t)prefs.getChar("tz", cfg.tzHours);
  /* ★ 音量刻度迁移 0..21 → 0..100 ★
   * 旧固件把 0..21 存在 NVS 键 "vol"。直接按新刻度读会把 12 当成 12%
   * （≈ -25 dB），开机音量突然变小。这里检测新键 "vol100"：
   *   存在 → 直接读；
   *   不存在 → 读旧值并按 old*100/21 换算，立刻写回新键。
   * 同时仍写旧 "vol" 键（反向换算），刷回旧固件也不会炸。 */
  if (prefs.isKey("vol100")) {
    cfg.volume = prefs.getUChar("vol100", VOLUME_DEFAULT);
  } else {
    uint8_t old = prefs.getUChar("vol", 12);   /* 旧版默认值 12/21 */
    cfg.volume = (uint8_t)((uint16_t)old * 100U / VOLUME_LEGACY_MAX);
    if (cfg.volume > VOLUME_MAX) cfg.volume = VOLUME_MAX;
    prefs.putUChar("vol100", cfg.volume);      /* begin(NS,false) 可写 */
    Serial.printf("[SET] 音量刻度迁移 0..21 → 0..100：%u → %u\n",
                  (unsigned)old, (unsigned)cfg.volume);
  }
  /* ★ FM/AM 链路响度校准（§8.28）★ 旧固件没有这个键 → getUChar 返回默认 0，
   * 即「两条链路严格对齐」，老用户无需重新配置。 */
  cfg.fmAttenDb   = prefs.getUChar("fmtrim", cfg.fmAttenDb);
  /* ★§8.41：旧固件没有 "volcurve" 键 → getUChar 返回默认「听感」，
   * 老设备升级后开机就自动生效，不需要用户重新配置或清 NVS。 */
  cfg.volCurve    = prefs.getUChar("volcurve", cfg.volCurve);
  /* ★§8.42：旧固件没有 "netrec" 键 → 默认开，老设备升级后自动具备断流恢复★ */
  cfg.netAutoRec  = prefs.getUChar("netrec", cfg.netAutoRec) ? 1 : 0;
  cfg.muted       = prefs.getBool("mute", cfg.muted);
  cfg.muteInvert  = prefs.getBool("muteinv", cfg.muteInvert);
  /* ★§8.46：旧设备无这两键 → getFloat 返回出厂默认，无需迁移；
   * 参数只影响电量显示，不影响任何既有音频 / 收音链路。★ */
  cfg.batDiv          = prefs.getFloat("batdiv", cfg.batDiv);
  cfg.batCal          = prefs.getFloat("batcal", cfg.batCal);
  cfg.wifiLowNoise = prefs.getBool("wifiln", cfg.wifiLowNoise);
  cfg.wifiTxLevel  = prefs.getUChar("wifitxlv", cfg.wifiTxLevel);
  cfg.quietLog     = prefs.getBool("quiet", cfg.quietLog);
  cfg.lastMode    = (RadioMode)prefs.getUChar("mode", (uint8_t)cfg.lastMode);
  cfg.lastAmBand  = (AmBand)prefs.getUChar("band", (uint8_t)cfg.lastAmBand);
  cfg.fmFreqKhz   = prefs.getUInt("fmfreq", cfg.fmFreqKhz);
  cfg.amFreqKhz[0] = prefs.getUInt("amfreq0", cfg.amFreqKhz[0]);
  cfg.amFreqKhz[1] = prefs.getUInt("amfreq1", cfg.amFreqKhz[1]);
  cfg.amFreqKhz[2] = prefs.getUInt("amfreq2", cfg.amFreqKhz[2]);
  cfg.netIndex    = prefs.getUChar("netidx", cfg.netIndex);
  cfg.fmPresetIndex = (int8_t)prefs.getChar("fmpidx", cfg.fmPresetIndex);

  /* ★§8.47 出厂默认一次性迁移（NVS 键 cfgv2）★
   * 为什么必须迁移而不是只改 settings_factory_defaults()：
   * 老设备 NVS 里已经有 br / enca / encb / vol100 / muteinv 这些键，
   * getXxx(key, 默认值) 会直接返回旧值，把新出厂默认盖掉。尤其
   * muteinv：旧版为了「让 GPIO45 输出 LOW 才有声」把它翻成了 true，
   * 而本版已把 AMP_MUTE_ACTIVE/RELEASE 宏改成硬件事实（LOW=工作），
   * 若保留旧 true，工作态反而变回 HIGH → 三模式又全无声。
   * 所以首次运行本版固件时，把用户指定的四项强制写回并立刻落盘；
   * 之后 cfgv2 存在，完全尊重用户后续用命令改的任何值，绝不反复覆盖。 */
  if (!prefs.isKey("cfgv2")) {
    cfg.brightness  = DEF_BRIGHTNESS;
    cfg.encAReverse = DEF_ENC_A_REVERSE ? true : false;
    cfg.encBReverse = DEF_ENC_B_REVERSE ? true : false;
    cfg.volume      = VOLUME_DEFAULT;
    cfg.muteInvert  = DEF_MUTE_INVERT ? true : false;
    prefs.putUChar("cfgv2", 2);   /* 字面量：§8.47 方案版本，勿随 CFG_DEFAULT_VER 变 */
    prefs.putUChar("br", cfg.brightness);
    prefs.putBool("enca", cfg.encAReverse);
    prefs.putBool("encb", cfg.encBReverse);
    prefs.putUChar("vol100", cfg.volume);
    prefs.putUChar("vol", (uint8_t)((uint16_t)cfg.volume * VOLUME_LEGACY_MAX / 100U));
    prefs.putBool("muteinv", cfg.muteInvert);
    Serial.printf("[SET] §8.47 出厂默认已写入 NVS：GPIO45 工作=LOW · A=%s B=%s · 亮度 %u%% · 音量 %u%%\n",
                  enc_dir_name(cfg.encAReverse), enc_dir_name(cfg.encBReverse),
                  (unsigned)cfg.brightness, (unsigned)cfg.volume);
  }

  /* ★§8.51：A 旋钮方向一次性归位（NVS 键 cfgv3）★
   * 为什么不能只改默认值：老设备 cfgv2 已存在、enca=true 已落盘，
   * getBool("enca", 默认) 会直接返回旧值把新默认盖掉。所以本版首次
   * 运行时强制把 A 写回正向并落盘；之后 cfgv3 存在，完全尊重用户
   * 后续用 enca 命令改的任何值，绝不反复覆盖。B 保持 NVS 原值不动。 */
  if (!prefs.isKey(ENC_CFG_V3_KEY)) {
    cfg.encAReverse = enc_a_after_upgrade(false, cfg.encAReverse);
    prefs.putUChar(ENC_CFG_V3_KEY, CFG_DEFAULT_VER);
    prefs.putBool("enca", cfg.encAReverse);
    Serial.printf("[SET] §8.51 A 旋钮方向归位：%s（B 保持 %s）· 已写 NVS cfgv3\n",
                  enc_dir_name(cfg.encAReverse), enc_dir_name(cfg.encBReverse));
  }
  prefs.end();

  if (cfg.brightness > BRIGHTNESS_MAX) cfg.brightness = DEF_BRIGHTNESS;
  if (cfg.volume > VOLUME_MAX) cfg.volume = VOLUME_DEFAULT;
  if (cfg.fmAttenDb > FM_ATTEN_MAX) cfg.fmAttenDb = 0;
  if (cfg.volCurve > VOL_CURVE_MAX) cfg.volCurve = VOL_CURVE_DEFAULT;
  if (cfg.netAutoRec > 1) cfg.netAutoRec = 1;
  /* ★§8.53 NVS 里不是合法档位（含旧设备无键）→ 归一成 0 常亮★ */
  cfg.screenOffSec = screen_off_normalize(cfg.screenOffSec);
  if (cfg.wifiMode > WIFI_AP) cfg.wifiMode = WIFI_RADIO;
  if (cfg.lastMode >= MODE_COUNT) cfg.lastMode = MODE_FM;
  if (cfg.netIndex >= 8) cfg.netIndex = 0;
  if (cfg.wifiTxLevel > 3) cfg.wifiTxLevel = WIFI_TX_DEFAULT_LEVEL;
  /* §8.46：NVS 被写坏 / 旧值越界时钳回合法区间，绝不把乱电压送进电量公式 */
  if (cfg.batDiv < BAT_DIV_MIN || cfg.batDiv > BAT_DIV_MAX) cfg.batDiv = BAT_DIV_RATIO;
  if (cfg.batCal < BAT_CAL_MIN || cfg.batCal > BAT_CAL_MAX) cfg.batCal = BAT_ADC_CAL;
  /* ★§8.33：-1 = 手动调谐（合法），>= 台数上限则回到第 1 台★ */
  if (cfg.fmPresetIndex < -1 || cfg.fmPresetIndex >= (int8_t)FM_PRESET_MAX)
    cfg.fmPresetIndex = 0;
}

void settings_save() {
  prefs.begin(NS, false);
  prefs.putUChar("br", cfg.brightness);
  prefs.putUShort("fmstep", cfg.fmStepKhz);
  prefs.putUShort("amstep0", cfg.amStepKhz[0]);
  prefs.putUShort("amstep1", cfg.amStepKhz[1]);
  prefs.putUShort("amstep2", cfg.amStepKhz[2]);
  prefs.putBool("enca", cfg.encAReverse);
  prefs.putBool("encb", cfg.encBReverse);
  prefs.putUChar("wifi", (uint8_t)cfg.wifiMode);
  prefs.putBool("web", cfg.webEnabled);
  prefs.putChar("tz", cfg.tzHours);
  prefs.putUChar("vol100", cfg.volume);
  /* 兼容降级：旧固件仍能从 "vol" 读到一个合理的 0..21 档 */
  prefs.putUChar("vol", (uint8_t)((uint16_t)cfg.volume * VOLUME_LEGACY_MAX / 100U));
  prefs.putUChar("fmtrim", cfg.fmAttenDb);   /* ★ §8.28 链路响度校准 ★ */
  prefs.putUChar("volcurve", cfg.volCurve);  /* ★ §8.41 音量曲线 ★ */
  prefs.putUChar("netrec", cfg.netAutoRec);  /* ★ §8.42 断流自动重连开关 ★ */
  prefs.putBool("rdswait", cfg.rdsWaitShow); /* ★ §8.50 RDS 占位显示开关 ★ */
  prefs.putUShort("scrtim", cfg.screenOffSec); /* ★ §8.53 息屏时间 ★ */
  prefs.putBool("mute", cfg.muted);
  prefs.putBool("muteinv", cfg.muteInvert);
  prefs.putBool("wifiln", cfg.wifiLowNoise);
  prefs.putUChar("wifitxlv", cfg.wifiTxLevel);
  prefs.putFloat("batdiv", cfg.batDiv);    /* ★§8.46★ */
  prefs.putFloat("batcal", cfg.batCal);
  prefs.putBool("quiet", cfg.quietLog);
  prefs.putUChar("mode", (uint8_t)cfg.lastMode);
  prefs.putUChar("band", (uint8_t)cfg.lastAmBand);
  prefs.putUInt("fmfreq", cfg.fmFreqKhz);
  prefs.putUInt("amfreq0", cfg.amFreqKhz[0]);
  prefs.putUInt("amfreq1", cfg.amFreqKhz[1]);
  prefs.putUInt("amfreq2", cfg.amFreqKhz[2]);
  prefs.putUChar("netidx", (uint8_t)cfg.netIndex);
  prefs.putChar("fmpidx", cfg.fmPresetIndex);
  prefs.end();
}

void settings_apply() {
  /* ★§8.53：息屏态下只更新 cfg，绝不把背光偷偷点亮★ */
  if (!screen_sleep_active()) display_set_brightness(cfg.brightness);
  /* ★ 两条链路的音量都要应用：FM/AM 走 TEF 寄存器，网络走 audioI2S。
   * 本函数在 tef_init() / net_audio_init() 之后调用，I2C 与 I2S 均已就绪。 */
  tef_set_volume_db(volume_to_tef_db(cfg.volume, cfg.fmAttenDb, cfg.volCurve));
  net_audio_set_volume(cfg.volume);
  encoders_set_reverse(cfg.encAReverse, cfg.encBReverse);
  wifi_mgr_apply_low_noise();
  /* 静音 GPIO 由 app_set_mute() 统一同步，避免与网络/模拟链路打架 */
}

void settings_set_brightness(uint8_t v) {
  cfg.brightness = v > BRIGHTNESS_MAX ? BRIGHTNESS_MAX : v;
  /* ★§8.53：WEB 改亮度时若正息屏，保持黑屏，唤醒后自然用新值★ */
  if (!screen_sleep_active()) display_set_brightness(cfg.brightness);
}

void settings_set_wifi_mode(WifiMode m) {
  cfg.wifiMode = m;
  wifi_mgr_set_mode(m);
  settings_save();
}

void settings_save_wifi(const char* ssid, const char* pass) {
  prefs.begin(NS, false);
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.end();
}

bool settings_get_wifi(String& ssid, String& pass) {
  prefs.begin(NS, true);
  ssid = prefs.getString("ssid", "");
  pass = prefs.getString("pass", "");
  prefs.end();
  return ssid.length() > 0;
}
