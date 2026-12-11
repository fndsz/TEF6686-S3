#pragma once
/* ===========================================================================
 * TriRadio-S3  ·  三模式收音机固件  ·  全局配置
 * 目标板 : ESP32-S3 N16R8 (16MB Flash / 8MB OPI-PSRAM)
 * 编译   : Arduino IDE 2.3.x + arduino-esp32 3.0.x (IDF 5.1+)  ·  C++17
 * 引脚   : 严格按 Sheet_20261101.png（外设 / 信号 / GPIO）
 * =========================================================================== */
#include <Arduino.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>       /* volume_label() 用 snprintf */

#define TRIRADIO_FW        "TriRadio-S3"
#define TRIRADIO_VERSION   "V12"
#define TRIRADIO_BUILD     "LVGL 8.4 / esp_lcd / audioI2S"

/* ---------- ST7789 2.8" 320x240 横屏（SPI + GDMA） ---------- */
#define PIN_LCD_SCLK   8
#define PIN_LCD_MOSI   4
#define PIN_LCD_MISO  18
#define PIN_LCD_CS    38
#define PIN_LCD_DC    16
#define PIN_LCD_RST   17
#define PIN_LCD_BL     9
#define LCD_H_RES    320
#define LCD_V_RES    240
#define LCD_SPI_HOST  SPI2_HOST
#define LCD_PIXEL_CLK (40 * 1000 * 1000)

/* ★ 物理位移 → 像素（§8.30）★
 * 常见 2.8" TFT 点距 0.18 mm → 5.556 px/mm；按对角 2.8" = 71.12 mm、
 * 4:3 有效区 56.896 × 42.672 mm 算则是 320/56.896 = 5.624 px/mm。
 * 两种口径都落在 5.56~5.62，取 5.56 并用纯整数运算，避免引入浮点。
 *   MM_TO_PX(mm_x10)：参数以 0.1 mm 为单位，15 = 1.5 mm → 15×556/1000 = 8
 * 1.5 mm 实际是 8.33~8.44 px，向下取整到 8 px，既有足够位移感，
 * 又给下方控件留出余量（见 ui.cpp 强度卡注释）。 */
#define UI_PX_PER_MM_X100   556
#define MM_TO_PX(mm_x10)    ((int)((long)(mm_x10) * UI_PX_PER_MM_X100 / 1000))

/* ---------- 双 EC11 编码器 ---------- */
#define PIN_ENC_A_CLK  42
#define PIN_ENC_A_DT   41
#define PIN_ENC_A_SW   40
#define PIN_ENC_B_CLK  10
#define PIN_ENC_B_DT   11
#define PIN_ENC_B_SW   12

/* ---------- TEF6686 V102 (F8602) I2C 控制 ---------- */
#define PIN_I2C_SDA     6
#define PIN_I2C_SCL     5
#define TEF_I2C_ADDR  0x64
#define TEF_I2C_HZ    100000       /* TEF668X 支持 400000；上拉可靠可提速 */
/* TEF6686 模块板上晶振 9.216 MHz（与 ESP32-S3 的 40 MHz 无关）。
 * 9.216 MHz = 192 * 48 kHz，适合 48 kHz 系；44.1 kHz 流由 ESP32 内部重采样。*/
#define TEF_REF_CLOCK_HZ  9216000UL

/* ---------- I2S-TX → CS4345 (4056H) 16~24bit Left-Justified ---------- */
#define PIN_I2S_BCK     2
#define PIN_I2S_WS     43
#define PIN_I2S_DOUT    1
#define PIN_I2S_MCLK   44
/* 1 = MCLK 由 ESP32 GPIO44 输出；0 = 板载 9.216 MHz 晶振直供 CS4345 MCLK，
 * 此时 setPinout 的 MCLK 参数传 I2S_GPIO_UNUSED。二选一，勿同时接。*/
#ifndef USE_ESP_MCLK
#define USE_ESP_MCLK   1
#endif

/* ★§8.38 AM 频率菜单：17 段，段名最长 7 字符（"160M"/"SW9"）+ '\0'★ */
#define AM_MENU_COUNT      17
#define AM_MENU_NAME_MAX    8

