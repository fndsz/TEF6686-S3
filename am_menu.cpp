#include "am_menu.h"
#include "app_state.h"
#include "settings.h"
#include <Preferences.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

/* ===========================================================================
 * §8.38 17 段频率菜单 —— 严格按实机给出的清单，顺序与数字一字不改
 *
 *   LW   144-288      AM   525-1605     160M  2300-3500
 *   80M  3500-4000    SW1  4000-5500    SW2   5500-6500
 *   40M  6500-7300    SW3  7200-8000   SW4   9000-11000
 *   SW5  11000-13000  SW6  13000-14000 20M   14000-15000
 *   SW7  15000-17000  SW8  17000-18000 15M   20000-21400
 *   SW9  21400-22800  CB   26000-27000
 *
 * 两处「看起来不合理」的地方是用户原始清单的一部分，故意保留：
 *   ① 40M(6500-7300) 与 SW3(7200-8000) 重叠 7200~7300；
 *   ② SW8 截止 18000，下一段 15M 从 20000 起，中间 18000~20000 无段。
 * 另外 LW 144 低于旧 LW_MIN_KHZ(153)、CB 27000 高于旧 SW_MAX_KHZ(26100)，
 * 所以 §8.38 把 AM 模式的 band_min/band_max 改成读「当前菜单段」，
 * 旧的三大物理波段常量只作为未初始化时的兜底。
 *
 * ★§8.40：按实机新要求把第 02 段 AM 从 531-1701 改成 525-1605★。
 * 这是菜单段（逻辑分组）的范围，不是 config.h 的 MW_MIN_KHZ(531) /
 * MW_MAX_KHZ(1602) 三大物理波段兜底常量，两者互不覆盖；TEF6686 的 MW
 * 硬件自动判定范围是 522-1710 kHz，525-1605 是其合法子集。
 * =========================================================================== */
static const AmMenuBand kMenu[AM_MENU_COUNT] = {
  /*  0 */ { "LW",    144,   288, AM_LW },
  /*  1 */ { "AM",    525,  1605, AM_MW },   /* ★§8.40：原 531-1701★ */
  /*  2 */ { "160M", 2300,  3500, AM_SW },
  /*  3 */ { "80M",  3500,  4000, AM_SW },
  /*  4 */ { "SW1",  4000,  5500, AM_SW },
  /*  5 */ { "SW2",  5500,  6500, AM_SW },
  /*  6 */ { "40M",  6500,  7300, AM_SW },
  /*  7 */ { "SW3",  7200,  8000, AM_SW },
  /*  8 */ { "SW4",  9000, 11000, AM_SW },
  /*  9 */ { "SW5", 11000, 13000, AM_SW },
  /* 10 */ { "SW6", 13000, 14000, AM_SW },
  /* 11 */ { "20M", 14000, 15000, AM_SW },
  /* 12 */ { "SW7", 15000, 17000, AM_SW },
  /* 13 */ { "SW8", 17000, 18000, AM_SW },
  /* 14 */ { "15M", 20000, 21400, AM_SW },
  /* 15 */ { "SW9", 21400, 22800, AM_SW },
  /* 16 */ { "CB",  26000, 27000, AM_SW },
};

#define AM_MENU_NVS_NS   "triam"
#define AM_MENU_NVS_KEY  "seg"
#define AM_MENU_DEFAULT  1        /* 默认 AM 525-1605（原中波 990 kHz 落在此段） */

static uint8_t s_index = AM_MENU_DEFAULT;

uint8_t     am_menu_count() { return AM_MENU_COUNT; }
const char* am_menu_name(uint8_t idx) { return idx < AM_MENU_COUNT ? kMenu[idx].name : ""; }
uint32_t    am_menu_lo(uint8_t idx) { return idx < AM_MENU_COUNT ? kMenu[idx].lo : 0; }
uint32_t    am_menu_hi(uint8_t idx) { return idx < AM_MENU_COUNT ? kMenu[idx].hi : 0; }
AmBand      am_menu_phys(uint8_t idx) {
  return idx < AM_MENU_COUNT ? (AmBand)kMenu[idx].phys : AM_MW;
}
uint8_t     am_menu_index() { return s_index; }

uint8_t am_menu_move(int dir) {
  int i = (int)s_index + (dir >= 0 ? 1 : -1);
  if (i < 0) i = AM_MENU_COUNT - 1;
  if (i >= AM_MENU_COUNT) i = 0;
  s_index = (uint8_t)i;
  return s_index;
}

uint8_t am_menu_find(const char* key) {
  if (!key || !key[0]) return 0xFF;
  /* 名称优先（大小写不敏感），纯 ASCII 段名不会与数字混淆 */
  for (uint8_t i = 0; i < AM_MENU_COUNT; i++) {
    if (strcasecmp(key, kMenu[i].name) == 0) return i;
  }
  char* end = nullptr;
  long v = strtol(key, &end, 10);
  if (end == key || *end != '\0') return 0xFF;
  if (v >= 1 && v <= AM_MENU_COUNT) return (uint8_t)(v - 1);  /* 1..17 */
  if (v >= 0 && v < AM_MENU_COUNT) return (uint8_t)v;         /* 0..16 */
  return 0xFF;
}

/* 只写运行时元数据与物理波段，不调谐（调谐交给 app_set_am_menu_band） */
static void apply_meta(uint8_t idx) {
  if (idx >= AM_MENU_COUNT) idx = AM_MENU_DEFAULT;
  s_index = idx;
  const AmMenuBand* b = &kMenu[idx];
  app.amMenuIndex = idx;
  app.amRangeLo   = b->lo;
  app.amRangeHi   = b->hi;
  snprintf(app.amMenuName, sizeof(app.amMenuName), "%s", b->name);
  app.amBand      = (AmBand)b->phys;
  cfg.lastAmBand  = app.amBand;
}

void am_menu_init() {
  Preferences p;
  uint8_t idx = AM_MENU_DEFAULT;
  if (p.begin(AM_MENU_NVS_NS, true)) {
    idx = p.getUChar(AM_MENU_NVS_KEY, AM_MENU_DEFAULT);
    p.end();
  }
  if (idx >= AM_MENU_COUNT) idx = AM_MENU_DEFAULT;
  apply_meta(idx);
  Serial.printf("[AM] 频段列表：%s %lu-%lu kHz · 共 %u 段\n",
                (const char*)app.amMenuName,
                (unsigned long)app.amRangeLo, (unsigned long)app.amRangeHi,
                (unsigned)AM_MENU_COUNT);
}

uint32_t am_menu_apply(uint8_t idx) {
  /* 先记下切换物理波段之前、用户当前实际看到的频率 */
  uint32_t prev = app_current_freq_khz();
  if (idx >= AM_MENU_COUNT) idx = AM_MENU_DEFAULT;
  apply_meta(idx);
  Preferences p;
  if (p.begin(AM_MENU_NVS_NS, false)) {
    p.putUChar(AM_MENU_NVS_KEY, s_index);
    p.end();
  }
  /* 落在段内就保留（例如从 SW3 7200-8000 切到 40M 6500-7300 时 7200 仍有效），
   * 否则从该段下限开始，避免落到别的段里。 */
  if (prev >= app.amRangeLo && prev <= app.amRangeHi) return prev;
  return app.amRangeLo;
}
