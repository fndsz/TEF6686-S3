#pragma once
/* ===========================================================================
 * §8.38 AM 频率菜单（17 段）· 数据表与运行时索引
 * ★§8.51 起屏上标题改称「AM 频段列表」，数据表与命令名 ammenu 不变★
 *
 * 按实机要求在 AM 调幅页面生成一张频率菜单，长按 A 弹出，A 旋转选择，
 * A 单击确认。范围单位 kHz，完全照抄用户给的清单（含 40M 与 SW3 的
 * 7200~7300 重叠、SW8 与 15M 之间 18000~20000 的空档、CB 到 27000），
 * 不擅自合并、不擅自补齐、不改数字。
 *
 * phys = 该段对应的 TEF6686 物理波段（只有 LW / MW / SW 三个模块），
 * 供 tef_tune() 选择调谐模块；菜单段是逻辑分组，不等于物理波段。
 * =========================================================================== */
#include "config.h"

/* AM_MENU_COUNT / AM_MENU_NAME_MAX 定义在 config.h（app_state.h 也要用） */

typedef struct AmMenuBand {
  const char* name;      /* 短名，纯 ASCII：LW / AM / 160M / SW1… / CB */
  uint16_t    lo;        /* 下限 kHz */
  uint16_t    hi;        /* 上限 kHz */
  uint8_t     phys;      /* AmBand：AM_LW / AM_MW / AM_SW */
} AmMenuBand;

uint8_t     am_menu_count();
const char* am_menu_name(uint8_t idx);
uint32_t    am_menu_lo(uint8_t idx);
uint32_t    am_menu_hi(uint8_t idx);
AmBand      am_menu_phys(uint8_t idx);
uint8_t     am_menu_index();

/* 循环移动选中项（dir=±1），返回新下标；不落盘、不调谐 */
uint8_t     am_menu_move(int dir);

/* 开机恢复：读 NVS 下标 → 写 app.amMenuIndex / amRangeLo / amRangeHi /
 * amMenuName / app.amBand / cfg.lastAmBand。必须在 app_state_load() 里、
 * app.amBand 从 cfg 恢复之后调用。 */
void        am_menu_init();

/* 把某一段设为当前段（元数据 + 物理波段 + NVS 落盘），返回建议频率：
 *   当前频率已落在该段 → 保留；否则取该段下限。
 * 真正调谐由 app_state.cpp 的 app_set_am_menu_band() 执行。 */
uint32_t    am_menu_apply(uint8_t idx);

/* 按名称或 0..16 / 1..17 数字查下标；找不到返回 0xFF（供 WEB 命令） */
uint8_t     am_menu_find(const char* key);
