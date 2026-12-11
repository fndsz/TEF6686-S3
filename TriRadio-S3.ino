/* ===========================================================================
 * TriRadio-S3 · 三模式收音机固件  ·  Arduino IDE 主入口
 * FM / AM(长波·中波·短波) / 网络电台  +  双旋钮  +  后台 WEB
 *
 * 板卡  : ESP32S3 Dev Module · Flash 16MB (N16R8) · OPI PSRAM 8MB
 *        Partition Scheme: 16M Flash (3MB APP / 9.9MB FATFS) 或 "Huge APP"
 *        PSRAM: OPI PSRAM  ·  USB CDC On Boot: Enabled（可选）
 * 依赖  : arduino-esp32 3.0.x / LVGL 8.4.x / ESP32-audioI2S 3.x
 * 说明  : 详见 README.md
 * =========================================================================== */
#include "config.h"
#include "settings.h"
#include "app_state.h"
#include "display.h"
#include "ui.h"
#include "encoder.h"
#include "tef6686.h"
#include "net_audio.h"
#include "wifi_mgr.h"
#include "web.h"
#include "stations.h"
#include "screen_sleep.h"  /* ★§8.53 息屏时间状态机★ */

/* 偏色排查：改成 1 编译一次，屏幕显示 红/绿/蓝/白/黑 五条自检带；
 * 确认颜色正常后改回 0 重新编译，即恢复正常 UI。默认 0。 */
#define BOOT_COLOR_TEST  0

/* ★§8.35 启动诊断★：打印 loopTask 栈余量，用来确认大数组静态化之后
 * 8KB 任务栈不再被踩穿。PC 语法预检里 ARDUINO 未定义 → 展开成 0，
 * 不需要 FreeRTOS 头文件，check.sh 仍能跑。 */
#if defined(ARDUINO) && defined(ESP32)
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#define BOOT_STACK_FREE()  ((uint32_t)uxTaskGetStackHighWaterMark(NULL))
#else
#define BOOT_STACK_FREE()  (0u)
#endif

static uint32_t s_lastUi = 0;
static uint32_t s_lastTick = 0;

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.printf("\n===== %s %s  (%s) =====\n", TRIRADIO_FW, TRIRADIO_VERSION, TRIRADIO_BUILD);

  settings_load();
  stations_init();     /* ★ 必须先于 app_state_load：后者要读 station_count/netPs */
  app_state_load();
  /* ★§8.35：分段日志 + 栈水位。若仍崩溃，看最后打印到哪一段即可定位；
   * 栈余量若长期只有几百字节，说明还有别的大栈数组要搬。 */
  Serial.printf("[BOOT] 状态载入完成 · 任务栈余量 %u 字节\n",
                (unsigned)BOOT_STACK_FREE());

  pinMode(PIN_AMP_MUTE, OUTPUT);
  battery_init();                /* ★§8.46 GPIO3 ADC1_CH2 电池采样★ */
  app_amp_mute_pin(false);           /* 按（可翻转的）极性释放功放 MUTE */
  tef_notify_mode(app.mode);

  Serial.printf("[BOOT] 显示初始化前 · 任务栈余量 %u 字节\n",
                (unsigned)BOOT_STACK_FREE());
  display_init();          /* esp_lcd + spi_master/GDMA + LVGL 8.4 */
  Serial.printf("[BOOT] LVGL 就绪 · 任务栈余量 %u 字节\n",
                (unsigned)BOOT_STACK_FREE());
  ui_init();               /* 320x240 横屏 UI + 设置页 */
  Serial.printf("[BOOT] UI 构建完成 · 任务栈余量 %u 字节\n",
                (unsigned)BOOT_STACK_FREE());
#if BOOT_COLOR_TEST
  display_color_test();    /* 纯色带自检，确认后把上面宏改回 0 */
#endif
  encoders_init();         /* 双 EC11，1 ms 轮询 */
  tef_init();              /* TEF6686 V102 F8602，I2C GPIO6/5 */
  net_audio_init();        /* ESP32-audioI2S → I2S-TX → CS4345 */
  wifi_mgr_begin();        /* 收音 / 保持 / 热点 策略 */
  web_begin();             /* 后台 WEB 控制台 + mDNS */
  settings_apply();
  screen_sleep_init();           /* ★§8.53 在背光应用之后开始空闲计时★ */

  if (app.mode == MODE_NET) {
    app_set_mode(MODE_NET, false);       /* 会启动网络流并保持 WiFi */
  } else {
    tef_tune(app.mode, app.amBand, app_current_freq_khz(), app_current_step_khz());
  }
  app_set_mute(app.muted);               /* GPIO45 / TEF / 解码器静音同步 */
  /* ★§8.45：开机一次性打印全链路音频状态，不受 quietLog 约束。
   * 三个模式同时没声音时，这一行直接区分「静音 / 音量0 / TEF未就绪 /
   * MUTE极性」四类共同根因；若这里根本没打印，说明还在反复重启。 */
  app_audio_boot_check(BOOT_STACK_FREE());
  app_set_notice("TriRadio-S3 就绪", 2000);

  s_lastUi = s_lastTick = millis();
}

void loop() {
  encoders_poll();                       /* 1 ms 节流，正交解码 / 短按 / 长按 */
  screen_sleep_loop();                   /* ★§8.53 到期关背光 / 输入唤醒★ */
  net_audio_loop();                      /* 解码循环，必须高频调用 */
  wifi_mgr_loop();                       /* 连接策略 / 对时后关 WiFi / 重连 */
  app_fm_scan_loop();                    /* ★§8.33 FM 全频段搜台（非阻塞状态机）★ */
  web_loop();                            /* WebServer::handleClient() */

  if ((uint32_t)(millis() - s_lastTick) >= 1000UL) {
    s_lastTick = millis();
    app_tick_1s();                       /* 时钟 / 场强 / RDS / 缓冲 / NVS 落盘 */
  }
  if ((uint32_t)(millis() - s_lastUi) >= 200UL) {
    s_lastUi = millis();
    ui_update();
  }
  display_lvgl_handler();                /* lv_timer_handler() */
  delay(2);
}
