/* ===========================================================================
 * TriRadio-S3 · LVGL 8.4.x 配置文件
 *
 * 放置位置（Arduino IDE）：
 *   C:/Users/<你>/Documents/Arduino/libraries/lv_conf.h
 *   —— 与 lvgl/ 文件夹「同级」，不是放进 lvgl/ 里面。
 *
 * 本文件按 LVGL v8.4 官方 lv_conf_template.h 的全部 LV_USE_* 宏显式列出。
 * 原因：lv_conf_internal.h 会把「未定义」的控件宏补成默认 1，
 * 例如 LV_USE_ANIMIMG / LV_USE_SPINBOX / LV_USE_SPINNER 默认为 1，
 * 它们分别强制要求 LV_USE_IMG / LV_USE_TEXTAREA / LV_USE_ARC 为 1，
 * 只关依赖就会编译报 #error（本文件对应修复）。
 * 全部显式定义 = 不再依赖任何默认值，配置完全自洽。
 * =========================================================================== */
#if 1 /* Set it to "1" to enable content */

#ifndef LV_CONF_H
#define LV_CONF_H

#include <stdint.h>

/* ---------------- 颜色 / 分辨率 ---------------- */
#define LV_COLOR_DEPTH              16
#define LV_COLOR_16_SWAP             0
#define LV_COLOR_SCREEN_TRANSP       0
#define LV_HOR_RES_MAX             320   /* 8.4 中已弃用，保留兼容 */
#define LV_VER_RES_MAX             240

/* ---------------- 时基：直接用 Arduino millis() ---------------- */
#define LV_TICK_CUSTOM               1
#define LV_TICK_CUSTOM_INCLUDE      "Arduino.h"
#define LV_TICK_CUSTOM_SYS_TIME_EXPR (millis())

/* ---------------- 内存 / 刷新 ---------------- */
#define LV_MEM_SIZE            (48U * 1024U)
#define LV_MEM_ADR                   0
#define LV_DPI_DEF                 130
/* ★ 抖动修复：30ms → 33ms（≈30fps 整数节拍），与 display_lvgl_handler()
 * 的 5ms 调用间隔错开，避免刷新时刻在帧内漂移导致画面轻抖。
 * 配合 ui_update() 差异更新，SPI 活动密度反而更低。 */
#define LV_DISP_DEF_REFR_PERIOD     33
#define LV_INDEV_DEF_READ_PERIOD    30

/* ---------------- 日志 / 断言 / 调试 ---------------- */
#define LV_USE_LOG                   0
#define LV_USE_ASSERT_NULL           1
#define LV_USE_ASSERT_MALLOC         1
#define LV_USE_ASSERT_STYLE          0
#define LV_USE_ASSERT_MEM_INTEGRITY  0
#define LV_USE_ASSERT_OBJ            0
#define LV_USE_PERF_MONITOR          0
#define LV_USE_PERF_MONITOR_POS      LV_ALIGN_BOTTOM_RIGHT
#define LV_USE_MEM_MONITOR           0
#define LV_USE_MEM_MONITOR_POS       LV_ALIGN_BOTTOM_LEFT
#define LV_USE_REFR_DEBUG            0
#define LV_USE_USER_DATA             1
#define LV_USE_LARGE_COORD           0

/* ---------------- GPU（ESP32-S3 不用） ---------------- */
#define LV_USE_NEMA_GFX              0
#define LV_USE_GPU_ARM2D             0
#define LV_USE_GPU_STM32_DMA2D       0
#define LV_USE_GPU_RA6M3_G2D         0
#define LV_USE_GPU_SWM341_DMA2D      0
#define LV_USE_GPU_NXP_PXP           0
#define LV_USE_GPU_NXP_PXP_AUTO_INIT 0
#define LV_USE_GPU_NXP_VG_LITE       0
#define LV_USE_GPU_SDL               0

/* ---------------- 字体相关 ---------------- */
#define LV_USE_FONT_COMPRESSED       0
#define LV_USE_FONT_SUBPX            0
#define LV_USE_FONT_PLACEHOLDER      1
#define LV_USE_BIDI                  0
#define LV_USE_ARABIC_PERSIAN_CHARS  0
#define LV_FONT_FMT_TXT_LARGE        0   /* misans_16.c 按 20-bit bitmap_index 生成 */
#define LV_FONT_CUSTOM_DECLARE           /* 中文子集在 sketch 的 misans_16.c，用 LV_FONT_DECLARE 声明 */

#define LV_FONT_MONTSERRAT_8         0
#define LV_FONT_MONTSERRAT_10        0
#define LV_FONT_MONTSERRAT_12        0
#define LV_FONT_MONTSERRAT_14        1
/* ★§8.44：频率大字换 misans_freq48、单位换 misans_16 后，
 * 16 / 20 / 32 / 48 四档 Montserrat 全工程再无引用，全部关掉省 Flash。
 * 仅保留 14（LV_FONT_DEFAULT 与 display.cpp 的颜色测试页仍用）。 */