/* ---------- 功放静音 ---------- */
#define PIN_AMP_MUTE   45
/* ★§8.47 实机确认：GPIO45 = LOW 时功放工作（有声），HIGH 时静音。
 * 旧版按「常见功放低电平静音 / 高电平工作」猜的宏正好相反，于是
 * 出厂态一直把 GPIO45 钉在 HIGH（静音），这就是三模式同时没声音的
 * 硬件侧根因。现在宏直接写硬件事实，muteInvert 出厂默认 false，
 * app_amp_mute_pin(false) 开机即输出 LOW。
 * 若换板仍是「低电平静音」，用 WEB / 串口 muteinv 翻转并写 NVS 即可，
 * 不用重新编译。AMP_WORK_LEVEL 供 audio_diag.h 开机自检判读。★ */
#define AMP_MUTE_ACTIVE   HIGH
#define AMP_MUTE_RELEASE  LOW
#define AMP_WORK_LEVEL    LOW

/* 扩展：电池采样（ADC1_CH2，需外部分压）与模拟音源切换（TEF6686 模拟输出 / CS4345）
 * 这两脚原图未标注，占用空闲 GPIO，可按实际硬件改。 */
#define PIN_BAT_ADC       3
#define PIN_AUDIO_SRC_SEL 13      /* 0=TEF6686 模拟音频, 1=CS4345 后级 */
/* 电池参数出厂默认值；运行时实际值存于 g_state.batDiv / batCal，
 * 可由 WEB 后台或串口现场修改并写入 NVS，无需重新编译固件。
 * ★§8.46 本工程等价落地为 cfg.batDiv / cfg.batCal（NVS 键 batdiv / batcal），
 *   命令 batdiv / batcal / batget；PIN_AUDIO_SRC_SEL 仅保留宏与注释，
 *   本轮不驱动 GPIO，避免与 app_set_mute() 的软件互斥逻辑打架。★ */
#define BAT_DIV_RATIO     2.0f
#define BAT_ADC_CAL       1.00f

/* ★§8.46 电池换算常量（纯逻辑在 battery.h，PC 可回归）★
 * ESP32-S3 ADC 默认 11 dB 衰减，12 bit；满量程按 3.3V 计。
 * 外部分压比 / 校准系数不写死在公式里，而是运行时从 NVS 读，现场可改。 */
#define BAT_ADC_VREF      3.30f   /* ADC 满量程参考电压 */
#define BAT_ADC_MAX       4095.0f /* 12 bit */
#define BAT_V_EMPTY       3.30f   /* Li-ion 欠压 0% */
#define BAT_V_FULL        4.20f   /* Li-ion 满充 100% */
#define BAT_VALID_MIN_V   0.20f   /* 低于此值视为未接 / 短路 */
#define BAT_VALID_MAX_V   5.00f   /* 高于此值视为浮空 / 分压接错 */
#define BAT_DIV_MIN       0.50f
#define BAT_DIV_MAX       8.00f
#define BAT_CAL_MIN       0.50f
#define BAT_CAL_MAX       2.00f
#define BAT_SAMPLE_N      8       /* 每次采样平均次数，抑制 ADC 抖动 */

/* ---------- 模式 / 波段 / WiFi 策略 ---------- */
enum RadioMode : uint8_t { MODE_FM = 0, MODE_AM = 1, MODE_NET = 2, MODE_COUNT = 3 };
enum AmBand    : uint8_t { AM_LW = 0, AM_MW = 1, AM_SW = 2 };
enum WifiMode  : uint8_t { WIFI_RADIO = 0, WIFI_KEEP = 1, WIFI_AP = 2 };

/* 波段范围（kHz）
 * ★§8.39：按实机要求「屏幕侧 FM 调频 从 75-108MHz」，下限 87.5 → 75.0 MHz。
 * 这一个宏同时驱动：屏上标尺 3 个刻度 / 旋钮调谐钳位与回绕 / 全频段搜台
 * 起止 / CSV 与 WEB 频率校验 / tef_tune() 的 10kHz 单位换算。
 * 上限 108.0 MHz 不变。TEF6686 Tune_To 直接吃频率 raw 值，没有额外
 * 87.5 下限寄存器；75.0~87.5 的实际射频覆盖取决于实板与补丁，见 §8.39。 */
