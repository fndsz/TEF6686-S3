#include "display.h"
#include "settings.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "driver/spi_master.h"
#include "lvgl.h"
#include <stdlib.h>

/* ===========================================================================
 * ★ 颜色校准开关（偏色只改这里，4 个宏，不用动别的文件）★
 *
 * 实拍症状：深蓝底变亮青蓝、卡片变亮绿、白字发暗带彩边
 * 根因：ESP32 小端 LVGL 的 RGB565 buffer 被 SPI 原样按「低字节在前」送出，
 *       屏幕按「高字节在前」解释 → 每像素高低字节互换；再叠加 RGB/BGR
 *       顺序与面板反色，就成了照片里那套颜色。
 *
 * 默认组合（两轮实拍校准后的最终值）：
 *   LCD_COLOR_BYTE_SWAP = 1   flush 内逐像素交换高低字节（修第一张照片的亮绿/亮青）
 *   LCD_COLOR_ORDER_RGB = 1   面板按 RGB（原工程写的是 BGR）
 *   LCD_COLOR_INVERT    = 1   ★必须保持 1★ 这块 ST7789 模组需要 INVON 才正常
 *
 * 为什么 INVERT 必须是 1：
 *   第二张实拍里「青色数字变红、深蓝底变白、白字变黑」= 干净的按位反相
 *   (#25D0D8 → #DA2F27、#0B1120 → #F4EEDF)，说明字节序/RGB 已经正确，
 *   唯一错的是把原来 invert_color(true) 改成了 false。改回 1 即可。
 *
 * 症状 → 改动口诀（一眼定位，别乱试）：
 *   青变红 / 蓝变白 / 白变黑（纯反相） → LCD_COLOR_INVERT 取反   ← 本次
 *   红蓝对调（红变蓝、蓝变红）          → LCD_COLOR_ORDER_RGB 取反
 *   发绿发亮、颜色脏（第一张照片那样）  → LCD_COLOR_BYTE_SWAP 取反
 *   上下/左右镜像                        → LCD_COLOR_MIRROR_X / Y 取反
 *
 * 想 100% 确认：把 TriRadio-S3.ino 里的 BOOT_COLOR_TEST 改 1 编译一次，
 * 屏幕会显示纯红/纯绿/纯蓝/白/黑五条，肉眼一看就知道哪条通道错了，
 * 确认后改回 0 重新编译。
 * =========================================================================== */
#ifndef LCD_COLOR_BYTE_SWAP
#define LCD_COLOR_BYTE_SWAP  1
#endif
#ifndef LCD_COLOR_ORDER_RGB
#define LCD_COLOR_ORDER_RGB  1
#endif
#ifndef LCD_COLOR_INVERT
#define LCD_COLOR_INVERT     1
#endif
#ifndef LCD_COLOR_MIRROR_X
#define LCD_COLOR_MIRROR_X   0
#endif
#ifndef LCD_COLOR_MIRROR_Y
#define LCD_COLOR_MIRROR_Y   1
#endif

static esp_lcd_panel_io_handle_t s_io    = nullptr;
static esp_lcd_panel_handle_t    s_panel = nullptr;
static lv_disp_drv_t             s_disp_drv;
static lv_disp_draw_buf_t        s_draw_buf;
static lv_color_t*               s_buf1 = nullptr;
static lv_color_t*               s_buf2 = nullptr;

/* DMA 传输完成 → 通知 LVGL 可以复用缓冲 */
static bool notify_flush_ready(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t*, void* user_ctx) {
  lv_disp_flush_ready((lv_disp_drv_t*)user_ctx);
  return false;
}

/* 原地交换 RGB565 高低字节。
 * LVGL 8.4 的官方移植也是用 lv_draw_sw_rgb565_swap() 做同样的事；
 * 这里手写一份，避免依赖 LV_USE_DRAW_SW 的编译开关。
 * 注意：不要再改 panel_dev_config.data_endian，也不要同时设
 * LV_COLOR_16_SWAP=1，否则会「交换两次」等于没修。 */
static inline void swap_rgb565_bytes(lv_color_t* buf, size_t pixels) {
#if LCD_COLOR_BYTE_SWAP
  uint16_t* p = (uint16_t*)buf;
  for (size_t i = 0; i < pixels; i++) {
    uint16_t v = p[i];
    p[i] = (uint16_t)((v << 8) | (v >> 8));
  }
#else
  (void)buf; (void)pixels;
#endif
}

