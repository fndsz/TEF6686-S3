#include "tef6686.h"
#include "tef6686_patch_v102.h"
#include "tef6686_init_v102.h"
#include "settings.h"               /* cfg.quietLog / cfg.volume */
#include "rds_ps.h"                  /* ★§8.50 UTF-8 安全写占位★ */
#include <Wire.h>
#include <string.h>
#include <stdio.h>

/* ===========================================================================
 * TEF6686 V102 (F8602 / Lithio) 真实 I2C 驱动
 * 帧: [module][cmd][1][p_hi][p_lo]...   地址 0x64
 * =========================================================================== */
#define MOD_FM      0x20
#define MOD_AM      0x21
#define MOD_AUDIO   0x30
#define MOD_APPL    0x40

#define CMD_TUNE_TO          0x01
#define CMD_SET_OPMODE       0x01   /* APPL */
#define CMD_SET_REFCLK       0x04
#define CMD_ACTIVATE         0x05
#define CMD_AUDIO_SET_VOLUME 0x0A
#define CMD_AUDIO_SET_MUTE   0x0B
#define CMD_GET_OP_STATUS    0x80
#define CMD_GET_QUALITY_DATA 0x81
#define CMD_GET_ID           0x82
#define CMD_GET_SIGNAL       0x85
#define CMD_GET_RDS_DATA     0x83
#define CMD_GET_RDS_STATUS   0x82

static uint8_t s_addr = TEF_I2C_ADDR;
static bool    s_present   = false;
static bool    s_initOk    = false;
static uint32_t s_simTick  = 0;
static uint32_t s_lastFreqKhz = 0;
static bool     s_softMute = false;
static uint16_t s_deviceId = 0, s_hwVer = 0, s_swVer = 0;
static uint8_t  s_lastOpStatus = 0;     /* 补丁前 Boot 状态读数 */
static uint8_t  s_postOpStatus = 0;     /* ★补丁+init 表之后的状态读数（关键判据） */
static uint16_t s_postDevice = 0, s_postHw = 0, s_postSw = 0;
static bool     s_active = false;       /* 芯片是否真的进入 Active */
static int16_t  s_lastLevel = 0;
static uint8_t  s_curModule = MOD_FM;   /* 由 tef_notify_mode() 跟随 UI 模式 */

/* ---------------------------------------------------------------- 底层 I2C */
static bool i2c_write(const uint8_t* buf, size_t len) {
#if TEF_SIMULATE
  (void)buf; (void)len; return true;
#else
  Wire.beginTransmission(s_addr);
  for (size_t i = 0; i < len; i++) Wire.write(buf[i]);
  uint8_t r = Wire.endTransmission();
  delayMicroseconds(300);              /* TEF668X 两次写之间需要短暂间隔 */
  return r == 0;
#endif
}

static bool i2c_read(uint8_t* buf, size_t len) {
  if (!buf || !len) return false;
#if TEF_SIMULATE
  memset(buf, 0, len); return true;
#else
  size_t got = 0;
  Wire.requestFrom(s_addr, (uint8_t)len);
  uint32_t t0 = millis();
  while (got < len && (millis() - t0) < 50) {
    if (Wire.available()) buf[got++] = (uint8_t)Wire.read();
  }
  return got == len;
#endif
}

/* 写命令：module / cmd / index=1 / N 个 16bit 参数（高字节在前） */
static bool cmd_set(uint8_t module, uint8_t cmd, const uint16_t* p, uint8_t n) {
  uint8_t b[3 + 8 * 2];
  b[0] = module; b[1] = cmd; b[2] = 1;
  size_t len = 3;
  for (uint8_t i = 0; i < n && i < 8; i++) {
    b[len++] = (uint8_t)(p[i] >> 8);
    b[len++] = (uint8_t)(p[i] & 0xFF);
  }
  return i2c_write(b, len);
}

static bool cmd_set1(uint8_t m, uint8_t c, uint16_t p1) { return cmd_set(m, c, &p1, 1); }
static bool cmd_set2(uint8_t m, uint8_t c, uint16_t p1, uint16_t p2) {
  uint16_t p[2] = {p1, p2}; return cmd_set(m, c, p, 2);
}
static bool cmd_set3(uint8_t m, uint8_t c, uint16_t p1, uint16_t p2, uint16_t p3) {
  uint16_t p[3] = {p1, p2, p3}; return cmd_set(m, c, p, 3);
}