#define FM_MIN_KHZ   75000UL
#define FM_MAX_KHZ  108000UL
#define LW_MIN_KHZ     153UL
#define LW_MAX_KHZ     279UL
#define MW_MIN_KHZ     531UL
#define MW_MAX_KHZ    1602UL
#define SW_MIN_KHZ    2300UL
#define SW_MAX_KHZ   26100UL

/* ★ 音量刻度 0..100 ★
 * 全链路统一（屏显 / 旋钮 / WEB / vol 命令 / TEF 寄存器 / audioI2S），
 * 不再出现「屏上 57% 但 WEB 写 12」的两套刻度。
 * 100% 显示 MAX = 0 dB = 两条链路共同满幅；db(v)=20log10(v/100) 见下方 §8.28。
 * ★§8.47 实机要求默认音量 10%（听感曲线下 gain=32 / -10 dB，不会低段无声）。
 * 旧版 12/21 档迁移仍按 old*100/21 计算，与本默认值无关。★ */
#define VOLUME_MAX       100
#define VOLUME_DEFAULT   10

/* ★§8.47 实机指定的一组出厂默认（defreset / defget / NVS 迁移共用）★
 * 集中放这里，避免同一个数字散落在 settings.cpp / WEB / 文档里对不上。 */
#define DEF_BRIGHTNESS   25      /* 背光 25% */
/* ★§8.51：A / B 拆开，A 改正向、B 保持 §8.47 的反向★ */
#define DEF_ENC_A_REVERSE 0      /* A 正向 */
#define DEF_ENC_B_REVERSE 1      /* B 反向 */
#define DEF_ENC_REVERSE  DEF_ENC_B_REVERSE  /* 兼容旧引用（WEB defEncReverse） */
#define DEF_MUTE_INVERT  0       /* 极性：宏已按硬件真实写，不需反转 */
#define CFG_DEFAULT_VER  3       /* 出厂默认方案版本（NVS 键 cfgv3） */
#define VOLUME_LEGACY_MAX 21            /* 旧 NVS 值 0..21，用于迁移 */
#define BRIGHTNESS_MAX  100
#define ENC_POLL_MS       1      /* 1 ms 正交轮询 */
#define ENC_SHORT_MS    450      /* 短按判定上限 */
#define ENC_LONG_MS     800      /* 长按判定下限 */
#define ENC_DOUBLE_MS   300      /* ★双击窗口：A 第一次短按后等这么久，无第二次才执行「切预置」★ */

/* ===========================================================================
 * ★ FM 自动搜台 / 预置台（§8.33）+ §8.37 按页面分派 A 键
 *   + §8.38 AM 频率菜单（17 段）★
 *
 * 主界面手势（设置页内保持原有语义）：
 *   FM 调频   单击 A → 循环切换已保存频率；双击 → AM；长按 → 全局搜台并自动保存
 *   AM 调幅   单击 A → 短波→中波→长波 循环；双击 → 网络电台；
 *             ★长按 → 弹出 17 段频率菜单；菜单内 A 旋转选择 / A 单击确认★
 *   网络电台  单击 A → 留空无动作；双击 → FM 调频；长按 → 留空无动作
 *   频率显示在 FM 信息卡「RDS」徽章正后方
 *
 * 搜台策略：75.0→108.0 MHz 按 100 kHz 逐点调谐（331 点），每点等 FM_SCAN_SETTLE_MS
 * 后读 Get_Quality_Data 的 level(dBμV)，≥ 限值视为有效；相邻有效点取峰值
 * 合并成一台，避免同一个电台被存多次。全程非阻塞状态机，不卡 LVGL / WEB。
 * NXP 生态的 TEF6686 自动搜台同样是「逐点采样 + 灵敏度限值 + 自动保存」
 * （Megatron 固件的 FM sampling / scan sensitivity / Search & save），
 * 这里用最稳妥的软件扫描，不依赖未公开的 Search Tune 命令细节。
 * =========================================================================== */