static void lvgl_flush_cb(lv_disp_drv_t* drv, const lv_area_t* area, lv_color_t* color_map) {
  /* LVGL 8.4 的 lv_disp_drv_t 没有 user_data 成员（那是 lv_indev_drv_t 才有）。
   * 直接用文件级 static s_panel，避免按错结构体取字段。 */
  (void)drv;
  int w = area->x2 - area->x1 + 1;
  int h = area->y2 - area->y1 + 1;
  if (w > 0 && h > 0) swap_rgb565_bytes(color_map, (size_t)w * (size_t)h);
  esp_lcd_panel_draw_bitmap(s_panel, area->x1, area->y1, area->x2 + 1, area->y2 + 1,
                            (const void*)color_map);
  /* 完成通知在 notify_flush_ready() 中给出，支持 GDMA 队列 */
}

void display_init() {
  pinMode(PIN_LCD_BL, OUTPUT);
  /* ★ 屏幕抖动修复① ★
   * 原来 5 kHz 背光 PWM 与 LVGL 30 ms 刷新（≈33 Hz）拍频，会在屏上产生
   * 缓慢滚动的横纹 / 整体轻微跳动，肉眼就是「有点抖」。提到 20 kHz
   * （超出人眼与 LCD 采样的敏感区，也不与 30 fps 成拍）即可消除。
   * 8 bit 分辨率不变，亮度手感不变。 */
  ledcAttach(PIN_LCD_BL, 20000, 8);      /* arduino-esp32 3.x LEDC API */
  display_set_brightness(80);

  /* ---- SPI 总线（GDMA 由 SPI_DMA_CH_AUTO 自动启用） ---- */
  spi_bus_config_t bus = {};
  bus.sclk_io_num     = PIN_LCD_SCLK;
  bus.mosi_io_num     = PIN_LCD_MOSI;
  bus.miso_io_num     = PIN_LCD_MISO;
  bus.quadwp_io_num   = -1;
  bus.quadhd_io_num   = -1;
  bus.max_transfer_sz = LCD_H_RES * 80 * sizeof(uint16_t);
  spi_bus_initialize(LCD_SPI_HOST, &bus, SPI_DMA_CH_AUTO);

  /* ---- esp_lcd panel IO ---- */
  esp_lcd_panel_io_spi_config_t io = {};
  io.cs_gpio_num          = PIN_LCD_CS;
  io.dc_gpio_num          = PIN_LCD_DC;
  io.spi_mode             = 0;
  io.pclk_hz              = LCD_PIXEL_CLK;
  io.trans_queue_depth    = 10;
  io.on_color_trans_done  = notify_flush_ready;
  io.user_ctx             = &s_disp_drv;
  io.lcd_cmd_bits         = 8;
  io.lcd_param_bits       = 8;
  esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_SPI_HOST, &io, &s_io);

  /* ---- ST7789 面板 ---- */
  esp_lcd_panel_dev_config_t panel_cfg = {};
  panel_cfg.reset_gpio_num          = PIN_LCD_RST;
#if LCD_COLOR_ORDER_RGB
  panel_cfg.rgb_ele_order           = LCD_RGB_ELEMENT_ORDER_RGB;
#else
  panel_cfg.rgb_ele_order           = LCD_RGB_ELEMENT_ORDER_BGR;
#endif
  /* 保持默认 BIG：字节序已由 swap_rgb565_bytes() 统一处理，
   * 这里改成 LITTLE 会与 flush 的交换叠加，等于双重交换 = 没修。 */
  panel_cfg.data_endian             = LCD_RGB_DATA_ENDIAN_BIG;
  panel_cfg.bits_per_pixel          = 16;
  panel_cfg.flags.reset_active_high = 0;
  esp_lcd_new_panel_st7789(s_io, &panel_cfg, &s_panel);

  esp_lcd_panel_reset(s_panel);
  esp_lcd_panel_init(s_panel);
  esp_lcd_panel_swap_xy(s_panel, true);      /* 240x320 → 320x240 横屏，方向实测正确，别动 */
  esp_lcd_panel_mirror(s_panel, LCD_COLOR_MIRROR_X ? true : false,
                                LCD_COLOR_MIRROR_Y ? true : false);
  esp_lcd_panel_invert_color(s_panel, LCD_COLOR_INVERT ? true : false);
  esp_lcd_panel_disp_on_off(s_panel, true);

  /* ---- LVGL 8.4 ---- */
  lv_init();
  const size_t bufPixels = LCD_H_RES * 40;   /* 40 行双缓冲 */
  const size_t bufBytes  = bufPixels * sizeof(lv_color_t);
  s_buf1 = (lv_color_t*)ps_malloc(bufBytes);
  s_buf2 = (lv_color_t*)ps_malloc(bufBytes);
  if (!s_buf1) s_buf1 = (lv_color_t*)malloc(bufBytes);
  if (!s_buf2) s_buf2 = (lv_color_t*)malloc(bufBytes);
  lv_disp_draw_buf_init(&s_draw_buf, s_buf1, s_buf2, bufPixels);

  lv_disp_drv_init(&s_disp_drv);
  s_disp_drv.hor_res   = LCD_H_RES;
  s_disp_drv.ver_res   = LCD_V_RES;
  s_disp_drv.flush_cb  = lvgl_flush_cb;
  s_disp_drv.draw_buf  = &s_draw_buf;
  lv_disp_drv_register(&s_disp_drv);

  Serial.printf("[LCD] SWAP=%d ORDER=%s INVERT=%d MIRROR=(%d,%d) · 320x240 横屏\n",
                LCD_COLOR_BYTE_SWAP, LCD_COLOR_ORDER_RGB ? "RGB" : "BGR",
                LCD_COLOR_INVERT, LCD_COLOR_MIRROR_X, LCD_COLOR_MIRROR_Y);
}

