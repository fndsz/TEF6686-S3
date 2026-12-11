#include "battery.h"
#include "settings.h"
#include <Arduino.h>

/* ==========================================================================
 * §8.46 电池采样：硬件侧只做「读 ADC + 平均」，换算与判读全在 battery.h
 * --------------------------------------------------------------------------
 * · PIN_BAT_ADC = GPIO3 = ADC1_CH2，需外部 1:1 分压（BAT_DIV_RATIO = 2.0）。
 *   两只脚原图未标注，占用空闲 GPIO，可按实际硬件改 config.h。
 * · 不调用 analogSetPinAttenuation()：arduino-esp32 3.x 默认 11 dB 衰减，
 *   与 BAT_ADC_VREF=3.3V 的口径一致；若实板换了衰减档，用 batcal 现场修正，
 *   不必重新编译固件（这正是用户要求「运行时可改」的用意）。
 * · PIN_AUDIO_SRC_SEL(GPIO13) 本轮★不驱动★：现有 app_set_mute() 已经用
 *   TEF 软静音做两条模拟源的互斥，再加一个 GPIO 只会引入两套状态源。
 *   宏与注释按用户原文保留，后续要接硬件时在这里补一行 digitalWrite 即可。
 * ========================================================================== */
void battery_init() {
  pinMode(PIN_BAT_ADC, INPUT);
}

/* 每 1s 由 app_tick_1s() 调一次。8 次平均抑制 ADC 抖动，不影响主循环：
 * analogRead 本身约几十微秒，UI 仍按 200ms 刷新。 */
bool battery_read(uint16_t& raw, float& volt, uint8_t& pct) {
  uint32_t sum = 0;
  for (int i = 0; i < BAT_SAMPLE_N; i++) {
    int r = analogRead(PIN_BAT_ADC);
    if (r < 0) r = 0;
    if (r > 4095) r = 4095;
    sum += (uint32_t)r;
  }
  raw  = (uint16_t)(sum / BAT_SAMPLE_N);
  volt = bat_voltage_from_raw(raw, cfg.batDiv, cfg.batCal);
  bool valid = bat_voltage_plausible(volt);
  pct  = valid ? bat_pct_from_voltage(volt) : 0;
  return valid;
}