#define FM_PRESET_MAX            64     /* 预置台上限（30K CSV 用不到，给个整数界防溢出） */
#define FM_PRESET_NAME_MAX       32     /* 台名字节数，UTF-8 约 10 个汉字 */
#define FM_PRESETS_CSV_MAX     4096    /* 单条 NVS 字符串上限，64 台约 2.7 KB 足够 */
#define FM_SCAN_STEP_KHZ        100    /* 扫描步进：FM 台间隔 100/200 kHz，100 最不漏台 */
#define FM_SCAN_SETTLE_MS        60    /* 调谐后等 RF 稳定再读场强（tef_tune 内已有 40ms） */
#define FM_SCAN_THRESHOLD_DBUV   28    /* 场强限值 dBμV：城市台通常 35~55，噪底 < 20 */
#define FM_SCAN_PEAK_MERGE       1     /* 相邻有效频点合并成一台（取峰值） */
#define FM_PRESET_DEFAULT_NAME  "FM"   /* 自动保存时若没有 RDS/自定义名，用「FM 101.10」 */
/* ★ 配网热点与本机域名（§8.29）★
 * AP_SSID   : 手机/电脑搜到的热点名，改成 SZ_Radio
 * AP_PASS   : ★空串 = 开放热点，免密码直连★
 *             arduino-esp32 的 softAP(ssid, passphrase) 只在
 *             passphrase 非空且 8..63 字节时才启用 WPA2；传 ""/NULL
 *             会以 WIFI_AUTH_OPEN 启动。★不要再改回带密码的配置★。
 *             注意开放网络下同一 WiFi 覆盖范围内任何人都能连进来，
 *             配网页面本身没有鉴权，用完建议切回「收音」策略关 WiFi。
 * MDNS_HOST : 同时用作 WiFi.setHostname() 与 MDNS.begin() 的主机名，
 *             浏览器地址即 http://sziradio-s3.local/。
 *             旧域名 http://triradio-s3.local/ 不再生效。 */
#define AP_SSID         "SZ_Radio"
#define AP_PASS         ""
#define MDNS_HOST       "sziradio-s3"
/* ★§8.58 纯 AP 配网★
 * 热点模式只发射热点、不启用 STA，AP 与 STA 不再共用一个射频、不再需要
 * 同信道跟随（§8.31 的 STA-first 在这里作废）。给配网热点一个固定信道，
 * 手机连上后信道不会变，192.168.4.1 与 sziradio-s3.local 全程稳定。 */
#define AP_CHANNEL      1

/* ---------- 可持久化设置（NVS / Preferences） ---------- */
struct Settings {
  uint8_t  brightness;          /* 0..100        */
  uint16_t fmStepKhz;           /* 50 / 100 / 200 kHz          */
  uint16_t amStepKhz[3];        /* LW / MW / SW 步进 kHz        */
  bool     encAReverse;         /* 旋钮A 正/反向 */
  bool     encBReverse;         /* 旋钮B 正/反向 */
  WifiMode wifiMode;            /* 收音 / 保持 / 热点            */
  bool     webEnabled;          /* 后台 WEB 控制台开关            */
  int8_t   tzHours;             /* 对时时区偏移，中国 = +8        */
  uint8_t  volume;              /* 0..100，100 = MAX = 0 dB（屏显刻度，NVS 不变） */
  uint8_t  fmAttenDb;           /* ★ FM/AM 链路衰减校准 0..12 dB，见 §8.28 ★ */
  uint8_t  volCurve;            /* ★§8.41 音量曲线 0=线性 1=听感(默认) 2=增强★ */
  uint8_t  netAutoRec;          /* ★§8.42 网络流断流自动重连 0/1（默认开）★ */
  bool     rdsWaitShow;         /* ★§8.50 未锁台时屏上显示完整「等待电台信息」0/1（默认开）★ */
  uint16_t screenOffSec;        /* ★§8.53 息屏时间（秒，档位见 screen_sleep.h），0=常亮★ */
  bool     muted;
  bool     muteInvert;          /* GPIO45 功放 MUTE 极性反转（现场可切） */
  bool     wifiLowNoise;        /* ★ WiFi/USB 低噪声：关 modem sleep + 降 TX + 拉长 beacon */
  uint8_t  wifiTxLevel;         /* ★ 0=2dBm 1=8.5dBm 2=13dBm 3=19.5dBm(满) */
  /* ★§8.46 电池分压比 / ADC 校准：运行时可 WEB 或串口改，写 NVS★
   * 等价于用户给的 g_state.batDiv / batCal；出厂值取 BAT_DIV_RATIO / BAT_ADC_CAL。 */
  float    batDiv;
  float    batCal;
  bool     quietLog;            /* ★ 运行时抑制高频串口打印（减少 USB CDC 干扰） */
  RadioMode lastMode;
  AmBand    lastAmBand;
  uint32_t  fmFreqKhz;
  uint32_t  amFreqKhz[3];
  uint8_t   netIndex;
  int8_t    fmPresetIndex;      /* ★§8.33 当前 FM 预置（-1 = 无选中），重启保留★ */
};

