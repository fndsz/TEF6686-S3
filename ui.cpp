#include "ui.h"
#include "app_state.h"
#include "settings.h"
#include "encoder.h"
#include "wifi_mgr.h"
#include "net_audio.h"    /* NET_TITLE_PLACEHOLDER */
#include "fm_presets.h"   /* ★§8.34 标尺上标出已保存频率★ */
#include "am_menu.h"      /* ★§8.38 AM 频率菜单（17 段）★ */
#include "fm_scan.h"
#include "lvgl.h"
#include "ui_scroll.h"    /* ★ 通用「仅超宽才滚」滚动标签（§8.30）★ */
#include "statusbar.h"    /* ★§8.48 WiFi 图标配色纯逻辑★ */
#include "rds_ps.h"       /* ★§8.50 RDS PS 占位归一化★ */
#include "screen_sleep.h" /* ★§8.53 息屏时间档位 / 状态机★ */
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

LV_FONT_DECLARE(misans_16);
/* 模式标签页专用小号加粗字体（MiSans-Medium 等效，仅 118 字形 / 8.1KB）。
 * 只给状态栏 chipLbl 用，其余界面仍是 misans_16（Regular）。 */
LV_FONT_DECLARE(misans_16m);
/* ★§8.44 频率大字专用：MiSans-Bold-Wide 48px（横向归一，与主字库同字重）。
 * 只给 freqLbl 用；放 sketch 根目录，Arduino IDE 自动编译 .c，无需改 Makefile。 */
LV_FONT_DECLARE(misans_freq48);

/* ---------------- 配色（UI_THEME 0 深蓝主题） ---------------- */
#define C_BG     0x0B1120
#define C_CARD   0x16233A
#define C_BAR    0x111C30
#define C_LINE   0x2A3A55
#define C_TEXT   0xE6EDF7
#define C_DIM    0x8FA3C0
/* ★§8.52：三种模式色改用 statusbar.h 的徽章色常量，单一来源★
 * chipBg 与 WiFi 图标从此共用同一组数字，不可能对不上。 */
#define C_FM     SB_BADGE_C_FM
#define C_AM     SB_BADGE_C_AM
#define C_NET    SB_BADGE_C_NET

/* ---------------- 屏上滚动标签 + 物理位移换算（§8.30 / §8.32） ----------------
 * ★ 两行都「只有文本宽度超过标签时才滚动，短文本完全静止」★
 * 台名 netPlayingLbl 与 StreamTitle 曲目 netTitleLbl 共用 ui_scroll.h 的
 * 通用实现，但各自持有独立的缓存 / 宽高 / 滚动模式，互不打断对方的动画。
 * LVGL 8.4 两种长模式的判据都是「按当前字体实测像素宽度 > 标签宽度」，
 * 不是按字符数猜；水平平移不换行、不撑高对象，绝对坐标布局不受影响。
 *
 * ★ §8.32：两行方向按实机要求分开 ★
 *   台名   → LV_LABEL_LONG_SCROLL           左右往返（旧行为保持不变）
 *   曲目   → LV_LABEL_LONG_SCROLL_CIRCULAR  ★始终向左、连续循环★
 * CIRCULAR 在 LVGL 8.4 里 offset_x 从 0 单调递减到负值（本工程
 * LV_USE_BIDI=0，无 RTL 反转分支），文字从右往左走、到末尾由内部
 * 重复绘制接回，不会像往返那样「荡回去」，长曲名读起来更顺。 */
#define NET_PS_SCROLL_MODE      LV_LABEL_LONG_SCROLL            /* 台名：往返 */
#define NET_PS_ALWAYS_SCROLL    0   /* 0 = ★仅超宽才滚（当前要求）★；1 = 短文本也滚 */
#define NET_PS_SCROLL_GAP       24  /* 仅 ALWAYS=1 时生效：24 × 4.6px ≈ 110px 间隔 */
#define NET_PS_LABEL_W          138
#define NET_PS_LABEL_H          22
/* ★ StreamTitle 曲目行：灰色，y=48，原来 mk_label() 统一 CLIP 会把长曲目
 * 直接裁掉后半截。宽度与台名同为 138px，高度按原控件 18px 保持不变。
 * ★§8.32 起单独用 CIRCULAR：超边时单向向左循环滚动，不往返。★
 * 想让曲目也回到往返：把本宏改成 LV_LABEL_LONG_SCROLL 即可，其余不动。 */
#define NET_TITLE_SCROLL_MODE   LV_LABEL_LONG_SCROLL_CIRCULAR
#define NET_TITLE_LABEL_W       138
#define NET_TITLE_LABEL_H       18

/* ---------------- dBμV 下移 1.5 mm（§8.30） ----------------
 * 换算宏 MM_TO_PX() 在 config.h 屏幕定义段（点距 0.18 mm → 5.56 px/mm），
 * 1.5 mm = 15×556/1000 = 8 px。基准 y=22 → 新 y=30，标签底 52，
 * 下方信号条 y=54 仍留 2px；卡片 0..72 内不越界。
 * 若取 9 px 只剩 1 px，容易视觉贴边，所以向下取整到 8。 */
#define SIG_DBUV_Y_BASE         22
#define SIG_DBUV_Y_SHIFT_PX     MM_TO_PX(15)          /* ★ 1.5 mm → 8 px ★ */
#define SIG_DBUV_Y              (SIG_DBUV_Y_BASE + SIG_DBUV_Y_SHIFT_PX)  /* 30 */

/* ===========================================================================
 * ★§8.34 标尺上的「已保存频率」标记 ★
 *
 * 标尺内部坐标（fmamPanel y 0..174）：
 *   y=0..72   频率卡 / 强度卡
 *   y=76..82  ★本轮新增：存台小标记（3×6 小竖条）★
 *   y=82..100 当前频率游标（4×18，§8.30 位置不动）
 *   y=85..93  7 个灰色刻度
 *   y=90..92  标尺底线
 *   y=100..116 ★§8.39：75.0 / 91.5 / 108.0 三个标签★（由 update_scale 动态算）
 *   y=116..174 信息卡
 * 标记放在游标正上方且不与它重叠：游标顶 = 82，标记底 = 82，刚好接上，
 * 看起来像「刻度尺上插了一排小钉」。频率 → x 用与游标完全相同的公式
 * 2+(f-lo)*296/span，所以标记与主频率数字、游标始终对齐。
 *
 * 三种状态：
 *   搜台中 → 橙色小钉 = 本次逐个命中的频点（屏幕侧能看着它一个个点亮）
 *   平时   → 暗青小钉 = 已保存的预置；当前选中的那颗用模式强调色高亮
 *   AM / 网络 → 整排隐藏（FM 频率与 AM 标尺不同量程，不能混画）
 * 差异更新：用 FNV-1a 对「台数 + 各频率 + 模式 + 当前下标 + 搜台命中」
 * 算签名，没变化就一个 LVGL 调用都不发，不会每 200ms 闪一次。
 * =========================================================================== */
#define PRESET_MARK_Y      76
#define PRESET_MARK_W       3
#define PRESET_MARK_H       6
#define PRESET_MARK_DIM  0x2E8F98   /* 暗青：非当前的已存台（深色底上可辨） */
#define PRESET_MARK_HIT  0xFFA500   /* 橙：搜台中本次新命中 */

/* ★§8.50 屏上 RDS 占位改为「完整显示」★
 * §8.36 曾把占位映射成空串，但旧 app.rdsPs[16] 装不下 6 汉字
 * （18B + NUL = 19B），snprintf 按字节截成「等待电台信」5 字，
 * 精确 strcmp 没匹配上 → 半截文字反而摆到了 RDS 徽章后边。
 * 现在 RDS_PS_BUF 扩到 32 且占位判定改成前缀，任何变体都归一成
 * 完整的 RDS_PS_WAIT_TEXT 再上屏；真实 PS 照常显示。
 * rdswait 0 可回到 §8.36 的「右段留空」，坐标 / 字体 / 颜色全不变。 */

#define SET_ROWS 10

/* ===========================================================================
 * ★§8.38 AM 频率菜单浮层（17 段）· ★§8.51 起屏上改称「AM 频段列表」★
 *
 * 触发：AM 调幅页长按 A 弹出；菜单内 A 旋转选择、A 单击确认；
 *       再长按 A / B 短按 / B 长按 = 取消；离开 AM 自动收起。
 * §8.51：按实机要求把标题改成「频段列表」，并★删除列表内那行按键
 * 操作提示★（原 y=158 的 amMenuHint）。浮层高度 / 7 行坐标 / 底栏
 * 位置全部不动，底部改为留白。
 * 布局（scrMain 320×240，浮层 288×186，不遮挡状态栏与底栏）：
 *   x=16..304  y=26..204  ★底栏 y=206 起，留 2px，绝不重叠★
 *   标题  y=31..49   计数右对齐
 *   7 行  y=50 + i*19，每行 18px：序号+段名 / 范围 kHz（右对齐）
 *   ★§8.51 原「提示 y=184..202」整行删除，改为留白★
 * ★按需创建★：第一次弹出时才 create，之后只 show/hide 复用。
 * 开机不占 LVGL 内存池（§8.35 刚把 64 个小钉改懒创建，这里沿用同一原则），
 * 也不会反复 create/del 产生碎片。
 * =========================================================================== */
#define AM_MENU_VISIBLE     7
#define AM_MENU_BOX_X      16
#define AM_MENU_BOX_Y      26
#define AM_MENU_BOX_W     288
#define AM_MENU_BOX_H     178   /* 26..204；底栏 206 起，留 2px 不重叠 */
#define AM_MENU_SEL_BG  0x4A3208   /* 深橙：选中行 */
#define AM_MENU_IDLE_BG  C_BAR