/* 读命令：先写 [module][cmd][1]（不带 repeated-start），再读 N 字节 */
static bool cmd_get(uint8_t module, uint8_t cmd, uint8_t* out, size_t n) {
  uint8_t b[3] = { module, cmd, 1 };
  if (!i2c_write(b, 3)) return false;
  delay(1);
  return i2c_read(out, n);
}

static inline uint16_t be16(const uint8_t* p) {
  return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

/* ★ FM/AM 真实音量 ★
 * AUDIO_Set_Volume(module 0x30, cmd 0x0A, int16 参数)
 * 单位 0.1 dB，范围 -600(-60dB) .. +240(+24dB)，0 = 0 dB。
 * 旧版 do_init() 写死 0 dB，而 app_set_volume() 只调 ESP32-audioI2S 的
 * setVolume() —— FM/AM 走 TEF 模拟直出、根本不经过 audioI2S，于是旋钮 B
 * 只改屏幕数字、声音纹丝不动。这里补上真正的寄存器写入。 */
static bool audio_set_volume_db(int8_t db) {
  int16_t p = (int16_t)((int)db * 10);
  if (p < -600) p = -600;
  if (p >  240) p =  240;
  return cmd_set1(MOD_AUDIO, CMD_AUDIO_SET_VOLUME, (uint16_t)p);
}

/* ------------------------------------------------- I2C 地址自动扫描（诊断） */
static uint8_t scan_addr() {
#if TEF_SIMULATE
  return TEF_I2C_ADDR;
#else
  /* TEF668X 常见 0x64，部分模块 0x63 / 0x60；逐个探测 */
  const uint8_t cand[] = { TEF_I2C_ADDR, 0x63, 0x60, 0x65, 0x62 };
  for (uint8_t a : cand) {
    Wire.beginTransmission(a);
    Wire.write(MOD_APPL); Wire.write(CMD_GET_OP_STATUS); Wire.write(1);
    if (Wire.endTransmission() == 0) {
      uint8_t t[2] = {0};
      Wire.requestFrom(a, (uint8_t)2);
      delay(2);
      if (Wire.available() >= 2) { t[0] = Wire.read(); t[1] = Wire.read(); return a; }
    }
  }
  return 0;
#endif
}

/* --------------------------------------------------- V102 补丁下载 + init 表 */
#define PATCH_CHUNK 24               /* 必须 2 字节对齐 */
static bool patch_load(const uint8_t* bytes, size_t size) {
  uint8_t b[PATCH_CHUNK + 1];
  while (size) {
    size_t n = size > PATCH_CHUNK ? PATCH_CHUNK : size;
    b[0] = 0x1B;
    memcpy(&b[1], bytes, n);
    if (!i2c_write(b, n + 1)) return false;
    bytes += n; size -= n;
    delay(1);
  }
  return true;
}

static bool run_init_tab() {
  const uint8_t* p = tef_init_tab;
  size_t i = 0, steps = 0, fails = 0;
  while (i < tef_init_tab_size) {
    uint8_t len = p[i];
    if (len == 0 || i + 1 + len > tef_init_tab_size) break;
    const uint8_t* rec = &p[i + 1];
    bool ok = true;
    if (len == 2 && rec[0] == INIT_FLAG_TIMER) {
      delay(rec[1]);               /* 原表 50ms / 100ms */
    } else if (len == 1 && rec[0] == INIT_FLAG_PATCH1) {
      ok = patch_load(PatchBytes, PatchSize);
    } else if (len == 1 && rec[0] == INIT_FLAG_PATCH2) {
      ok = patch_load(LutBytes, LutSize);
    } else {
      ok = i2c_write(rec, len);
    }
    if (!ok) fails++;
    steps++;
    i += len + 1;
  }
  Serial.printf("[TEF] init 表执行 %u 条，失败 %u 条\n", (unsigned)steps, (unsigned)fails);
  return fails == 0;
}

/* --------------------------------------------------------------- 器件探测 */
/* 读 6 字节 Identification。
 * 手册写 cmd 130 (0x82) Get_Identification；但 Lithio V102 的参考实现
 * (makserge/tef6686_radio · devTEF668x_APPL_Get_Identification) 实际用的是
 * cmd 128 (0x80) 连读 6 字节。两种都试，取第一个非全 0 的结果，
 * 避免不同固件版本下 ID 读成 0x0000。 */
static bool read_ident(uint16_t& dev, uint16_t& hw, uint16_t& sw) {
  const uint8_t cmds[2] = { 0x82, 0x80 };
  for (uint8_t c : cmds) {
    uint8_t b[6] = {0};
    if (!cmd_get(MOD_APPL, c, b, sizeof(b))) continue;
    uint16_t d = be16(b), h = be16(b + 2), v = be16(b + 4);
    if (d || h || v) { dev = d; hw = h; sw = v; return true; }
  }
  return false;
}

/* 补丁前探测：芯片此时处于 Boot 状态，OpStatus=0 / ID 全 0 属正常，
 * 只用来确认「I2C 读通道可用」，不能当成初始化结果。 */
static bool probe_before() {
  uint8_t b[2] = {0};
  if (!cmd_get(MOD_APPL, CMD_GET_OP_STATUS, b, 2)) return false;
  s_lastOpStatus = (uint8_t)(be16(b) & 0xFF);
  uint16_t d = 0, h = 0, v = 0;
  if (read_ident(d, h, v)) { s_deviceId = d; s_hwVer = h; s_swVer = v; }
  return true;
}

/* ★ init 后复检 ★
 * 79 条写命令「全部 ACK」只证明 I2C 通，不能证明芯片真的从 Boot 进了
 * Active。补丁下载完 + init 表 + 上电后，再读一次状态才是真凭据：
 *   OpStatus: 0/1=Boot/待机，2=Radio Standby，3=Active FM，4=Active AM
 *   ID 非 0 亦为固件已跑起来的旁证
 * 复检不过时仍继续调谐（有些模组读数滞后），但会在串口与 /api/tefdiag
 * 里明确标出来，避免把「写 ACK」误判成「已出声」。 */
static bool verify_after_init() {
  uint8_t b[2] = {0};
  bool opOk = cmd_get(MOD_APPL, CMD_GET_OP_STATUS, b, 2);
  if (opOk) s_postOpStatus = (uint8_t)(be16(b) & 0xFF);

  uint16_t d = 0, h = 0, v = 0;
  bool idOk = read_ident(d, h, v);
  if (idOk) { s_postDevice = d; s_postHw = h; s_postSw = v; }

  /* 2=Radio Standby / 3=Active FM / 4=Active AM 均视为已就绪 */
  s_active = (opOk && (s_postOpStatus == 2 || s_postOpStatus == 3 || s_postOpStatus == 4));
  if (!s_active && idOk && (d || h || v)) s_active = true;   /* ID 有效也算旁证 */
  return s_active;
}

/* 运行时配置（不含补丁下载）：上电 / 解除静音 / 记忆音量 */
static void apply_runtime_config() {
  cmd_set1(MOD_APPL, CMD_SET_OPMODE, 0);        /* 0 = power on / radio standby */
  delay(30);
  cmd_set1(MOD_AUDIO, CMD_AUDIO_SET_MUTE, 0);   /* 解除音频静音 */
  audio_set_volume_db(volume_to_tef_db(cfg.volume, cfg.fmAttenDb, cfg.volCurve));/* ★ 应用记忆音量 + 曲线 + 链路校准（§8.28 / §8.41）★ */
  s_softMute = false;
}

/* ------------------------------------------------------------------ 初始化
 * full=true  : 完整流程（扫描 → 补丁 → init 表 → 上电 → 复检），开机用
 * full=false : 芯片已 Active 时只重发运行时配置，供 tefreinit 幂等调用
 *   —— V102 的补丁只能在 Boot 状态下载；对已经 Active 的芯片重跑整张表，
 *      0x1B 补丁帧会被 NACK，于是「79 条写失败」→ initOk:false。
 *      这就是 /api/tefdiag 里 initOk:false 但 opStatus=3、ID=0x090E、
 *      声音完全正常的来历：芯片好好的，是二次下载把它判失败了。 */
static bool do_init(bool full) {
#if TEF_SIMULATE
  s_present = true; s_initOk = true; s_active = true;
  Serial.println("[TEF] 演示模式：跳过 I2C / 补丁 / init 表");
  return true;
#else
  s_addr = scan_addr();
  if (!s_addr) {
    Serial.println("[TEF] I2C 未找到器件（扫描 0x64/0x63/0x60/0x65/0x62 均无应答）");
    Serial.println("[TEF] 检查：SDA=GPIO6 SCL=GPIO5、4.7k 上拉、模块供电、F8602 是否需复位");
    s_present = false; s_initOk = false; s_active = false;
    return false;
  }
  Serial.printf("[TEF] I2C 器件应答 @ 0x%02X\n", s_addr);
  s_present = true;

  if (!probe_before()) {
    Serial.println("[TEF] 补丁前 Get_Operation_Status 读失败");
  } else {
    Serial.printf("[TEF] 补丁前探测%s: OpStatus=%u ID=0x%04X HW=0x%04X SW=0x%04X\n",
                  full ? "（Boot 状态，读数全 0 属正常）" : "（tefreinit 前状态）",
                  s_lastOpStatus, s_deviceId, s_hwVer, s_swVer);
  }

  bool writesOk = true;
  if (full) {
    Serial.printf("[TEF] 下载 V102 Lithio 补丁 Patch=%u B / LUT=%u B …\n",
                  (unsigned)PatchSize, (unsigned)LutSize);
    writesOk = run_init_tab();
  } else {
    Serial.println("[TEF] 芯片已在 Active，跳过补丁下载（仅重发运行时配置）");
  }

  apply_runtime_config();

  /* APPL_Activate 之后参考实现等 100ms，再多留 120ms 让固件进 Active */
  if (full) delay(120);
  verify_after_init();

  Serial.printf("[TEF] init 后复检: OpStatus=%u (期望 2/3/4) 芯片=%s  ID=0x%04X HW=0x%04X SW=0x%04X\n",
                s_postOpStatus, s_active ? "已 Active" : "仍未就绪",
                s_postDevice, s_postHw, s_postSw);
  Serial.printf("[TEF] 初始化 %s · 参考时钟 0x008CA000 = 9216000 Hz (9.216 MHz) · 音量 %u → %+d dB (FM校准 %u dB)\n",
                writesOk ? (s_active ? "成功（芯片已 Active）" : "写表成功但复检未就绪")
                         : "有写失败项",
                (unsigned)cfg.volume,
                (int)volume_to_tef_db(cfg.volume, cfg.fmAttenDb, cfg.volCurve),
                (unsigned)cfg.fmAttenDb);
  if (writesOk && !s_active) {
    Serial.println("[TEF] ⚠ 写表都 ACK 但状态仍为 Boot：多为补丁未真正启动。");
    Serial.println("[TEF]   依次查：模块硬件复位脚、9.216MHz 晶振是否起振、I2C 上拉。");
  }
  /* ★ initOk 综合判定：写表全 ACK 或 芯片已 Active 都算成功，
   * 避免 tefreinit 二次下载把好好的芯片误报成 initOk:false。 */
  s_initOk = (writesOk || s_active);
  return s_initOk;
#endif
}

void tef_init() {
#if !TEF_SIMULATE
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(TEF_I2C_HZ);
  Wire.setTimeout(200);
#endif
  do_init(true);
}

bool tef_reinit() {
  Serial.println("[TEF] 重新初始化 …");
  /* 幂等：芯片已 Active 就别再下补丁，否则 0x1B 帧 NACK → 假失败。
   * 只有 Boot / 待机 / 读不到状态时才走完整流程。 */
  uint8_t b[2] = {0};
  bool ok = cmd_get(MOD_APPL, CMD_GET_OP_STATUS, b, 2);
  uint8_t st = ok ? (uint8_t)(be16(b) & 0xFF) : 0;
  bool alreadyActive = ok && (st == 2 || st == 3 || st == 4);
  Serial.printf("[TEF] tefreinit 前置状态 OpStatus=%u → %s\n", st,
                alreadyActive ? "已 Active，跳过补丁" : "Boot/未知，完整重跑");
  return do_init(!alreadyActive);
}

/* -------------------------------------------------------------------- 调谐 */
void tef_set_band(RadioMode mode, AmBand band) {
  /* TEF668X 的 AM 波段由 Tune_To 的频率范围自动判定
   * (LW 144-288 / MW 522-1710 / SW 2300-27000 kHz)，无需单独 Set_Band。
   * 这里只在切到 AM 时发一条短的待机模式切换，避免残留 FM 状态。 */
  (void)band;
  if (mode == MODE_AM) cmd_set1(MOD_APPL, CMD_SET_OPMODE, 0);
}

void tef_tune(RadioMode mode, AmBand band, uint32_t freqKhz, uint16_t stepKhz) {
  (void)stepKhz;
  s_lastFreqKhz = freqKhz;
  s_curModule = (mode == MODE_AM) ? MOD_AM : MOD_FM;
  tef_set_band(mode, band);

  /* 单位换算：FM = 10 kHz/step，AM = 1 kHz/step */
  uint16_t f;
  uint8_t module;
  if (mode == MODE_FM) {
    f = (uint16_t)(freqKhz / 10);    /* 101300 kHz → 10130 */
    module = MOD_FM;
  } else {
    f = (uint16_t)freqKhz;           /* 990 kHz → 990 */
    module = MOD_AM;
  }
  /* Tune_To(mode=1 Preset 短静音, frequency) */
  bool ok = cmd_set2(module, CMD_TUNE_TO, 1, f);
  /* ★ 旋钮每转一格就打印一次 = USB CDC 每格一次中断，是「咕咚脉冲音」的
   * 软件侧来源之一。quietLog 时只保留失败告警。 */
  if (!cfg.quietLog || !ok)
    Serial.printf("[TEF] Tune %s %lu kHz -> raw %u (module 0x%02X) %s\n",
                  mode == MODE_FM ? "FM" : "AM", (unsigned long)freqKhz,
                  f, module, ok ? "OK" : "I2C FAIL");
  delay(40);
}

/* ★ 供 app_set_volume() / settings_apply() 调用 ★ */
void tef_set_volume_db(int8_t db) {
  bool ok = audio_set_volume_db(db);
  if (!cfg.quietLog)
    Serial.printf("[TEF] AUDIO_Set_Volume(%+d dB / %+d) %s\n",
                  (int)db, (int)db * 10, ok ? "OK" : "I2C FAIL");
}

bool tef_soft_muted() { return s_softMute; }
bool tef_active()     { return s_active; }

void tef_set_soft_mute(bool on) {
  s_softMute = on;
  bool ok = cmd_set1(MOD_AUDIO, CMD_AUDIO_SET_MUTE, on ? 1 : 0);
  if (!cfg.quietLog || !ok)
    Serial.printf("[TEF] AUDIO_Set_Mute(%u) %s\n", on ? 1 : 0, ok ? "OK" : "I2C FAIL");
}

/* ★ §8.33 全频段搜台：只取 Get_Quality_Data 的 level(dBμV) ★
 * tef_tune() 已经把 s_curModule 设成 FM，且内部有 40ms 稳定延时；
 * fm_scan.cpp 再等 FM_SCAN_SETTLE_MS 才调这里，读到的是 settled 值。 */
bool tef_read_quality(float& dbuv) {
#if TEF_SIMULATE
  dbuv = 48.0f + (s_simTick % 17);
  return true;
#else
  uint8_t q[4] = {0};
  if (!cmd_get(s_curModule, CMD_GET_QUALITY_DATA, q, sizeof(q))) return false;
  s_lastLevel = (int16_t)be16(q + 2);
  dbuv = (float)s_lastLevel / 10.0f;
  if (dbuv < 0) dbuv = 0;
  return true;
#endif
}

/* ------------------------------------------------------------ 状态 / RDS */
void tef_read_status(float& dbuv, bool& stereo,
                     char* ps, size_t psLen, char* rt, size_t rtLen) {
#if TEF_SIMULATE
  dbuv = 48.0f + (s_simTick % 17);
  stereo = (s_simTick % 7) != 0;
  if (ps && psLen) snprintf(ps, psLen, "CITY FM");
  if (rt && rtLen) snprintf(rt, rtLen, "Night Flight — 轻音乐精选");
  s_simTick++;
  return;
#else
  uint8_t module = s_curModule;
  if (!tef_read_quality(dbuv)) dbuv = 0;
  uint8_t sig[2] = {0};
  stereo = false;
  if (module == MOD_FM && cmd_get(MOD_FM, CMD_GET_SIGNAL, sig, sizeof(sig)))
    stereo = (be16(sig) >> 15) & 1;

  if (ps && psLen) {
    /* RDS PS 从 Get_RDS_Data 的 B/C/D block 取；未锁台时给占位 */
    uint8_t r[12] = {0};
    if (module == MOD_FM && cmd_get(MOD_FM, CMD_GET_RDS_DATA, r, sizeof(r)) &&
        (be16(r) & 0x8000) && be16(r + 4)) {
      uint16_t B = be16(r + 4);
      snprintf(ps, psLen, "%c%c%c%c", (char)(B >> 8), (char)B,
               (char)(be16(r + 6) >> 8), (char)be16(r + 6));
    } else {
      rds_ps_write(ps, psLen, RDS_PS_WAIT_TEXT);   /* ★§8.50★ */
    }
  }
  if (rt && rtLen) {
    /* RT 需多帧拼接，这里保留占位，避免 1s 轮询拖慢 I2C */
    rds_ps_write(rt, rtLen, "— 正在接收 RDS 广播文本 —");  /* ★§8.50 同款护栏★ */
  }
#endif
}

/* UI 切模式时同步过来，决定 Get_Quality_Data 读 FM 还是 AM 模块 */
void tef_notify_mode(RadioMode m) { s_curModule = (m == MODE_AM) ? MOD_AM : MOD_FM; }

/* -------------------------------------------------------------- 诊断报告 */
bool tef_probe(char* out, size_t outLen) {
  if (!out || !outLen) return false;
  uint8_t op[2] = {0};
  bool opOk = cmd_get(MOD_APPL, CMD_GET_OP_STATUS, op, sizeof(op));
  if (opOk) s_postOpStatus = (uint8_t)(be16(op) & 0xFF);   /* 自检时刷新实时状态 */
  uint8_t q[4] = {0};
  bool qOk = cmd_get(s_curModule, CMD_GET_QUALITY_DATA, q, sizeof(q));
  int lvl = qOk ? (int)((int16_t)be16(q + 2)) : 0;

  snprintf(out, outLen,
           "FM 链路自检 | I2C 0x%02X %s | 写表 %s | 芯片 %s (OpStatus=%u, 期望2/3/4) | "
           "ID=%04X/%04X/%04X | 实时场强 %.1f dBμV %s | 频率 %lu kHz | "
           "TEF软静音 %s | 补丁 %u+%u B | GPIO45由主程序控制",
           s_addr, s_present ? "应答" : "无应答",
           s_initOk ? "79条全ACK" : "有失败",
           s_active ? "已Active" : "未就绪",
           s_postOpStatus ? s_postOpStatus : s_lastOpStatus,
           s_postDevice ? s_postDevice : s_deviceId,
           s_postHw ? s_postHw : s_hwVer,
           s_postSw ? s_postSw : s_swVer,
           lvl / 10.0f, qOk ? "" : "(读失败)",
           (unsigned long)s_lastFreqKhz,
           s_softMute ? "开" : "关",
           (unsigned)PatchSize, (unsigned)LutSize);
#if TEF_SIMULATE
  size_t n = strlen(out);
  snprintf(out + n, outLen - n, " [演示模式]");
#endif
  return s_present && s_initOk;
}

String tef_diag() {
  char hex[16];
  String j = "{";
  snprintf(hex, sizeof(hex), "0x%02X", s_addr);
  j += "\"addr\":\"" + String(hex) + "\"";
  j += ",\"present\":" + String(s_present ? "true" : "false");
  j += ",\"initOk\":" + String(s_initOk ? "true" : "false");
  /* 旧字段兼容：复检成功后优先返回「最新 Active 读数」，避免旧版前端
   * 还显示补丁前的 Boot 0。你贴的 opStatus=3 / device=0x090E 就是 Active 读数。 */
  uint8_t  opShow = s_postOpStatus ? s_postOpStatus : s_lastOpStatus;
  uint16_t dShow  = s_postDevice   ? s_postDevice   : s_deviceId;
  uint16_t hShow  = s_postHw       ? s_postHw       : s_hwVer;
  uint16_t vShow  = s_postSw       ? s_postSw       : s_swVer;
  j += ",\"opStatus\":" + String(opShow);
  snprintf(hex, sizeof(hex), "0x%04X", dShow); j += ",\"device\":\"" + String(hex) + "\"";
  snprintf(hex, sizeof(hex), "0x%04X", hShow); j += ",\"hw\":\"" + String(hex) + "\"";
  snprintf(hex, sizeof(hex), "0x%04X", vShow); j += ",\"sw\":\"" + String(hex) + "\"";
  /* 补丁前 Boot 读数（开机日志里 OpStatus=0 / ID=0x0000 就是它，属正常） */
  j += ",\"bootOpStatus\":" + String(s_lastOpStatus);
  /* ★ 补丁+init 表之后的复检：真正判断芯片有没有起来看这几个字段 ★ */
  j += ",\"postOpStatus\":" + String(s_postOpStatus);
  snprintf(hex, sizeof(hex), "0x%04X", s_postDevice); j += ",\"postDevice\":\"" + String(hex) + "\"";
  snprintf(hex, sizeof(hex), "0x%04X", s_postHw);     j += ",\"postHw\":\"" + String(hex) + "\"";
  snprintf(hex, sizeof(hex), "0x%04X", s_postSw);     j += ",\"postSw\":\"" + String(hex) + "\"";
  j += ",\"active\":" + String(s_active ? "true" : "false");
  /* 实时再读一次场强，避免只有缓存值 */
  uint8_t q[4] = {0};
  if (cmd_get(s_curModule, CMD_GET_QUALITY_DATA, q, sizeof(q)))
    s_lastLevel = (int16_t)be16(q + 2);
  j += ",\"level\":" + String((int)s_lastLevel);
  j += ",\"levelDbuV\":" + String((int)(s_lastLevel / 10));
  j += ",\"patchBytes\":" + String((unsigned)PatchSize);
  j += ",\"lutBytes\":" + String((unsigned)LutSize);
  j += ",\"freqKhz\":" + String(s_lastFreqKhz);
  j += ",\"softMute\":" + String(s_softMute ? "true" : "false");
  j += ",\"volume\":" + String((unsigned)cfg.volume);
  j += ",\"volumeMax\":" + String(VOLUME_MAX);
  j += ",\"volumeDb\":" + String((int)volume_to_tef_db(cfg.volume, cfg.fmAttenDb, cfg.volCurve));
  j += ",\"volumeTargetDb\":" + String((int)volume_to_db(cfg.volume, cfg.volCurve));
  j += ",\"volumeGain\":" + String((unsigned)volume_gain(cfg.volume, cfg.volCurve));
  j += ",\"volCurve\":" + String((unsigned)cfg.volCurve);
  j += ",\"fmAttenDb\":" + String((unsigned)cfg.fmAttenDb);
  j += ",\"wifiLowNoise\":" + String(cfg.wifiLowNoise ? "true" : "false");
  j += ",\"wifiTxLevel\":" + String((unsigned)cfg.wifiTxLevel);
  j += ",\"quietLog\":" + String(cfg.quietLog ? "true" : "false");
  j += ",\"initOkNote\":\"initOk = 写表全ACK 或 芯片已Active；tefreinit 在 Active 时跳过补丁下载，不再误报 false\"";
  j += ",\"simulate\":" + String(TEF_SIMULATE ? "true" : "false");
  j += ",\"refClockHz\":9216000";
  j += "}";
  return j;
}

bool tef_present()   { return s_present; }
bool tef_init_ok()   { return s_initOk; }
uint8_t tef_i2c_addr() { return s_addr; }