/* ---------- 三模式收音机 · 屏上/ WEB 共用显示串长度 ---------- */
#define FM_PRESET_LABEL_MAX  (FM_PRESET_NAME_MAX + 1)

/* ==========================================================================
 * ★ 双链路响度统一（§8.28） + 听感音量曲线（§8.41）★
 *
 * 【§8.28 修的是什么】
 *   TEF6686 的 AUDIO_Set_Volume 是「有正增益」的模拟音量（-60 .. +24 dB）；
 *   ESP32-audioI2S 的 setVolume() 只是「纯衰减系数」gain/100（最大 1.0 = 0 dB，
 *   永远不能放大）。旧版把同一个 0..100 直接喂两条链路，而 TEF 的映射是
 *     57% → 0 dB，100% → +24 dB
 *   于是同一个刻度下 100% 处差 24 dB —— 这就是「FM/AM 切到网络偏小」的根因。
 *   修复：把 TEF 的目标 dB 定义成「网络侧线性衰减的等效 dB」，两条链路同源。
 *
 * 【§8.41 修的是什么 · 实机「网络电台要开到 30 才有声音」】
 *   §8.28 把整个系统统一到★线性幅度★ gain=v，等效 dB = 20log10(v/100)。
 *   这条曲线在低段衰减极快，人耳听感上几乎无声：
 *     v=1 → -40 dB   v=5 → -26 dB   v=10 → -20 dB   v=20 → -14 dB   v=30 → -10 dB
 *   再加上 CS4345 模拟输出 / 功放增益本就偏小，于是要拧到 30 才听得出声。
 *   注意：能开到 30 出声，说明解码、I2S、MUTE、功放全通，★不是硬件故障★；
 *   网络侧 setVolume() 只能衰减不能放大，软件上唯一能做的就是★重塑曲线★。
 *
 * 【修复】把「屏显刻度 v」与「等效幅度 gain」解耦：
 *     gain = VOL_GAIN_LUT[curve][v]        （0..100，曲线可调、运行时可切）
 *     db   = 20log10(gain/100)             （复用 §8.28 查表，索引改成 gain）
 *     TEF  写 db 到 AUDIO_Set_Volume
 *     网络 写 setVolume(gain)（setVolumeSteps(100) 不变）
 *   两条链路仍由★同一个 gain★驱动，声压继续严格一致（≤0.5 dB 舍入误差），
 *   不会退回 §8.28 之前「网络比 FM/AM 小 24 dB」的老问题。
 *
 *   三条曲线（默认 听感）：
 *     LINEAR  k=1.0  gain=v            → 与 §8.28 旧行为逐档完全一致，可现场回退
 *     PERCEPT k=0.5  gain=10√v        → v=5 -13dB / v=10 -10dB / v=30 -5dB
 *                                       ★10% 就达到旧 30% 的响度★
 *     BOOST   k=0.4  gain=100(v/100)^.4 → 低段再抬 3~6dB，给增益偏低的功放
 *   v=0 → gain=0 → -60 dB / setVolume(0) 静音；v=100 → gain=100 → 0 dB = MAX，
 *   ★三条曲线都不放大（db ≤ 0），不引入削波★。
 *
 * 【为什么仍用查表】避免浮点与 libm 链接，编译期常量、零运行期开销；
 *   NVS 只存屏显刻度 vol100 与曲线 volcurve，切换曲线不需要迁移音量值。
 * ========================================================================== */
#define FM_ATTEN_MAX   12   /* FM/AM 链路额外衰减校准上限（dB） */

#define VOL_CURVE_LINEAR   0
#define VOL_CURVE_PERCEPT  1
#define VOL_CURVE_BOOST    2
#define VOL_CURVE_DEFAULT  VOL_CURVE_PERCEPT   /* ★实机低段无声，默认开听感曲线★ */
#define VOL_CURVE_MAX      2