static lv_obj_t *amMenuBox, *amMenuTitle, *amMenuCount;  /* §8.51 无 amMenuHint */
static lv_obj_t *amMenuRowBg[AM_MENU_VISIBLE];
static lv_obj_t *amMenuRowName[AM_MENU_VISIBLE];
static lv_obj_t *amMenuRowRng[AM_MENU_VISIBLE];
static bool     s_amMenuActive = false;
static bool     s_amMenuBuilt  = false;
static int      s_amMenuTop    = 0;
static uint32_t s_amMenuBg[AM_MENU_VISIBLE];
static uint32_t s_amMenuNameColor[AM_MENU_VISIBLE];
static uint32_t s_amMenuRngColor[AM_MENU_VISIBLE];

static lv_obj_t *scrMain, *scrSettings, *noticeBox, *noticeLbl;
static lv_obj_t *chipBg, *chipLbl, *clockLbl, *wifiIconLbl, *wifiRssiLbl, *batLbl;
static lv_obj_t *fmamPanel, *netPanel;
static lv_obj_t *freqLbl, *freqUnitLbl, *freqSubLbl;
static lv_obj_t *sigLbl, *stLbl, *sigBar;
static lv_obj_t *scaleTick[7], *scaleLbl[3], *scaleCursor;
/* ★§8.34：标尺上每个已保存频率一颗小钉，最多 FM_PRESET_MAX 颗★ */
static lv_obj_t *presetMark[FM_PRESET_MAX];
static int       s_lastMarkX[FM_PRESET_MAX];
static uint32_t  s_lastMarkBg[FM_PRESET_MAX];
static uint32_t  s_lastMarkSig = 0;
static bool      s_markInit    = false;
static lv_obj_t *fmInfo, *amInfo, *rdsChip, *rdsPsLbl, *rdsRtLbl, *amBandLbl, *amDescLbl;
/* ★§8.33 频率紧跟在「RDS」徽章后面 ★（54,4 与 130,4 两个 label） */
static lv_obj_t *fmChipFreqLbl, *fmChipUnitLbl;
static lv_obj_t *netListTitle, *netRowBg[6], *netRowLbl[6];
static lv_obj_t *netPlayingLbl, *netTitleLbl, *netBufLbl, *netBufBar, *netRateLbl, *netTimeLbl;
static lv_obj_t *netIpLbl;             /* ★ 播放/停止 下方的设备 IP ★ */
static lv_obj_t *hintLbl, *volLbl, *volBar, *footerBox;
static lv_obj_t *muteChip, *muteLbl, *setMuteLbl;   /* ★ 静音显示徽章 */
static lv_obj_t *setSubLbl, *setBrandLbl;
static lv_obj_t *rowBg[SET_ROWS], *rowName[SET_ROWS], *rowVal[SET_ROWS];
static lv_obj_t *scanTitle, *scanRowBg[6], *scanRowLbl[6], *scanHint;

static bool s_inSettings = false;
static bool s_inScan     = false;
static int  s_sel        = 0;
static int  s_scanSel    = 0;
static int  s_scanCount  = 0;
static char s_scanSsid[6][33];
static int  s_scanRssi[6];
static bool s_scanEnc[6];
static uint32_t s_noticeUntil = 0;

/* ★ 抖动修复③：差异更新缓存 ★
 * ui_update()/settings_refresh() 每 200ms 无条件调用，旧版直接
 * lv_label_set_text() + lv_obj_set_style_bg_color()。对栈上 char buf[]
 * 传入的动态字符串，LVGL 不会判定「内容没变」，每次都会重新排版 +
 * invalidate 对象 → 每 200ms 一次全区域重绘，肉眼就是闪/抖。
 * 这里缓存上一次的值，只有真正变化才写 LVGL。SPI 活动密度随之骤降，
 * 对上一轮的 WiFi/USB 抗干扰也是净收益。 */
static uint32_t s_lastAccent   = 0xFFFFFFFFUL;
static uint32_t s_lastVolTxtColor = 0xFFFFFFFFUL;
static uint32_t s_lastRowBg[SET_ROWS];
static bool     s_rowBgInit    = false;
static int      s_lastSigBar   = -1, s_lastVolBar = -1, s_lastBufBar = -1;
static int      s_lastCursorX  = -999;
/* s_lastMarkX / s_lastMarkBg 是 §8.34 标尺标记的位置 / 颜色缓存，初值 0，
 * 而实际 x 最小为 2、颜色非 0，所以第一次一定写进 LVGL。 */
static uint32_t s_lastScanBg[6] = {0};
static bool     s_scanBgInit    = false;
static uint32_t s_lastNetRowBg[6] = {0};
static bool     s_netRowBgInit   = false;

/* ★§8.52 模式徽章色：与 statusbar.h 的 sb_badge_color() 同源★ */
static uint32_t accent() {
  return sb_badge_color(app.mode);
}

/* ★§8.50：给屏上用的 RDS PS 归一化★
 * 占位（含旧版被截断的「等待电台信」）→ 完整 6 字 或 空串；
 * 真实 PS 原样返回。不动 app.rdsPs 本体，WEB /api/status 与串口诊断
 * 仍拿得到占位状态。返回静态常量或 app 内缓冲，生命周期安全。 */
static const char* fm_rds_ps_for_screen(const char* ps) {
  return rds_ps_for_screen(ps, cfg.rdsWaitShow);
}

/* ---------------- 基础控件工厂 ---------------- */
static lv_obj_t* mk_box(lv_obj_t* parent, int x, int y, int w, int h,
                        uint32_t bg, uint32_t radius = 8) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, lv_color_hex(bg), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_radius(o, radius, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  return o;
}

static lv_obj_t* mk_label(lv_obj_t* parent, int x, int y, int w, int h,
                          const char* text, const lv_font_t* font, uint32_t color) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_pos(l, x, y);
  lv_obj_set_size(l, w, h);
  /* ★ 字体错位修复 ★
   * LVGL 8.4 的 label 默认是 LV_LABEL_LONG_WRAP：文字超宽会自动换行并
   * 「撑高」对象。本工程所有 label 都用了固定高度 + 绝对坐标，换行后的
   * 第二行会溢出容器、压到下面的控件上，看起来就是中文重叠/错位/
   * 被横线划掉（实拍第二张照片里的 RDS 行、底栏提示行）。
   * 统一改成 CLIP：保持单行，超宽部分裁掉，绝不改变对象高度。 */
  lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
  lv_label_set_text(l, text);
  return l;
}