void display_set_brightness(uint8_t percent) {
  if (percent > 100) percent = 100;
  /* 部分背光板为低电平点亮，若亮度方向相反把下面一行改成 255 - duty */
  uint32_t duty = (uint32_t)percent * 255U / 100U;
  ledcWrite(PIN_LCD_BL, duty);
}

/* ★ 屏幕抖动修复② ★
 * 上一版为「降噪」把 lv_timer_handler() 节流到 20ms，但 LVGL 的
 * disp refr timer 周期是 LV_DISP_DEF_REFR_PERIOD(33ms)。20 与 33 不成整数倍，
 * 实际刷新间隔在 20/40ms 之间跳变 → 画面节拍不均匀，肉眼就是抖。
 * 真正决定 SPI 活动密度的不是 handler 调用频率，而是「有多少对象被
 * invalidate」——ui_update() 已改为差异更新（只在文本真变时重绘），
 * 所以这里放宽到 5ms，让 LVGL 自己的 33ms 定时器精确执行。
 * 既消除抖动，又比原来更省 SPI 传输。 */
void display_lvgl_handler() {
  static uint32_t last = 0;
  uint32_t now = millis();
  if ((uint32_t)(now - last) >= 5U) {
    last = now;
    lv_timer_handler();
  }
}

/* ---------------------------------------------------------------------------
 * 纯色自检：五条色带走完整 LVGL → flush → SPI 链路，看到什么就是最终颜色。
 * 由 TriRadio-S3.ino 里的 BOOT_COLOR_TEST 宏触发（默认 0）。
 *   正常应为：红 / 绿 / 蓝 / 白 / 黑，且白区文字清晰无彩边。
 *   红蓝互换 → 改 LCD_COLOR_ORDER_RGB
 *   绿/青怪色 → 改 LCD_COLOR_BYTE_SWAP
 *   黑白颠倒 → 改 LCD_COLOR_INVERT
 * --------------------------------------------------------------------------- */
void display_color_test() {
  lv_obj_t* s = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(s, lv_color_hex(0x000000), 0);
  lv_obj_set_style_pad_all(s, 0, 0);
  lv_obj_set_style_border_width(s, 0, 0);

  const uint32_t colors[5] = { 0xFF0000, 0x00FF00, 0x0000FF, 0xFFFFFF, 0x000000 };
  const char* labels[5]   = { "RED 红", "GREEN 绿", "BLUE 蓝", "WHITE 白", "BLACK 黑" };
  for (int i = 0; i < 5; i++) {
    lv_obj_t* b = lv_obj_create(s);
    lv_obj_set_pos(b, 0, i * 48);
    lv_obj_set_size(b, LCD_H_RES, 48);
    lv_obj_set_style_bg_color(b, lv_color_hex(colors[i]), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(b, 0, 0);
    lv_obj_set_style_radius(b, 0, 0);
    lv_obj_set_style_pad_all(b, 0, 0);

    lv_obj_t* t = lv_label_create(b);
    lv_obj_set_pos(t, 8, 14);
    lv_obj_set_style_text_font(t, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(t, lv_color_hex(i == 3 ? 0x000000 : 0xFFFFFF), 0);
    lv_label_set_text(t, labels[i]);
  }
  lv_scr_load(s);
  Serial.println("[LCD] 纯色自检：应为 红/绿/蓝/白/黑 五条；确认后把 BOOT_COLOR_TEST 改回 0");
}