/* 屏显刻度 v(0..100) → 等效幅度 gain(0..100)。三张表都单调不减、两端 0/100。 */
static const uint8_t VOL_GAIN_LUT[VOL_CURVE_MAX + 1][VOLUME_MAX + 1] = {
  { /* 0 LINEAR：旧行为，可回退 */
      0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19,
     20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39,
     40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59,
     60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79,
     80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99,
    100,
  },
  { /* 1 PERCEPT：听感（平方根），默认 */
      0, 10, 14, 17, 20, 22, 24, 26, 28, 30, 32, 33, 35, 36, 37, 39, 40, 41, 42, 44,
     45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 57, 58, 59, 60, 61, 62, 62,
     63, 64, 65, 66, 66, 67, 68, 69, 69, 70, 71, 71, 72, 73, 73, 74, 75, 75, 76, 77,
     77, 78, 79, 79, 80, 81, 81, 82, 82, 83, 84, 84, 85, 85, 86, 87, 87, 88, 88, 89,
     89, 90, 91, 91, 92, 92, 93, 93, 94, 94, 95, 95, 96, 96, 97, 97, 98, 98, 99, 99,
    100,
  },
  { /* 2 BOOST：低段更强 */
      0, 16, 21, 25, 28, 30, 32, 35, 36, 38, 40, 41, 43, 44, 46, 47, 48, 49, 50, 51,
     53, 54, 55, 56, 57, 57, 58, 59, 60, 61, 62, 63, 63, 64, 65, 66, 66, 67, 68, 69,
     69, 70, 71, 71, 72, 73, 73, 74, 75, 75, 76, 76, 77, 78, 78, 79, 79, 80, 80, 81,
     82, 82, 83, 83, 84, 84, 85, 85, 86, 86, 87, 87, 88, 88, 89, 89, 90, 90, 91, 91,
     91, 92, 92, 93, 93, 94, 94, 95, 95, 95, 96, 96, 97, 97, 98, 98, 98, 99, 99,100,
    100,
  },
};

/* 等效幅度 gain → 目标 dB。
 * ★这张表就是 §8.28 的 20log10 查表，只是索引含义从「屏显刻度 v」
 *   变成「等效幅度 gain」★；所以 LINEAR(gain=v) 逐档与旧版完全一致。
 * gain=0 特例 -60 dB（TEF 最低 / 网络 setVolume(0) 静音）。 */
static const int8_t VOL_DB_LUT[VOLUME_MAX + 1] = {
    -60,-40,-34,-30,-28,-26,-24,-23,-22,-21,-20,-19,-18,-18,-17,-16,-16,-15,-15,-14,
    -14,-14,-13,-13,-12,-12,-12,-11,-11,-11,-10,-10,-10,-10, -9, -9, -9, -9, -8, -8,
     -8, -8, -8, -7, -7, -7, -7, -7, -6, -6, -6, -6, -6, -6, -5, -5, -5, -5, -5, -5,
     -4, -4, -4, -4, -4, -4, -4, -3, -3, -3, -3, -3, -3, -3, -3, -2, -2, -2, -2, -2,
     -2, -2, -2, -2, -2, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,  0,  0,  0,  0,  0,
      0,
};

/* 屏显刻度 → 实际写给 audioI2S 的幅度值 */
static inline uint8_t volume_gain(uint8_t v, uint8_t curve) {
  if (v > VOLUME_MAX) v = VOLUME_MAX;
  if (curve > VOL_CURVE_MAX) curve = VOL_CURVE_DEFAULT;
  return VOL_GAIN_LUT[curve][v];
}

/* 统一目标 dB（未扣 FM/AM 校准衰减） */
static inline int8_t volume_to_db(uint8_t v, uint8_t curve) {
  return VOL_DB_LUT[volume_gain(v, curve)];
}

/* 实际写进 TEF 的 dB：再扣掉运行期可校准的 FM/AM 衰减。
 * 只降不升（fmAttenDb 0..12），保证「FM/AM 永远不会比网络更响」。 */
static inline int8_t volume_to_tef_db(uint8_t v, uint8_t fmAttenDb, uint8_t curve) {
  int db = (int)volume_to_db(v, curve) - (int)(fmAttenDb > FM_ATTEN_MAX ? FM_ATTEN_MAX : fmAttenDb);
  if (db < -60) db = -60;
  if (db >   0) db =   0;
  return (int8_t)db;
}