static lv_obj_t* mk_bar(lv_obj_t* parent, int x, int y, int w, int h, uint32_t color) {
  lv_obj_t* b = lv_bar_create(parent);
  lv_obj_set_pos(b, x, y);
  lv_obj_set_size(b, w, h);
  lv_bar_set_range(b, 0, 100);
  lv_bar_set_value(b, 0, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(b, lv_color_hex(C_LINE), 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(color), LV_PART_INDICATOR);
  lv_obj_set_style_radius(b, 4, 0);
  return b;
}

static void show(lv_obj_t* o, bool v) {
  if (!o) return;
  /* 只在实际状态翻转时才改 flag，避免重复 invalidate 造成闪烁 */
  bool hidden = lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN);
  if (v && hidden)        lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
  else if (!v && !hidden) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

/* 内容相同就不写 LVGL（strcmp 而不是指针比较：我们的文本来自栈上 buf[]） */
static inline void set_text(lv_obj_t* o, const char* s) {
  if (!o || !s) return;
  const char* cur = lv_label_get_text(o);
  if (cur && strcmp(cur, s) == 0) return;
  lv_label_set_text(o, s);
}

/* ★ 两行滚动标签各自一份状态（§8.30）★
 * 旧版这里是「一个全局 char 缓存 + 一个 set_scroll_text()」，只服务台名。
 * 现在 StreamTitle 曲目行也要滚，若共用同一缓存，A 行文本一变就会把
 * B 行的比较基准覆盖掉，两行动画互相打断。实现与三条硬规则见 ui_scroll.h。 */
static UiScrollLabel s_psScroll    = {nullptr, {0}, NET_PS_LABEL_W,    NET_PS_LABEL_H,    NET_PS_SCROLL_MODE,    NET_PS_ALWAYS_SCROLL, NET_PS_SCROLL_GAP};
static UiScrollLabel s_titleScroll = {nullptr, {0}, NET_TITLE_LABEL_W, NET_TITLE_LABEL_H, NET_TITLE_SCROLL_MODE, NET_PS_ALWAYS_SCROLL, NET_PS_SCROLL_GAP};

static inline void set_bg(lv_obj_t* o, uint32_t c, uint32_t* cache,
                          uint32_t part = LV_PART_MAIN) {
  if (!o || !cache) return;
  if (*cache == c) return;
  *cache = c;
  lv_obj_set_style_bg_color(o, lv_color_hex(c), part);
}

static inline void set_txt_color(lv_obj_t* o, uint32_t c, uint32_t* cache) {
  if (!o || !cache) return;
  if (*cache == c) return;
  *cache = c;
  lv_obj_set_style_text_color(o, lv_color_hex(c), 0);
}

static inline void set_bar(lv_obj_t* b, int v, int* cache) {
  if (!b || !cache) return;
  if (*cache == v) return;
  *cache = v;
  lv_bar_set_value(b, v, LV_ANIM_OFF);
}

static inline void set_pos_x(lv_obj_t* o, int x, int y, int* cache) {
  if (!o || !cache) return;
  if (*cache == x) return;   /* lv_obj_set_pos 会 invalidate 旧+新区域，必须防抖 */
  *cache = x;
  lv_obj_set_pos(o, x, y);
}

/* ---------------- 设置页 ---------------- */
static void settings_refresh();
static void scan_refresh();
static void adjust(int row, int dir);

static void ui_open_scan() {
  s_inScan = true;
  s_scanSel = 0;
  s_scanCount = 0;
  for (int i = 0; i < 6; i++) { s_scanSsid[i][0] = 0; s_scanRssi[i] = 0; s_scanEnc[i] = false; }
  String js = wifi_mgr_scan_json();
  /* 轻量解析：[{"ssid":"x","rssi":-52,"enc":true}, ...] */
  const char* p = js.c_str();
  while (s_scanCount < 6 && (p = strstr(p, "\"ssid\":\"")) != nullptr) {
    p += 8;
    size_t n = 0;
    while (*p && *p != '"' && n < 32) s_scanSsid[s_scanCount][n++] = *p++;
    s_scanSsid[s_scanCount][n] = 0;
    const char* r = strstr(p, "\"rssi\":");
    s_scanRssi[s_scanCount] = r ? atoi(r + 7) : -90;
    const char* e = strstr(p, "\"enc\":");
    s_scanEnc[s_scanCount] = e && strncmp(e + 6, "true", 4) == 0;
    s_scanCount++;
  }
  for (int i = 0; i < SET_ROWS; i++) {
    show(rowBg[i], false); show(rowName[i], false); show(rowVal[i], false);
  }
  show(setSubLbl, false);
  show(scanTitle, true);
  for (int i = 0; i < 6; i++) { show(scanRowBg[i], true); show(scanRowLbl[i], true); }
  show(scanHint, true);
  scan_refresh();
}

static void scan_refresh() {
  char buf[64];
  for (int i = 0; i < 6; i++) {
    bool on = (i < s_scanCount);
    show(scanRowBg[i], true);
    if (!s_scanBgInit) s_lastScanBg[i] = 0xFFFFFFFFUL;
    set_bg(scanRowBg[i], i == s_scanSel ? 0x2B3A63 : C_CARD, &s_lastScanBg[i]);
    if (on) snprintf(buf, sizeof(buf), "%d %s%s  %d", i + 1,
                     s_scanEnc[i] ? "锁 " : "  ", s_scanSsid[i], s_scanRssi[i]);
    else snprintf(buf, sizeof(buf), "%d — 无更多网络", i + 1);
    set_text(scanRowLbl[i], buf);
  }
  s_scanBgInit = true;
  set_text(scanHint, "A 选择 · 短按连接 · 加密网络请用 WEB 配网 · B 返回");
}

static void settings_refresh() {
  char v[SET_ROWS][24];
  snprintf(v[0], sizeof(v[0]), "%u %%", cfg.brightness);
  snprintf(v[1], sizeof(v[1]), "%u kHz", cfg.fmStepKhz);
  snprintf(v[2], sizeof(v[2]), "%u kHz", cfg.amStepKhz[app.amBand]);
  /* ★§8.53：设置页第 4 行由「AM 波段」换成「息屏时间」★
   * AM 波段功能本身保留：AM 页 A 单击循环短/中/长波、WEB band 命令、
   * app_cycle_am_band() 都还在，只是设置页不再占这一行。 */
  screen_off_label(cfg.screenOffSec, v[3], sizeof(v[3]));
  snprintf(v[4], sizeof(v[4]), "%s", cfg.encAReverse ? "反向" : "正向");
  snprintf(v[5], sizeof(v[5]), "%s", cfg.encBReverse ? "反向" : "正向");
  /* ★§8.58：屏上设置页直接标明热点是「纯 AP 配网」★ */
  snprintf(v[6], sizeof(v[6]), "%s",
           cfg.wifiMode == WIFI_AP ? "热点·纯AP" : wifi_mode_name(cfg.wifiMode));
  snprintf(v[7], sizeof(v[7]), "扫描 →");
  snprintf(v[8], sizeof(v[8]), "UTC%+d", cfg.tzHours);
  snprintf(v[9], sizeof(v[9]), "%s", cfg.webEnabled ? "开" : "关");
  for (int i = 0; i < SET_ROWS; i++) {
    if (!s_rowBgInit) s_lastRowBg[i] = 0xFFFFFFFFUL;
    set_bg(rowBg[i], i == s_sel ? 0x2B3A63 : C_BAR, &s_lastRowBg[i]);
    set_text(rowVal[i], v[i]);
  }
  s_rowBgInit = true;
  /* 设置页是独立 screen，没有主界面底栏，这里单独给一个静音标记 */
  show(setMuteLbl, cfg.muted);
  set_text(setSubLbl, cfg.muted ? "已静音 · A 换行 · B 改值/返回"
                               : "A 换行/改值 · B 改值/返回");
}

static void adjust(int row, int dir) {
  if (row == 0) {
    int b = (int)cfg.brightness + dir * 5;
    if (b < 0) b = 0; if (b > 100) b = 100;
    settings_set_brightness((uint8_t)b);
  } else if (row == 1) {
    const uint16_t opts[] = {50, 100, 200};
    int k = 0; for (int i = 0; i < 3; i++) if (cfg.fmStepKhz == opts[i]) k = i;
    k = (k + (dir > 0 ? 1 : 2)) % 3;
    cfg.fmStepKhz = app.fmStepKhz = opts[k];
  } else if (row == 2) {
    const uint16_t opts[] = {1, 3, 5, 9, 10};
    int k = 0; for (int i = 0; i < 5; i++) if (cfg.amStepKhz[app.amBand] == opts[i]) k = i;
    k = (k + (dir > 0 ? 1 : 4)) % 5;
    cfg.amStepKhz[app.amBand] = app.amStepKhz[app.amBand] = opts[k];
  } else if (row == 3) {
    /* ★§8.53 息屏时间：A / B 旋转循环切 6 档，立即生效★ */
    uint16_t next = screen_off_next(cfg.screenOffSec, dir);
    screen_sleep_set_seconds(next);   /* 归一写 cfg + 唤醒 / 重新计时 */
    char lb[24], n[48];
    screen_off_label(next, lb, sizeof(lb));
    snprintf(n, sizeof(n), "息屏时间：%s", lb);
    app_set_notice(n, 1500);
  } else if (row == 4) {
    cfg.encAReverse = !cfg.encAReverse;
    encoders_set_reverse(cfg.encAReverse, cfg.encBReverse);
  } else if (row == 5) {
    cfg.encBReverse = !cfg.encBReverse;
    encoders_set_reverse(cfg.encAReverse, cfg.encBReverse);
  } else if (row == 6) {
    int w = ((int)cfg.wifiMode + (dir > 0 ? 1 : 2)) % 3;
    settings_set_wifi_mode((WifiMode)w);
    app.wifiMode = cfg.wifiMode;
    char n[48]; snprintf(n, sizeof(n), "WiFi 模式：%s",
                          cfg.wifiMode == WIFI_AP ? "热点·纯AP" : wifi_mode_name(cfg.wifiMode));
    app_set_notice(n, 1500);
  } else if (row == 7) {
    app_set_notice("正在搜索 WiFi…", 1200);
    ui_open_scan();
    return;
  } else if (row == 8) {
    int t = (int)cfg.tzHours + (dir > 0 ? 1 : -1);
    if (t < -12) t = -12; if (t > 14) t = 14;
    cfg.tzHours = (int8_t)t;
  } else if (row == 9) {
    cfg.webEnabled = !cfg.webEnabled;
  }
  settings_save();
  settings_apply();
  settings_refresh();
}

/* ---------------- ★§8.38 AM 频率菜单浮层 ---------------- */
static void am_menu_build() {
  if (s_amMenuBuilt) return;
  amMenuBox = mk_box(scrMain, AM_MENU_BOX_X, AM_MENU_BOX_Y,
                     AM_MENU_BOX_W, AM_MENU_BOX_H, 0x1A2740, 12);
  /* 细边框把浮层和底下的 AM 页面分开 */
  lv_obj_set_style_border_width(amMenuBox, 1, 0);
  lv_obj_set_style_border_color(amMenuBox, lv_color_hex(C_LINE), 0);

  /* ★§8.51：频率菜单 → 频段列表（同为 4 汉字，190px 标签宽度不变）★ */
  amMenuTitle = mk_label(amMenuBox, 10, 5, 190, 18,
                         "AM 频段列表 · 17 段", &misans_16, C_AM);
  amMenuCount = mk_label(amMenuBox, 208, 5, 70, 18, "01/17", &misans_16, C_DIM);
  lv_obj_set_style_text_align(amMenuCount, LV_TEXT_ALIGN_RIGHT, 0);

  for (int i = 0; i < AM_MENU_VISIBLE; i++) {
    int y = 24 + i * 19;                 /* 相对 box：绝对 y = 50 + i*19 */
    amMenuRowBg[i]   = mk_box(amMenuBox, 6, y, 276, 18, AM_MENU_IDLE_BG, 4);
    amMenuRowName[i] = mk_label(amMenuBox, 12, y, 88, 18, "", &misans_16, C_TEXT);
    amMenuRowRng[i]  = mk_label(amMenuBox, 104, y, 172, 18, "", &misans_16, C_DIM);
    lv_obj_set_style_text_align(amMenuRowRng[i], LV_TEXT_ALIGN_RIGHT, 0);
    s_amMenuBg[i] = s_amMenuNameColor[i] = s_amMenuRngColor[i] = 0xFFFFFFFFUL;
  }
  /* ★§8.51 列表内操作提示整行删除：不创建对象、不占 LVGL 内存池★ */
  s_amMenuBuilt = true;
  show(amMenuBox, false);
}

static void am_menu_refresh() {
  if (!s_amMenuBuilt) return;
  uint8_t sel = am_menu_index();
  uint8_t total = am_menu_count();
  int top = s_amMenuTop;
  if (sel < top) top = sel;
  if (sel >= top + AM_MENU_VISIBLE) top = sel - (AM_MENU_VISIBLE - 1);
  if (top > (int)total - AM_MENU_VISIBLE) top = (int)total - AM_MENU_VISIBLE;
  if (top < 0) top = 0;
  s_amMenuTop = top;

  char b[64];
  snprintf(b, sizeof(b), "%02u/%02u", (unsigned)(sel + 1), (unsigned)total);
  set_text(amMenuCount, b);

  for (int i = 0; i < AM_MENU_VISIBLE; i++) {
    uint8_t idx = (uint8_t)(top + i);
    bool on = idx < total;
    show(amMenuRowBg[i], on);
    show(amMenuRowName[i], on);
    show(amMenuRowRng[i], on);
    if (!on) continue;
    bool isSel = (idx == sel);
    set_bg(amMenuRowBg[i], isSel ? AM_MENU_SEL_BG : AM_MENU_IDLE_BG,
           &s_amMenuBg[i]);
    set_txt_color(amMenuRowName[i], isSel ? C_AM : C_TEXT, &s_amMenuNameColor[i]);
    set_txt_color(amMenuRowRng[i],  isSel ? C_AM : C_DIM,  &s_amMenuRngColor[i]);
    snprintf(b, sizeof(b), "%02u %s", (unsigned)(idx + 1), am_menu_name(idx));
    set_text(amMenuRowName[i], b);
    snprintf(b, sizeof(b), "%lu-%lu kHz",
             (unsigned long)am_menu_lo(idx), (unsigned long)am_menu_hi(idx));
    set_text(amMenuRowRng[i], b);
  }
}

bool ui_am_menu_active() { return s_amMenuActive && app.mode == MODE_AM; }

void ui_am_menu_open() {
  if (ui_in_settings() || app.mode != MODE_AM) return;
  am_menu_build();
  s_amMenuActive = true;
  s_amMenuTop = (int)am_menu_index() - 3;
  if (s_amMenuTop < 0) s_amMenuTop = 0;
  am_menu_refresh();
  show(amMenuBox, true);
  /* ★§8.51 打开时也不再弹带操作提示的通知★ */
}

void ui_am_menu_close(bool cancelled) {
  if (!s_amMenuActive) return;
  s_amMenuActive = false;
  if (s_amMenuBuilt) show(amMenuBox, false);
  if (cancelled) app_set_notice("已取消频段列表", 1200);
}

void ui_am_menu_move(int dir) {
  if (!ui_am_menu_active()) return;
  am_menu_move(dir);          /* 只改待确认下标，不调谐、不落盘 */
  am_menu_refresh();
}

void ui_am_menu_confirm() {
  if (!ui_am_menu_active()) return;
  uint8_t idx = am_menu_index();
  s_amMenuActive = false;
  if (s_amMenuBuilt) show(amMenuBox, false);
  app_set_am_menu_band(idx);  /* 调谐 + NVS 落盘 + 通知浮层 */
}

/* ---------------- 主界面 ---------------- */
static void build_main() {
  scrMain = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(scrMain, lv_color_hex(C_BG), 0);
  lv_obj_set_style_pad_all(scrMain, 0, 0);
  lv_obj_set_style_border_width(scrMain, 0, 0);

  /* 状态栏 */
  mk_box(scrMain, 0, 0, 320, 24, C_BAR, 0);
  chipBg = mk_box(scrMain, 8, 3, 84, 18, C_FM, 9);
  /* ★ 模式标签页：字居中 + 适当加粗 ★
   * 旧值 (14,4,76,16) 是左对齐、Regular 字重，文字偏在 chip 左侧。
   * 现在 label 与 chipBg 同 x 同宽（8..92），用 LV_TEXT_ALIGN_CENTER
   * 让「FM 调频 / AM 调幅 / 网络电台」三种长度的文字都按 chip 中心 x=50
   * 自动居中，不会因 4 字 / 6 字宽度不同而左右跳。
   * 字体换成 misans_16m（Medium 等效，仅 118 字形 / 8.1KB 位图），
   * 主字库 misans_16 一个字节不改，Flash 只多约 9KB。 */
  chipLbl = mk_label(scrMain, 8, 4, 84, 16, "FM 调频", &misans_16m, 0x08131E);
  lv_obj_set_style_text_align(chipLbl, LV_TEXT_ALIGN_CENTER, 0);
  clockLbl = mk_label(scrMain, 120, 4, 80, 16, "21:08", &misans_16, C_TEXT);
  /* ★§8.46 状态栏右侧：WiFi 与电量都用 ★LVGL 内置默认图标★
   * LV_SYMBOL_WIFI / LV_SYMBOL_BATTERY_* 的码点在 U+F2xx 私有区，
   * MiSans-Bold-Wide 里没有这些字形。主字库 misans_16 的 fallback 指向
   * LV_FONT_DEFAULT(&lv_font_montserrat_14)，它自带 LVGL 的 FontAwesome
   * 符号段：图标走默认字体，文字/数字仍走 Bold-Wide，整屏字重不回退。
   * 旧版 (224,4,88,16) 一整格 "WiFi -52" 拆成两格：
   *   WiFi 图标 + RSSI   202..256 (54px)
   *   电池竖条图标 + 电量 256..312 (56px)
   * clockLbl 仍 120..200，中间 92..120 留白不变。全部走差异更新。
   *
   * ★§8.48：把 WiFi 那一格再拆成「图标 / RSSI 数字」两个 label★
   *   原因：旧版整格都是 C_DIM 灰，连上 WiFi 图标也不变色，与离线预览
   *   （图标青色、数字灰色）对不上。拆开后只给 18px 的图标 label 上色，
   *   36px 的 RSSI label 永远是 C_DIM，语义干净。
   *   202..220 图标 / 220..256 数字 / 256..312 电池：三段总宽与 §8.46
   *   完全相同，clockLbl 与 batLbl 坐标一个像素都没动。
   *   不用单 label 内联重着色，避免依赖 LVGL recolor 的版本差异。 */
  wifiIconLbl = mk_label(scrMain, 202, 4, 18, 16, LV_SYMBOL_WIFI, &misans_16, C_DIM);
  wifiRssiLbl = mk_label(scrMain, 220, 4, 36, 16, " --", &misans_16, C_DIM);
  batLbl   = mk_label(scrMain, 256, 4, 56, 16, LV_SYMBOL_BATTERY_EMPTY " --", &misans_16, C_DIM);

  fmamPanel = mk_box(scrMain, 8, 28, 304, 174, C_BG, 0);
  netPanel  = mk_box(scrMain, 8, 28, 304, 174, C_BG, 0);

  /* --- FM / AM 面板 --- */
  /* ★ MHz / kHz 重叠修复 ★
   * 旧布局：数字 label (12,2,174,52)，单位 label 放在 (138,40) —— 正好压在
   * 48px 大数字的右下角。96.30 约 128px 宽勉强错开，但 FM 101.10 /
   * AM 26100 一变宽就重叠（数字延伸到 x≈169，单位从 x=138 开始）。
   * 新布局把 72px 高的卡片切成互不交叠的两行：
   *   上行 y=0..52  频率数字（★§8.44 misans_freq48 = MiSans-Bold-Wide 48px★，
   *                 归一后最长 108.00 = 168.6px，182px 容器完整放得下）
   *   下行 y=52..70 说明(左 x=10..134) + 单位(右 x=136..192)
   * 任何频率位数、FM/AM 都不会再重叠；单位也换成了独立的完整可读区。
   * ★§8.44：大字与单位都不再用 LVGL 内置 Montserrat —— 单位改 misans_16
   * （§8.43 已换成 Bold-Wide 归一），整屏频率信息与正文同一字体体系。
   * MHz / kHz 在 misans_16 下约 36.6px，56px 标签完整可读。 */
  mk_box(fmamPanel, 0, 0, 196, 72, C_CARD, 8);
  freqLbl     = mk_label(fmamPanel, 10, 0, 182, 52, "101.10", &misans_freq48, C_FM);
  freqUnitLbl = mk_label(fmamPanel, 136, 52, 56, 18, "MHz", &misans_16, C_DIM);
  freqSubLbl  = mk_label(fmamPanel, 10, 52, 124, 18, "调谐频率", &misans_16, C_DIM);

  /* ★ ST 超格修复 + 本轮中文文案 ★
   * fmamPanel 只有 304px 宽（scrMain x=8..312）。旧布局三处越界：
   *   ① 卡片 (202,0,110,72) → 右边界 312，超出面板 8px，屏幕右边一点
   *      留白都没有；离线预览用的是 102 宽，两边本来就不一致。
   *   ② stLbl (274,4,32,18) → 右边界 306，超出面板 2px，贴着屏幕边缘。
   *   ③ 旧 "MONO" 在 MiSans 16px 下 51px，旧标签只有 32px，CLIP 会裁成
   *      "MON"，看着更像文字被格子切掉。
   *
   * 现在卡片收回 202..304（宽 102），内容区统一 208..296（左右各留 6/8px）：
   *   标题「强度」          208..240（32px，misans_16 实测 32.0）
   *   「立体声」/「单声道」 242..296（54px，右对齐）
   *   数值 / 进度条         208..296（88px，"58 dBμV" 64.6px 够）
   * ★ §8.30：dBμV 数值按实机要求下移 1.5 mm = 8 px（y 22 → 30）★
   *   标签 30..52，下方信号条 y=54 仍留 2px；卡片 0..72 内不越界。
   *   只动这一行 y，标题 / 立体声 / 信号条 / 颜色联动全部不变。
   * ★ 本轮把英文缩写换成中文 ★
   *   「立体声」「单声道」在 MiSans 16px 下都是 3×16 = 48px，比旧 MONO
   *   的 51px 还窄，54px 标签完整放得下；右端仍钉在 x=296，距卡片右
   *   边界 8px，左端 248 与标题右端 240 留 8px，不重叠、不出格。
   *   两态字数相同，右对齐位置完全不跳。坐标一字不用改。 */
  mk_box(fmamPanel, 202, 0, 102, 72, C_CARD, 8);
  mk_label(fmamPanel, 208, 4, 32, 18, "强度", &misans_16, C_DIM);
  sigLbl = mk_label(fmamPanel, 208, SIG_DBUV_Y, 88, 22, "58 dBμV", &misans_16, C_TEXT);
  stLbl  = mk_label(fmamPanel, 242, 4, 54, 18, "立体声", &misans_16, C_FM);
  /* 右对齐：不管显示「立体声」还是「单声道」（都是 48px），右端都钉在
   * x=296，不会随文案左右跳，也不会压到左边标题。 */
  lv_obj_set_style_text_align(stLbl, LV_TEXT_ALIGN_RIGHT, 0);
  sigBar = mk_bar(fmamPanel, 208, 54, 88, 8, C_FM);

  /* 刻度尺：底线 + 7 刻度 + 3 标签 + 游标 */
  mk_box(fmamPanel, 0, 90, 304, 2, C_LINE, 0);
  for (int i = 0; i < 7; i++) scaleTick[i] = mk_box(fmamPanel, 2 + i * 50, 85, 2, 8, C_DIM, 0);
  /* ★§8.39：初始文本与 update_scale() 的动态结果一致，首帧不会闪旧标签★
   * lo=FM_MIN_KHZ(75000) / mid=(lo+hi)/2(91500) / hi=108000 → 75.0 / 91.5 / 108.0 */
  scaleLbl[0] = mk_label(fmamPanel, 0, 100, 56, 16, "75.0", &misans_16, C_DIM);
  scaleLbl[1] = mk_label(fmamPanel, 128, 100, 56, 16, "91.5", &misans_16, C_DIM);
  scaleLbl[2] = mk_label(fmamPanel, 252, 100, 52, 16, "108.0", &misans_16, C_DIM);
  scaleCursor = mk_box(fmamPanel, 100, 82, 4, 18, C_FM, 1);
  /* ★§8.35 第二个实机隐患★：原实现在这里一次性预建 64 个 LVGL 对象，
   * 而 lv_conf.h 的 LV_MEM_SIZE 只有 48KB，每个 lv_obj 还要为 local
   * style 分配内存；开机明明 0 台存台却先吃掉一大块内存池。
   * 现在改成「按需创建」：presetMark[] 由 update_preset_marks() 在真正
   * 需要显示小钉时才 mk_mark() 并复用，启动阶段一个对象都不新增。
   * 视觉与坐标完全不变（§8.34 的 y=76..82 / 三态颜色 / x 公式照旧）。 */

  /* 信息卡 */
  mk_box(fmamPanel, 0, 116, 304, 58, C_CARD, 8);
  fmInfo = mk_box(fmamPanel, 0, 116, 304, 58, C_CARD, 0);
  amInfo = mk_box(fmamPanel, 0, 116, 304, 58, C_CARD, 0);
  rdsChip = mk_box(fmInfo, 6, 4, 42, 18, C_FM, 6);
  mk_label(fmInfo, 12, 5, 36, 16, "RDS", &misans_16, 0x08131E);
  /* ★§8.33 频率显示在 RDS 徽章后边 ★
   * 第一行切成四段，互不重叠：
   *   [RDS 6..48] [101.10 54..130] [MHz 130..164] [台名/RDS PS 166..298]
   * 原来 rdsPsLbl 从 54 一直占到 298，频率没有位置；现在把频率数字
   * 直接顶到徽章后面，一眼能读到「当前保存的频率」。第二行改为
   * 「预置编号 + 台名 / 搜台进度」，原来那行 RT 只是驱动里的固定占位
   * （tef_read_status 写死「正在接收 RDS 广播文本」），没有实际信息，
   * 换成对用户更有用的预置状态。 */
  fmChipFreqLbl = mk_label(fmInfo, 54, 4, 76, 20, "101.10", &misans_16, C_FM);
  fmChipUnitLbl = mk_label(fmInfo, 130, 4, 36, 20, "MHz", &misans_16, C_DIM);
  /* ★§8.36：右段初始即为空，未锁台不显示「等待电台信息」；
   * 锁台拿到真实 PS 后由 ui_update() 写入。 */
  /* ★§8.50 首帧就给完整文案（或按开关留空），不闪一下半截字★ */
  rdsPsLbl = mk_label(fmInfo, 166, 4, 132, 20,
                      cfg.rdsWaitShow ? RDS_PS_WAIT_TEXT : "", &misans_16, C_TEXT);
  rdsRtLbl = mk_label(fmInfo, 6, 28, 292, 26, "存台 00/00 · 长按A搜台", &misans_16, C_DIM);
  /* ★ AM 信息卡（按实机要求精简）★
   * 去掉「长波 LW / 中波 MW / 短波 SW」三块 chip 整行，只保留两行：
   *   上 y=6..28   当前波段 + 频率（AM / 中波 MW · 990 kHz）
   *   下 y=30..52  步进 + 链路（步进 9 kHz · 模拟直出）
   * 波段切换功能不变（§8.37 起 AM 页 A 单击 / 设置页 / WEB），屏上不占一行。 */
  amBandLbl = mk_label(amInfo, 6, 6, 292, 22, "AM / 中波 MW · 990 kHz", &misans_16, C_AM);
  amDescLbl = mk_label(amInfo, 6, 30, 292, 22, "步进 9 kHz · 模拟直出", &misans_16, C_DIM);

  /* --- 网络电台面板 --- */
  mk_box(netPanel, 0, 0, 150, 174, C_CARD, 8);
  netListTitle = mk_label(netPanel, 6, 4, 138, 18, "节目列表 (8)", &misans_16, C_NET);
  for (int i = 0; i < 6; i++) {
    netRowBg[i]  = mk_box(netPanel, 4, 24 + i * 24, 142, 22, C_BAR, 4);
    netRowLbl[i] = mk_label(netPanel, 8, 26 + i * 24, 134, 18, "", &misans_16, C_TEXT);
  }
  mk_box(netPanel, 154, 0, 150, 174, C_CARD, 8);
  mk_label(netPanel, 160, 4, 138, 18, "正在播放", &misans_16, C_DIM);
  netPlayingLbl = mk_label(netPanel, 160, 24, NET_PS_LABEL_W, NET_PS_LABEL_H,
                           "中央 音乐之声", &misans_16, C_NET);
  /* ★ 两行都「只有超宽才滚动」，但方向不同（§8.30 / §8.32）★
   * mk_label() 统一设了 CLIP，这里各自覆盖成自己的长模式并钉死固定宽高：
   * LVGL 的滚动动画只在「对象宽度固定且小于文本宽度」时启动，自适应
   * 宽度永远不会滚；短文本（短台名 / 占位曲目）则不创建动画，完全静止。
   * 滚动是水平平移，不换行、不撑高对象，下面缓冲行 / 播放行 / IP 行
   * 的绝对坐标完全不受影响。两行各自一份缓存与 mode，互不打断动画。 */
  ui_scroll_init(&s_psScroll, netPlayingLbl, NET_PS_LABEL_W, NET_PS_LABEL_H,
                 NET_PS_SCROLL_MODE, NET_PS_ALWAYS_SCROLL, NET_PS_SCROLL_GAP);
  netTitleLbl   = mk_label(netPanel, 160, 48, NET_TITLE_LABEL_W, NET_TITLE_LABEL_H,
                           NET_TITLE_PLACEHOLDER, &misans_16, C_DIM);
  /* ★ StreamTitle 曲目行：原来长曲目被 CLIP 直接裁掉后半截（§8.30 改成
   * 超边才滚），§8.32 按实机要求把方向从「往返」改成 ★单向向左循环★：
   * LV_LABEL_LONG_SCROLL_CIRCULAR 的 offset_x 只往负方向走，文字一路
   * 向左、末尾由 LVGL 内部重复绘制接回，不再荡回来；短曲目与占位静止。
   * 高度仍是原来的 18px，y=48 不变，不会压到 y=68 的缓冲行。 */
  ui_scroll_init(&s_titleScroll, netTitleLbl, NET_TITLE_LABEL_W, NET_TITLE_LABEL_H,
                 NET_TITLE_SCROLL_MODE, NET_PS_ALWAYS_SCROLL, NET_PS_SCROLL_GAP);
  netBufLbl     = mk_label(netPanel, 160, 68, 138, 18, "缓冲 78%", &misans_16, C_TEXT);
  netBufBar     = mk_bar(netPanel, 160, 88, 138, 10, C_NET);
  /* ★§8.43：归一后 "128k · AAC · 44k" 实测 142.1px（旧 Regular 127.8px），
   * 是唯一会超出 138px 的固定文案。右卡片 x=160 可用到 310，扩到 150 即可，
   * 不挪坐标、不压下方播放行；其余 138px 标签全部仍在容差内。 */
  netRateLbl    = mk_label(netPanel, 160, 104, 150, 18, "128k · AAC · 44k", &misans_16, C_DIM);
  netTimeLbl    = mk_label(netPanel, 160, 126, 138, 18, "● 播放 03:24", &misans_16, C_TEXT);
  /* ★ 播放 / 停止 正下方显示设备 IP（就是浏览器打开后台 WEB 的地址）★
   * 右卡片 y=0..174：播放行占 126..144，IP 行 146..164，底部留 10px，
   * 与上方各行互不交叠。宽 138px 放得下最长 IPv4 "255.255.255.255"(≈126px)。 */
  /* 初始占位用 0.0.0.0：首次 tick(1s) 拿到真实 IP 前不显示假地址 */
  netIpLbl      = mk_label(netPanel, 160, 146, 138, 18, "IP 0.0.0.0", &misans_16, C_NET);

  /* ★ 底栏：0–100 百分比 + 独立静音徽章 ★
   * 布局（footerBox 304×28，各区互不交叠）：
   *   x=6..198   操作提示（192px，静音时缩短为「已静音 · B 短按解除」）
   *   x=202..238 静音徽章（橙底深字「静音」，仅静音时显示）
   *   x=242..280 音量数字「57%」（38px，保证 "100%" 不被裁）
   *   x=282..302 音量条（0–100 直接就是百分比，无需再换算）
   * 旧版 x=6..238 的 hint 会压住音量区，这里收窄到 192px。 */
  footerBox = mk_box(scrMain, 8, 206, 304, 28, C_BAR, 6);
  /* ★§8.37 底栏按页面给出最短提示，全部 ≤192px 单行不裁字★ */
  hintLbl = mk_label(footerBox, 6, 5, 192, 18, "A切台·连按换页·B音量", &misans_16, C_DIM);
  muteChip = mk_box(footerBox, 202, 4, 36, 20, 0xFF6B3D, 5);
  muteLbl  = mk_label(footerBox, 203, 5, 34, 18, "静音", &misans_16, 0x1A1008);
  lv_obj_set_style_text_align(muteLbl, LV_TEXT_ALIGN_CENTER, 0);
  show(muteChip, false); show(muteLbl, false);
  /* 38px：旧的 "100%"（4 字符）放得下，新的 "MAX"（3 字符约 32px）更宽裕，
   * 两种文案都不会被 CLIP 裁掉（§8.28）。 */
  volLbl  = mk_label(footerBox, 242, 5, 38, 18, "57%", &misans_16, C_TEXT);
  volBar  = mk_bar(footerBox, 282, 10, 20, 8, C_FM);

  /* 提示浮层 */
  noticeBox = mk_box(scrMain, 36, 88, 248, 64, 0x1E2C48, 10);
  noticeLbl = mk_label(noticeBox, 12, 12, 224, 40, "", &misans_16, C_TEXT);
  show(noticeBox, false);

  show(netPanel, false);
  show(amInfo, false);
}

/* ---------------- 设置界面 ---------------- */
static void build_settings() {
  scrSettings = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(scrSettings, lv_color_hex(C_BG), 0);
  lv_obj_set_style_pad_all(scrSettings, 0, 0);
  lv_obj_set_style_border_width(scrSettings, 0, 0);

  mk_label(scrSettings, 8, 4, 140, 20, "设置", &misans_16, C_TEXT);
  /* ★ 标题行品牌：V12 → Fndsz Radio（§8.27）★
   * "Fndsz Radio" 在 MiSans 16px 下实测 88.9px（Medium 90.5px），旧标签
   * 只有 76px 会被 CLIP 成 "Fndsz Radi"。现在加宽到 96px、右端钉在
   * x=312（与 320px 屏宽留 8px），右对齐，完整显示不裁字。
   * 字体复用上一轮的 misans_16m（Medium 等效小字库，ASCII 全覆盖，
   * 不需要新字形、不增加 Flash），比正文更实，像个品牌标识。
   * 静音徽章收到 60px（"已静音" 48px 够），右端 210 不与品牌重叠。
   * 左上角「设置」两字保留；WEB 后台 h1 与串口 fw 版本串仍是 V12。 */
  setMuteLbl = mk_label(scrSettings, 150, 4, 60, 18, "已静音", &misans_16, 0xFF6B3D);
  show(setMuteLbl, false);
  setBrandLbl = mk_label(scrSettings, 216, 4, 96, 18, "Fndsz Radio", &misans_16m, C_TEXT);
  lv_obj_set_style_text_align(setBrandLbl, LV_TEXT_ALIGN_RIGHT, 0);
  setSubLbl = mk_label(scrSettings, 8, 26, 304, 18,
                       "A 换行/改值 · B 改值/返回", &misans_16, C_DIM);

  const char* names[SET_ROWS] = {
    "亮度", "FM 步进", "AM 步进", "息屏时间", "旋钮A 方向",
    "旋钮B 方向", "WiFi 模式", "WiFi 配网", "时区", "后台 WEB"
  };
  for (int i = 0; i < SET_ROWS; i++) {
    int y = 46 + i * 18;
    rowBg[i]   = mk_box(scrSettings, 8, y, 304, 17, C_BAR, 3);
    rowName[i] = mk_label(scrSettings, 14, y + 1, 150, 16, names[i], &misans_16, C_TEXT);
    rowVal[i]  = mk_label(scrSettings, 170, y + 1, 138, 16, "", &misans_16, C_NET);
  }

  scanTitle = mk_label(scrSettings, 8, 4, 200, 20, "WiFi 配网 · 可搜索网络", &misans_16, C_NET);
  for (int i = 0; i < 6; i++) {
    int y = 30 + i * 30;
    scanRowBg[i]  = mk_box(scrSettings, 8, y, 304, 28, C_CARD, 5);
    scanRowLbl[i] = mk_label(scrSettings, 14, y + 5, 292, 18, "", &misans_16, C_TEXT);
  }
  scanHint = mk_label(scrSettings, 8, 214, 304, 22, "", &misans_16, C_DIM);
  show(scanTitle, false);
  for (int i = 0; i < 6; i++) { show(scanRowBg[i], false); show(scanRowLbl[i], false); }
  show(scanHint, false);
}

void ui_init() {
  build_main();
  build_settings();
  settings_refresh();
  lv_scr_load(scrMain);
}

void ui_open_settings() {
  if (s_inSettings) return;
  s_inSettings = true;
  s_inScan = false;
  s_sel = 0;
  show(scanTitle, false);
  for (int i = 0; i < 6; i++) { show(scanRowBg[i], false); show(scanRowLbl[i], false); }
  show(scanHint, false);
  for (int i = 0; i < SET_ROWS; i++) { show(rowBg[i], true); show(rowName[i], true); show(rowVal[i], true); }
  show(setSubLbl, true);
  settings_refresh();
  lv_scr_load(scrSettings);
}

void ui_close_settings() {
  s_inSettings = false;
  s_inScan = false;
  show(scanTitle, false);
  for (int i = 0; i < 6; i++) { show(scanRowBg[i], false); show(scanRowLbl[i], false); }
  show(scanHint, false);
  for (int i = 0; i < SET_ROWS; i++) { show(rowBg[i], true); show(rowName[i], true); show(rowVal[i], true); }
  show(setSubLbl, true);
  app_state_sync_settings();
  lv_scr_load(scrMain);
}

bool ui_in_settings() { return s_inSettings; }

void ui_settings_rotate(int dir, bool fromA) {
  if (!s_inSettings) return;
  if (s_inScan) {
    if (s_scanCount) s_scanSel = (s_scanSel + dir + s_scanCount) % s_scanCount;
    scan_refresh();
    return;
  }
  if (fromA) s_sel = (s_sel + dir + SET_ROWS) % SET_ROWS;
  else adjust(s_sel, dir);
  settings_refresh();
}

void ui_settings_click() {
  if (!s_inSettings) return;
  if (s_inScan) {
    if (!s_scanCount) return;
    if (s_scanEnc[s_scanSel]) {
      ui_show_notice("加密网络请在 WEB 后台输入密码", 2600);
    } else {
      char n[48];
      snprintf(n, sizeof(n), "连接 %s …", s_scanSsid[s_scanSel]);
      ui_show_notice(n, 2200);
      wifi_mgr_save(s_scanSsid[s_scanSel], "");
    }
    return;
  }
  adjust(s_sel, 1);
}

void ui_settings_back() {
  if (!s_inSettings) return;
  if (s_inScan) {
    s_inScan = false;
    show(scanTitle, false);
    for (int i = 0; i < 6; i++) { show(scanRowBg[i], false); show(scanRowLbl[i], false); }
    show(scanHint, false);
    for (int i = 0; i < SET_ROWS; i++) { show(rowBg[i], true); show(rowName[i], true); show(rowVal[i], true); }
    show(setSubLbl, true);
    settings_refresh();
  } else {
    ui_close_settings();
  }
}

void ui_show_notice(const char* text, uint16_t ms) {
  if (!noticeLbl || !noticeBox) return;
  set_text(noticeLbl, text);
  s_noticeUntil = millis() + ms;
  show(noticeBox, true);
}

/* ---------------- 周期刷新 ---------------- */
static void update_scale(uint32_t f, uint32_t lo, uint32_t hi) {
  char b[16];
  if (app.mode == MODE_FM) {
    snprintf(b, sizeof(b), "%.1f", lo / 1000.0f); set_text(scaleLbl[0], b);
    snprintf(b, sizeof(b), "%.1f", (lo + hi) / 2000.0f); set_text(scaleLbl[1], b);
    snprintf(b, sizeof(b), "%.1f", hi / 1000.0f); set_text(scaleLbl[2], b);
  } else {
    snprintf(b, sizeof(b), "%lu", (unsigned long)lo); set_text(scaleLbl[0], b);
    snprintf(b, sizeof(b), "%lu", (unsigned long)((lo + hi) / 2)); set_text(scaleLbl[1], b);
    snprintf(b, sizeof(b), "%lu", (unsigned long)hi); set_text(scaleLbl[2], b);
  }
  uint32_t span = hi > lo ? hi - lo : 1;
  int x = 2 + (int)((uint64_t)(f - lo) * 296ULL / span);
  if (x < 2)  x = 2;
  if (x > 298) x = 298;
  set_pos_x(scaleCursor, x, 82, &s_lastCursorX);
}

/* ★§8.35 小钉专用精简工厂★：只设 4 个必要 style，比 mk_box 少两次
 * local-style 分配；3×6px 的纯色块不需要 pad_all / 多余属性。
 * 由 update_preset_marks() 懒创建，避免启动预建 64 个对象挤爆 LVGL 内存池。 */
static lv_obj_t* mk_mark(int x) {
  lv_obj_t* o = lv_obj_create(fmamPanel);
  lv_obj_set_pos(o, x, PRESET_MARK_Y);
  lv_obj_set_size(o, PRESET_MARK_W, PRESET_MARK_H);
  lv_obj_set_style_bg_color(o, lv_color_hex(PRESET_MARK_DIM), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_radius(o, 1, 0);
  return o;
}

/* ★§8.34 标尺标记：只在签名变化时重排，避免每 200ms 闪动 ★ */
static void update_preset_marks(uint32_t lo, uint32_t hi, uint32_t ac) {
  bool live = (app.mode == MODE_FM && app.fmScanActive);
  bool visible = (app.mode == MODE_FM);
  const FmPreset* l = fm_presets_list();
  uint16_t listN = fm_presets_count();
  const uint32_t* hitF = fm_scan_found_freqs();
  uint16_t hitN = live ? fm_scan_found() : 0;
  uint16_t srcN = live ? hitN : listN;
  if (srcN > FM_PRESET_MAX) srcN = FM_PRESET_MAX;

  uint32_t sig = 2166136261u;
#define MARK_SIG(v) do { sig ^= (uint32_t)(v); sig *= 16777619u; } while (0)
  MARK_SIG(app.mode); MARK_SIG(lo); MARK_SIG(hi); MARK_SIG(ac);
  MARK_SIG(srcN); MARK_SIG(live ? 1 : 0); MARK_SIG(app.fmPresetIndex);
  for (uint16_t i = 0; i < srcN; i++) MARK_SIG(live ? hitF[i] : l[i].freqKhz);
#undef MARK_SIG
  if (s_markInit && sig == s_lastMarkSig) return;
  s_markInit = true;
  s_lastMarkSig = sig;

  uint32_t span = hi > lo ? hi - lo : 1;
  for (int i = 0; i < FM_PRESET_MAX; i++) {
    bool on = visible && i < (int)srcN;
    /* ★§8.35 懒创建★：只有真的要显示这颗小钉才分配 LVGL 对象；
     * 不再显示时只隐藏、保留对象复用，不会反复 create/del 产生碎片。 */
    if (on && !presetMark[i]) presetMark[i] = mk_mark(2);
    show(presetMark[i], on);
    if (!on) continue;
    uint32_t f = live ? hitF[i] : l[i].freqKhz;
    int x = 2 + (int)((uint64_t)(f - lo) * 296ULL / span);
    if (x < 2)   x = 2;
    if (x > 298) x = 298;
    set_pos_x(presetMark[i], x, PRESET_MARK_Y, &s_lastMarkX[i]);
    uint32_t c = live ? PRESET_MARK_HIT
               : (i == app.fmPresetIndex ? ac : PRESET_MARK_DIM);
    set_bg(presetMark[i], c, &s_lastMarkBg[i]);
  }
}

void ui_update() {
  if (!scrMain) return;
  /* ★§8.38：WEB / 命令把模式切走时静默收起菜单（不弹「已取消」）★ */
  if (s_amMenuActive && app.mode != MODE_AM) {
    s_amMenuActive = false;
    if (s_amMenuBuilt) show(amMenuBox, false);
  }
  uint32_t ac = accent();
  char b[96];

  /* 状态栏 —— 全部走差异更新：内容不变就不触发 LVGL 重绘 */
  set_text(chipLbl, mode_name(app.mode));
  set_text(clockLbl, app.clockStr);
  /* ★§8.54：WiFi 图标颜色统一由 sb_wifi_display_color() 决策★
   *   已连接        → §8.52 跟随左上角 chipBg 徽章色（FM 青 / AM 橙 / 网络紫）
   *   未连 + 热点AP → ★三色呼吸★：一次呼吸(2s)换一色，青→橙→紫→青，6s 一轮
   *   其余离线      → 灰 0x8FA3C0 常亮
   * 图标文本本身恒为 LV_SYMBOL_WIFI，不需要 set_text，只改它的 text_color；
   * RSSI 数字仍走差异更新，始终 C_DIM 灰。
   * s_lastWifiCol 差异更新：切模式 / 连接态 / 热点每 2s 换色各写一次 style，
   * 其余 200ms 节拍零调用，不会让状态栏周期性闪动。WEB /api/status 调
   * 同一个函数回显，屏上与后台永远同源。 */
  if (app.wifiConnected) snprintf(b, sizeof(b), " %d", app.wifiRssi);
  else                   snprintf(b, sizeof(b), " --");
  set_text(wifiRssiLbl, b);
  {
    static uint32_t s_lastWifiCol = 0;
    uint32_t wc = sb_wifi_display_color(app.wifiConnected, app.wifiMode,
                                        app.wifiRssi, ac, millis());
    if (wc != s_lastWifiCol) {
      s_lastWifiCol = wc;
      lv_obj_set_style_text_color(wifiIconLbl, lv_color_hex(wc), 0);
    }
  }

  /* ★§8.49：热点模式下 WiFi 标志呼吸闪烁，连接上后常亮★
   * 判定优先级：已连接 > AP 呼吸 > 其余常亮。★§8.58 起热点策略是纯 AP，
   * STA 关闭、connected 恒 false，所以热点态恒呼吸。★§8.54 起 AP 呼吸态
   * 颜色改成三色循环★（由 sb_wifi_display_color() 决策），透明度仍由
   * 下面这段独立负责，两者完全解耦。
   * 透明度在 ui_update() 的 200ms 节拍里由 millis() 算三角波：周期 2s、
   * 10 档（64→255→64），不启用 LVGL 动画对象 —— 没有额外定时器，
   * 也不受 LVGL tick / 动画开关影响。s_lastWifiOpa 做差异更新：
   * 呼吸时每拍写一次（本来就要变），常亮时一帧都不写；退出呼吸只补写
   * 一次 255 恢复常亮。18px 图标以外的对象完全不受影响。 */
  {
    static uint8_t s_lastWifiOpa = 0;
    uint8_t opa = sb_wifi_opa(app.wifiConnected, app.wifiMode, millis());
    if (opa != s_lastWifiOpa) {
      s_lastWifiOpa = opa;
      lv_obj_set_style_opa(wifiIconLbl, (lv_opa_t)opa, 0);
    }
  }

  /* ★§8.46：电量用 LVGL 默认电池图标，竖条格数按 0/1/4/2/4/3/4/满 五档，
   * 旁边带百分比。ADC 未接 / 浮空 / 越界时 batValid=false → 空电池 + "--"，
   * 绝不把乱读数显示成 0% 或 100%。低电量变橙只在颜色变化时写 style，
   * 不会像旧版那样每 200ms 无条件 invalidate 造成状态栏闪烁。★ */
  {
    BatLevel lv = bat_level(app.batPct, app.batValid);
    const char* sym;
    switch (lv) {
      case BAT_LV_FULL:  sym = LV_SYMBOL_BATTERY_FULL;  break;
      case BAT_LV_3:     sym = LV_SYMBOL_BATTERY_3;     break;
      case BAT_LV_2:     sym = LV_SYMBOL_BATTERY_2;     break;
      case BAT_LV_1:     sym = LV_SYMBOL_BATTERY_1;     break;
      default:           sym = LV_SYMBOL_BATTERY_EMPTY; break;
    }
    if (app.batValid) snprintf(b, sizeof(b), "%s %u%%", sym, (unsigned)app.batPct);
    else              snprintf(b, sizeof(b), "%s --", sym);
    set_text(batLbl, b);
    static uint32_t s_lastBatCol = 0;
    uint32_t bc = (!app.batValid || app.batPct >= 20) ? C_DIM : 0xFF6B3D;
    if (bc != s_lastBatCol) {
      s_lastBatCol = bc;
      lv_obj_set_style_text_color(batLbl, lv_color_hex(bc), 0);
    }
  }

  /* 强调色相关的 6 个 style setter 只在模式切换时写一次。
   * LVGL 的 style setter 每次调用都会 invalidate 对象，旧版每 200ms
   * 无条件刷一遍，是画面周期性闪动的主要来源。 */
  if (ac != s_lastAccent) {
    s_lastAccent = ac;
    lv_obj_set_style_bg_color(chipBg, lv_color_hex(ac), 0);
    lv_obj_set_style_text_color(freqLbl, lv_color_hex(ac), 0);
    lv_obj_set_style_text_color(stLbl, lv_color_hex(ac), 0);
    lv_obj_set_style_bg_color(sigBar, lv_color_hex(ac), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(volBar, lv_color_hex(ac), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(scaleCursor, lv_color_hex(ac), 0);
  }

  bool isNet = (app.mode == MODE_NET);
  /* 切到网络电台 / AM 时把 FM 存台标记整排隐藏，避免不同量程混画 */
  if (app.mode != MODE_FM) update_preset_marks(FM_MIN_KHZ, FM_MAX_KHZ, ac);
  show(fmamPanel, !isNet);
  show(netPanel,  isNet);

  if (!isNet) {
    uint32_t f = app_current_freq_khz();
    if (app.mode == MODE_FM) {
      snprintf(b, sizeof(b), "%lu.%02lu", (unsigned long)(f / 1000), (unsigned long)((f % 1000) / 10));
      set_text(freqLbl, b);
      set_text(freqUnitLbl, "MHz");
      set_text(freqSubLbl, "调谐频率");
    } else {
      snprintf(b, sizeof(b), "%lu", (unsigned long)f);
      set_text(freqLbl, b);
      set_text(freqUnitLbl, "kHz");
      /* freqSubLbl 只有 124px，用短文案，详细信息放下面的信息卡 */
      set_text(freqSubLbl, band_name(app.amBand));
    }

    snprintf(b, sizeof(b), "%.0f dBμV", app.signalDbuV);
    set_text(sigLbl, b);
    /* 屏上用中文全称，两态都是 3 字 48px，右对齐位置完全不跳 */
    set_text(stLbl, app.stereo ? "立体声" : "单声道");
    set_bar(sigBar, (int)(app.signalDbuV > 80 ? 100 : app.signalDbuV * 100 / 80), &s_lastSigBar);

    /* ★§8.34：搜台时游标跟着扫描点走（状态机直接 tef_tune，不改
     * app.fmFreqKhz），屏上能看到游标从 75.0 一路扫到 108.0（§8.39）。 */
    uint32_t lo = band_min(app.mode, app.amBand);
    uint32_t hi = band_max(app.mode, app.amBand);
    uint32_t scaleF = (app.mode == MODE_FM && app.fmScanActive)
                        ? app.fmScanFreqKhz : f;
    update_scale(scaleF, lo, hi);
    update_preset_marks(lo, hi, ac);       /* 已保存频率标在标尺上 */
    show(fmInfo, app.mode == MODE_FM);
    show(amInfo, app.mode == MODE_AM);
    if (app.mode == MODE_FM) {
      /* ★§8.33 RDS 徽章后的频率：搜台时显示正在采样的频点，
       * 平时显示当前调谐频率（切预置时随 app_current_freq_khz 同步）。 */
      uint32_t shownF = app.fmScanActive ? app.fmScanFreqKhz : f;
      snprintf(b, sizeof(b), "%lu.%02lu",
               (unsigned long)(shownF / 1000), (unsigned long)((shownF % 1000) / 10));
      set_text(fmChipFreqLbl, b);
      set_text(fmChipUnitLbl, "MHz");
      /* 第一行右段始终留给 RDS PS，不拿它显示预置台名：
       *   (a) 保住「RDS」徽章本身的语义；
       *   (b) 这格只有 132px，WEB 可编辑的台名最长 10 个汉字 ≈ 160px，
       *       放这里会被 CLIP 裁掉。★台名放第二行（292px，完整可读）★。
       * ★§8.36：未锁台占位「等待电台信息」按实机要求删除，右段留空；
       *   真实 RDS PS 照常显示，WEB 状态行不受影响。★ */
      set_text(rdsPsLbl, fm_rds_ps_for_screen(app.rdsPs));
      /* 第二行：搜台进度 / 预置编号与台名 / 手动调谐 */
      if (app.fmScanActive) {
        snprintf(b, sizeof(b), "搜台 %lu.%02lu · 已收 %u 台 · %u%%",
                 (unsigned long)(app.fmScanFreqKhz / 1000),
                 (unsigned long)((app.fmScanFreqKhz % 1000) / 10),
                 (unsigned)app.fmScanFound, (unsigned)app.fmScanPct);
      } else if (app.fmPresetCount == 0) {
        snprintf(b, sizeof(b), "无存台 · 长按A搜台 · 连按A换模式");
      } else if (app.fmPresetIndex >= 0) {
        snprintf(b, sizeof(b), "存台 %02d/%02u %s",
                 (int)(app.fmPresetIndex + 1), (unsigned)app.fmPresetCount,
                 app.fmPresetName);
      } else {
        snprintf(b, sizeof(b), "调谐 %lu.%02lu MHz · 长按A搜台",
                 (unsigned long)(f / 1000), (unsigned long)((f % 1000) / 10));
      }
      set_text(rdsRtLbl, b);
    } else {
      /* ★§8.38：标题行直接显示当前菜单段与范围，选中后一眼能确认★ */
      snprintf(b, sizeof(b), "AM / %s %lu-%lu · %lu kHz",
               app.amMenuName,
               (unsigned long)app.amRangeLo, (unsigned long)app.amRangeHi,
               (unsigned long)f);
      set_text(amBandLbl, b);
      /* 按实机要求：只保留「步进 X kHz · 模拟直出」，不再挂操作提示 */
      snprintf(b, sizeof(b), "步进 %u kHz · 模拟直出", app.amStepKhz[app.amBand]);
      set_text(amDescLbl, b);
    }
  } else {
    /* 节目列表（6 行可见窗口） */
    int start = app.netIndex - 2;
    if (start < 0) start = 0;
    if (start > (int)station_count - 6) start = (int)station_count - 6;
    if (start < 0) start = 0;
    for (int i = 0; i < 6; i++) {
      int idx = start + i;
      snprintf(b, sizeof(b), "%d %s", idx + 1, idx < station_count ? station_list[idx].name : "—");
      set_text(netRowLbl[i], b);
      if (!s_netRowBgInit) s_lastNetRowBg[i] = 0xFFFFFFFFUL;
      set_bg(netRowBg[i], idx == app.netIndex ? C_NET : C_BAR, &s_lastNetRowBg[i]);
    }
    s_netRowBgInit = true;
    snprintf(b, sizeof(b), "节目列表 (%d)", station_count);
    set_text(netListTitle, b);
    /* ★ 两行都「只有超宽才滚动」，方向各自不同（§8.30 / §8.32）★
     * 显示串就是原始文本，不补任何空格。LVGL 用 MiSans 16px 实测像素宽：
     *   短台名「中央 音乐之声」≈ 100.6px < 138px    → 静止
     *   长台名               > 138px              → 左右往返滚动
     *   长 StreamTitle 曲目   > 138px              → ★单向向左、连续循环★
     * 把 NET_PS_ALWAYS_SCROLL 设 1 才会在尾部补 NET_PS_SCROLL_GAP 个空格，
     * 让短文本也形成跑马灯（间隔只用 ASCII 空格，字库无需补字）。
     * 两行各自持有缓存、宽高与 mode，任一行的文本变化都不会打断另一行的动画。 */
    ui_scroll_set(&s_psScroll, app.netPs);       /* 台名：往返 */
    ui_scroll_set(&s_titleScroll, app.netTitle); /* ★ 曲目：超边单向向左循环滚 ★ */
    snprintf(b, sizeof(b), "缓冲 %u%%", app.netBufferPct);
    set_text(netBufLbl, b);
    set_bar(netBufBar, (int)app.netBufferPct, &s_lastBufBar);
    snprintf(b, sizeof(b), "%luk · %s · %luk",
             (unsigned long)(app.netBitrate / 1000), app.netCodec,
             (unsigned long)(app.netSampleRate / 1000));
    set_text(netRateLbl, b);
    /* ★§8.42：播放行直接反映流韧性状态，而不是只看 app.netPlaying。
     * 退避重连期间旧版 1s 镜像会把 netPlaying 写成 false，屏上误显示
     * 「○ 停止」，用户以为死机；现在明确显示「连接中 / 重连中 / 等待 WiFi」。 */
    const NetStabilityDiag& nd = net_audio_stability_diag();
    const char* playTag;
    if      (!strcmp(nd.state, "connecting")) playTag = "连接中";
    else if (!strcmp(nd.state, "backoff"))    playTag = "重连中";
    else if (!strcmp(nd.state, "wifi-pause")) playTag = "等待 WiFi";
    else if (!strcmp(nd.state, "playing"))    playTag = "● 播放";
    else                                      playTag = "○ 停止";
    snprintf(b, sizeof(b), "%s %02lu:%02lu", playTag,
             (unsigned long)(app.netElapsed / 60), (unsigned long)(app.netElapsed % 60));
    set_text(netTimeLbl, b);
    /* ★ 播放 / 停止 下方显示当前 IP ★
     * app.ipStr[16]：STA 连上为 localIP，热点模式为 softAPIP，
     * WiFi 未连接/已关为 "0.0.0.0"（wifi_mgr_ip()）。
     * 常见地址加 "IP " 前缀便于辨认；超长地址（>12 字符，如
     * 255.255.255.255）自动省略前缀，保证 138px 内不被 CLIP 裁掉。
     * set_text 走差异更新，IP 不变时不会重绘 SPI。 */
    if (app.ipStr[0] && strlen(app.ipStr) <= 12)
      snprintf(b, sizeof(b), "IP %s", app.ipStr);
    else
      snprintf(b, sizeof(b), "%s", app.ipStr[0] ? app.ipStr : "0.0.0.0");
    set_text(netIpLbl, b);
  }

  /* ★ 底栏：0–99 百分比，100% 显示 MAX + 静音显示（§8.28）★
   * volume_label() 与 WEB / volget 回显共用一套口径，不会出现
   * 「屏上 MAX 但后台写 100%」两套刻度。MAX 三个 ASCII 约 32px，
   * 38px 标签放得下，不裁字、不影响右侧 20px 音量条。 */
  volume_label(app.volume, b, sizeof(b));
  set_text(volLbl, b);
  /* VOLUME_MAX=100，音量值本身就是百分比；仍用宏换算以防以后改刻度 */
  set_bar(volBar, (int)((uint32_t)app.volume * 100U / VOLUME_MAX), &s_lastVolBar);
  /* 静音时数字变暗 + 橙底「静音」徽章常显，三模式与设置页都看得到 */
  set_txt_color(volLbl, app.muted ? C_DIM : C_TEXT, &s_lastVolTxtColor);
  show(muteChip, app.muted);
  show(muteLbl,  app.muted);
  if (ui_am_menu_active()) {
    /* ★§8.51 底栏菜单态同步去掉按键说明，只留中性列表名★ */
    set_text(hintLbl, "AM 频段列表");
  } else if (app.muted) {
    set_text(hintLbl, "已静音 · B 短按解除");
  } else {
    /* ★§8.37 / §8.38：AM 页长按改为弹出频率菜单，底栏同步★
     * 三个文案都控制在 192px 内，沿用差异更新不会每 200ms 重绘。 */
    switch (app.mode) {
      case MODE_AM:  set_text(hintLbl, "A波段·长按列表·B音量"); break;
      case MODE_NET: set_text(hintLbl, "连按回FM·B音量/静音"); break;
      case MODE_FM:
      default:       set_text(hintLbl, "A切台·连按换页·B音量"); break;
    }
  }

  /* 提示浮层 */
  bool showNotice = (app.notice[0] && millis() < app.noticeUntil) || millis() < s_noticeUntil;
  if (app.notice[0] && millis() < app.noticeUntil) set_text(noticeLbl, app.notice);
  /* ★§8.38：菜单浮层期间不弹通知挡住列表（确认后菜单已收起，通知正常显示）★ */
  show(noticeBox, showNotice && !ui_am_menu_active());

  if (s_inSettings) settings_refresh();
}
