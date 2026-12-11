#pragma once
/* ===========================================================================
 * 屏上「仅超宽才滚」的通用滚动标签（§8.30 / §8.32）
 *
 * 为什么独立成文件：台名（netPlayingLbl）与 StreamTitle 曲目（netTitleLbl）
 * 是两行不同的 label，都要「短文本静止、超宽才滚」，但 ★方向不同★：
 * 台名左右往返，曲目单向向左循环。旧版 set_scroll_text() 只有一个全局
 * 缓存 s_lastNetPsScroll，若直接给第二行复用，两行会互相把对方的缓存
 * 覆盖：台名一变，曲目行以为自己没变（或反之），动画被反复重启 / 不动。
 * 这里把缓存、宽高、滚动模式按标签实例化。
 *
 * 三条硬规则（与 LVGL 8.4 行为对齐）：
 *  ① 固定宽度 + 滚动长模式：LVGL 按当前字体实测像素宽度判定，
 *    文本宽 > 对象宽才创建动画；自适应宽度永远不会滚。
 *    ★LV_LABEL_LONG_SCROLL_CIRCULAR 同样只在超宽时才 anim_start★，
 *    短文本走 else 分支 lv_anim_del() + offset.x=0，完全静止。
 *  ② 差异比较只认自己构造的显示串，绝不用 lv_label_get_text()：
 *    SCROLL/DOT 长模式下 LVGL 可能就地改写内部缓冲，用通用 set_text()
 *    会让 ui_update() 每 200ms 重写一次文本 → 动画反复重启、看着卡在原地。
 *  ③ 文本变化（尤其是「超宽 → 短」）时先切 CLIP 再写文本再切回自己的 mode：
 *    lv_label_set_long_mode() 内部会 lv_anim_del(obj, set_ofs_x_anim) 并
 *    把 offset.x/y 归零（对 CIRCULAR 同样有效），清掉上一首歌残留的偏移，
 *    短文本才真正静止。
 *
 * ★ 方向（§8.32）★：mode 按标签单独配置，两行可以不同。
 *   LV_LABEL_LONG_SCROLL           → 往返（带 playback_time，会荡回来）
 *   LV_LABEL_LONG_SCROLL_CIRCULAR → ★单向向左、连续循环★
 *     LVGL 8.4 的 lv_label_refr_text() 在超宽分支里执行
 *       lv_anim_set_values(&a, 0, -size.x - space_w * LV_LABEL_WAIT_CHAR_COUNT)
 *     offset_x 从 0 单调递减到负值，文字一路向左；末尾由 draw_main()
 *     重复绘制接回，不设 playback_time，所以永不反向。本工程
 *     lv_conf.h 里 LV_USE_BIDI=0，没有 RTL 反转分支，方向确定无疑。
 * =========================================================================== */
#include "lvgl.h"
#include <string.h>
#include <stdio.h>

#define UI_SCROLL_BUF   192   /* 容纳 netPs[96] / netTitle[64] + 强制跑马灯间隔 */

typedef struct {
  lv_obj_t* obj;
  char      last[UI_SCROLL_BUF];   /* ★ 每个标签一份，互不干扰 ★ */
  uint16_t  w, h;
  int       mode;                  /* LV_LABEL_LONG_SCROLL / _SCROLL_CIRCULAR */
  uint8_t   always;                /* 1 = 补空格让短文本也滚；0 = 仅超宽才滚 */
  uint8_t   gap;                   /* always=1 时尾部补的空格数 */
} UiScrollLabel;

/* 创建后调用：覆盖 mk_label() 统一的 CLIP，并钉死固定宽高 */
static inline void ui_scroll_init(UiScrollLabel* s, lv_obj_t* o,
                                  uint16_t w, uint16_t h, int mode,
                                  uint8_t always, uint8_t gap) {
  if (!s || !o) return;
  s->obj = o;
  s->w = w;
  s->h = h;
  s->mode = mode;
  s->always = always;
  s->gap = gap;
  s->last[0] = '\0';
  lv_label_set_long_mode(o, s->mode);
  lv_obj_set_size(o, (lv_coord_t)w, (lv_coord_t)h);
}

/* 构造显示串：always=0 原样输出；always=1 尾部补空格形成跑马灯间隔。
 * 只用 ASCII 空格，不需要给字库补字。 */
static inline void ui_scroll_build(char* out, size_t cap, const char* raw,
                                   uint8_t always, uint8_t gap) {
  if (!out || !cap) return;
  snprintf(out, cap, "%s", raw ? raw : "");
  if (!always) return;
  size_t n = strlen(out);
  for (uint8_t i = 0; i < gap && n + 1 < cap; i++) out[n++] = ' ';
  out[n] = '\0';
}

/* ui_update() 每 200ms 调用：内容不变时零 LVGL 调用，动画不中断 */
static inline void ui_scroll_set(UiScrollLabel* s, const char* raw) {
  if (!s || !s->obj) return;
  char buf[UI_SCROLL_BUF];
  ui_scroll_build(buf, sizeof(buf), raw, s->always, s->gap);
  if (strcmp(s->last, buf) == 0) return;      /* ★ 不变 → 绝不碰 LVGL ★ */
  snprintf(s->last, sizeof(s->last), "%s", buf);
  /* ★ 归零旧动画与 offset，再按新文本重新判定是否超宽 ★
   * 切回的是「本标签自己的 mode」：台名回 SCROLL 往返，
   * 曲目回 SCROLL_CIRCULAR 单向向左，两行互不串味。 */
  lv_label_set_long_mode(s->obj, LV_LABEL_LONG_CLIP);
  lv_label_set_text(s->obj, buf);
  lv_label_set_long_mode(s->obj, s->mode);
  lv_obj_set_size(s->obj, (lv_coord_t)s->w, (lv_coord_t)s->h);
}