/* 曲线名（WEB / volget 回显用） */
static inline const char* volume_curve_name(uint8_t curve) {
  if (curve == VOL_CURVE_LINEAR) return "线性";
  if (curve == VOL_CURVE_BOOST)  return "增强";
  return "听感";
}

/* ★ 100% 显示 MAX ★：屏上底栏 / WEB 状态 / volget 回显统一走这里 */
static inline void volume_label(uint8_t v, char* buf, size_t cap) {
  if (!buf || !cap) return;
  if (v >= VOLUME_MAX) snprintf(buf, cap, "MAX");
  else                 snprintf(buf, cap, "%u%%", (unsigned)v);
}

/* WiFi TX 功率档 → arduino-esp32 wifi_power_t 枚举索引，见 wifi_mgr.cpp */
#define WIFI_TX_MIN_DBM   2
#define WIFI_TX_DEFAULT_LEVEL  2              /* ★13 dBm：稳定优先（§8.31）★
                                              * 旧值 1 = 8.5 dBm 是「常掉线」的物理层主因之一：
                                              * ESP32 TX 范围 2..20 dBm，8.5 dBm 只有约 7 mW，
                                              * 隔一堵墙 RSSI 就掉到 -75 以下，触发 201 BEACON_TIMEOUT。
                                              * 老用户 NVS 里存着 1 也不怕：wifi_mgr.cpp 运行时有保底。 */

/* ===========================================================================
 * ★ WiFi 连接稳定性参数（§8.31）★
 * 全部是纯整数毫秒常量，集中放在这里，方便按现场环境调，不散落在状态机里。
 * 设计要点：底层 WiFi.setAutoReconnect(true) 负责秒级快速重连；应用层只做
 * 「去抖 + 长断线看门狗兜底」，两套重连不互相竞争（竞争正是「连上又掉、
 * 反复重连」的典型症状）。依据见 README §8.31 的参考资料。
 * =========================================================================== */
#define WIFI_DROP_CONFIRM_MS      1500   /* 连续断开多久才认定真掉线：滤掉扫描 / 切信道 / 回写 AP 配置的瞬时抖动 */
#define WIFI_UP_CONFIRM_MS         300   /* 连续连上多久才认定已连接，避免把一次误判当上线 */
#define WIFI_WATCHDOG_MS         25000   /* 底层自动重连也接不回时，应用层的第一次兜底 begin() */
#define WIFI_CONNECT_TIMEOUT_MS   15000  /* 每次 begin() 最多等这么久，超时进退避，不无限空等 */
#define WIFI_BACKOFF_FIRST_MS     25000  /* 兜底重连退避起点 */
#define WIFI_BACKOFF_MAX_MS       60000  /* 退避上限：1 分钟一次，杜绝重连风暴 */
#define WIFI_BACKOFF_JITTER_MS      500  /* 轻微抖动，避免多台设备同频重连 */
#define WIFI_SCAN_MIN_INTERVAL_MS  5000  /* 扫描节流：5s 内重复点「搜索附近网络」直接返回缓存 */
#define WIFI_SCAN_GRACE_MS         1500  /* 扫描切信道期间的连接状态宽限期，不计入掉线去抖 */
#define WIFI_AP_FALLBACK_MS         8000  /* §8.58 起纯 AP 立即放热点，此值仅保留供历史章节/测试引用，不再参与逻辑 */

/* ★ 稳定优先的 TX 保底（见 wifi_mgr.cpp: effective_tx_level）★
 * 需要 STA 在线时（网络电台 / 对时中 / 保持·热点策略）不低于 13 dBm；
 * FM/AM 模拟直出、不依赖网络流时才允许降一档，但也绝不低到 2 dBm。
 * 想回到旧版「低噪声优先、允许 2 dBm」的行为，把下面两个都改成 0 即可。 */
#define WIFI_TX_STABLE_FLOOR       2     /* 13 dBm：STA 在线保底 */
#define WIFI_TX_MIN_ONLINE         1     /* 8.5 dBm：任何 WiFi 开着时的绝对下限 */

/* ★ softAP beacon（见 NOISE.md / §8.31）★
 * 旧值 300/500 TU 会让连热点的手机按 100 TU 期望判定 AP 消失而主动断开。
 * 收到 150/200 TU，既保留低噪声收益，又不越客户端 beacon timeout。 */
