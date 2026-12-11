#pragma once
/* esp_lcd + spi_master / GDMA 驱动 ST7789 320x240 横屏，LVGL 8.4 flush 对接 */
#include "config.h"

void display_init();
void display_set_brightness(uint8_t percent);
void display_lvgl_handler();            /* lv_timer_handler() 包装 */
void display_color_test();              /* 五条纯色带自检（BOOT_COLOR_TEST 时调用） */