#define LV_FONT_MONTSERRAT_16        0
#define LV_FONT_MONTSERRAT_18        0
#define LV_FONT_MONTSERRAT_20        0
#define LV_FONT_MONTSERRAT_22        0
#define LV_FONT_MONTSERRAT_24        0
#define LV_FONT_MONTSERRAT_26        0
#define LV_FONT_MONTSERRAT_28        0
#define LV_FONT_MONTSERRAT_30        0
#define LV_FONT_MONTSERRAT_32        0
#define LV_FONT_MONTSERRAT_34        0
#define LV_FONT_MONTSERRAT_36        0
#define LV_FONT_MONTSERRAT_38        0
#define LV_FONT_MONTSERRAT_40        0
#define LV_FONT_MONTSERRAT_42        0
#define LV_FONT_MONTSERRAT_44        0
#define LV_FONT_MONTSERRAT_46        0
#define LV_FONT_MONTSERRAT_48        0
#define LV_FONT_MONTSERRAT_12_SUBPX  0
#define LV_FONT_MONTSERRAT_28_COMPRESSED 0
#define LV_FONT_DEJAVU_16_PERSIAN_HEBREW 0
#define LV_FONT_SIMSUN_16_CJK       0
#define LV_FONT_UNSCII_8            0
#define LV_FONT_UNSCII_16           0
#define LV_FONT_DEFAULT             &lv_font_montserrat_14

/* ---------------- 基础控件（本工程实际使用） ----------------
 * 这些设为 1：lv_theme_default.c / lv_widgets.h 里的条件编译会用到，
 * 打开它们可避免任何隐式依赖；不用的控件 .c 内容仍是条件编译空实现。 */
#define LV_USE_ARC                   1
#define LV_USE_BAR                   1
#define LV_USE_BTN                   1
#define LV_USE_BTNMATRIX             1
#define LV_USE_IMG                   1
#define LV_USE_LABEL                 1
#define LV_USE_LINE                  1
#define LV_USE_TEXTAREA              1

/* ---------------- 其余控件：全部显式关闭 ----------------
 * 关键三项：ANIMIMG / SPINBOX / SPINNER（模板默认为 1，会强制要求
 * IMG / TEXTAREA / ARC；显式 0 后对应头文件整段跳过，不再 #error） */
#define LV_USE_CANVAS                0
#define LV_USE_CHECKBOX              0
#define LV_USE_DROPDOWN              0
#define LV_USE_ROLLER                0
#define LV_USE_SLIDER                0
#define LV_USE_SWITCH                0
#define LV_USE_TABLE                 0
#define LV_USE_ANIMIMG               0
#define LV_USE_CALENDAR              0
#define LV_USE_CALENDAR_HEADER_ARROW     0
#define LV_USE_CALENDAR_HEADER_DROPDOWN  0
#define LV_USE_CHART                 0
#define LV_USE_COLORWHEEL            0
#define LV_USE_IMGBTN                0
#define LV_USE_KEYBOARD              0
#define LV_USE_LED                   0
#define LV_USE_LIST                  0
#define LV_USE_MENU                  0
#define LV_USE_METER                 0
#define LV_USE_MSGBOX                0
#define LV_USE_SPAN                  0
#define LV_USE_SPINBOX               0
#define LV_USE_SPINNER               0
#define LV_USE_TABVIEW               0
#define LV_USE_TILEVIEW              0
#define LV_USE_WIN                   0

/* ---------------- 主题 / 布局 ---------------- */
#define LV_USE_THEME_DEFAULT         1
#define LV_USE_THEME_BASIC           0
#define LV_USE_THEME_MONO            0
#define LV_USE_FLEX                  1
#define LV_USE_GRID                  1

/* ---------------- 文件系统 / 图片解码 / 其它 ---------------- */
#define LV_USE_FS_STDIO              0
#define LV_USE_FS_POSIX              0
#define LV_USE_FS_WIN32              0
#define LV_USE_FS_FATFS              0
#define LV_USE_FS_LITTLEFS           0
#define LV_USE_PNG                   0
#define LV_USE_BMP                   0
#define LV_USE_SJPG                  0
#define LV_USE_GIF                   0
#define LV_USE_QRCODE                0
#define LV_USE_FREETYPE              0
#define LV_USE_TINY_TTF              0
#define LV_USE_RLOTTIE               0
#define LV_USE_FFMPEG                0
#define LV_USE_SNAPSHOT              0
#define LV_USE_MONKEY                0
#define LV_USE_GRIDNAV               0
#define LV_USE_FRAGMENT              0
#define LV_USE_IMGFONT               0
#define LV_USE_MSG                   0
#define LV_USE_IME_PINYIN            0

/* ---------------- Demo ---------------- */
#define LV_USE_DEMO_WIDGETS          0
#define LV_USE_DEMO_KEYPAD_AND_ENCODER 0
#define LV_USE_DEMO_BENCHMARK        0
#define LV_USE_DEMO_STRESS           0
#define LV_USE_DEMO_MUSIC            0

#endif /* LV_CONF_H */
#endif /* End of "content enable" */