#define WIFI_BEACON_LOW_TU         150
#define WIFI_BEACON_FMAM_TU        200
#define WIFI_BEACON_DEFAULT_TU     100

/* ---------- 网络电台节目表（运行期可编辑，见 stations.h） ----------
 * 不再是编译期 const 数组：station_list 指向 stations.cpp 管理的动态数组，
 * station_count 是可变台数（只受 30K CSV 字节数约束，不设台数上限）。
 * 所有调用点 station_list[i].name / station_count 的写法保持不变。 */
struct Station {
  const char* name;
  const char* url;
};

extern const Station* station_list;
extern uint16_t       station_count;

/* ==========================================================================
 * ★ 网络电台流韧性参数（§8.42）★
 *
 * 旧版 net_audio_loop() 只有一句 s_audio.loop()，没有任何断流恢复：
 *   · 流服务端主动断开 / evt_eof / HTTP 超时 → 库停在那里，屏上「播放」不变，
 *     实际再无声，只能手动切台或重启；
 *   · WiFi 掉线时库内 HTTP 读可能长时间阻塞主循环 → UI / WiFi 重连一起卡；
 *   · 连不上就无限 connecttohost() → 重连风暴，反而把 WiFi 打得更差。
 *
 * 本轮把「用户意图」与「库运行态」分开，加一层非阻塞看门狗：
 *   进度检测（每 NET_PROBE_MS 一次，不碰高频 loop）→ 卡死判定 → 指数退避
 *   → 延迟一拍重连（让上一帧 stopSong 被 s_audio.loop() 消化）→ 预滚静音
 *   解除 → 进度恢复后清零退避。WiFi 掉/回分别暂停/立即续播。
 *
 * 各门限都留得比正常网络抖动宽（直播流分片、ICY metaint 间隔、DNS 解析），
 * 避免 HLS / 低速流被误判；所有量都是整数常量，零浮点、零 libm。
 * ========================================================================== */
#define NET_PROBE_MS             250UL   /* 看门狗采样节流，loop() 仍每轮调用 */
#define NET_CONNECT_TIMEOUT_MS  8000UL   /* 发起连接后 8s 无进展 → 判定连接失败 */
#define NET_EOF_GRACE_MS        2000UL   /* 最近收到 evt_eof 时 !running 的快速判定 */
#define NET_EOF_RECENT_MS      10000UL   /* eof 快速路径的有效窗口 */
#define NET_STALL_MS           12000UL   /* 缓冲与播放时间同时连续不变 → 解码卡死 */
#define NET_PREROLL_MAX_MS      4000UL   /* 重连后预滚静音最长保持，超时无条件解除 */
#define NET_RETRY_MIN_MS        1500UL   /* 首次重连退避 */
#define NET_RETRY_MAX_MS       20000UL   /* 退避封顶，避免死流把 WiFi 打满 */
#define NET_RETRY_STEPS             5    /* 1.5 / 3 / 6 / 12 / 20 s */

/* 退避表：failStreak 1..5 对应，>=5 一律封顶 */
static const uint32_t NET_RETRY_BACKOFF_MS[NET_RETRY_STEPS] = {
  1500UL, 3000UL, 6000UL, 12000UL, 20000UL
};

/* 工具：把频率格式化为频率字符串 */
/* ★§8.38：band_min / band_max 移到 app_state.h ★
 * 因为 AM 模式现在要读「当前菜单段」的 app.amRangeLo / amRangeHi，
 * 而 config.h 在 AppState 定义之前，拿不到 app。三个物理波段常量仍作为
 * 未初始化（am_menu_init() 之前）的兜底。调用点 app_state.cpp / ui.cpp
 * 都已经 include app_state.h，签名完全不变。 */
static inline const char* mode_name(RadioMode m) {
  return m == MODE_FM ? "FM 调频" : (m == MODE_AM ? "AM 调幅" : "网络电台");
}
static inline const char* band_name(AmBand b) {
  return b == AM_LW ? "长波 LW" : (b == AM_MW ? "中波 MW" : "短波 SW");
}
static inline const char* wifi_mode_name(WifiMode w) {
  return w == WIFI_RADIO ? "收音" : (w == WIFI_KEEP ? "保持" : "热点");
}
