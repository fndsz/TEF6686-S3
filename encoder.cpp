#include "encoder.h"
#include "app_state.h"
#include "settings.h"
#include "ui.h"
#include "screen_sleep.h"  /* ★§8.53 息屏输入门★ */
#include <string.h>

struct Encoder {
  uint8_t  clk, dt, sw;
  uint8_t  lastAB;
  int      accum;
  bool     down;
  uint32_t downAt;
  bool     longFired;
  bool     reverse;
};

static Encoder s_a = { PIN_ENC_A_CLK, PIN_ENC_A_DT, PIN_ENC_A_SW, 0, 0, false, 0, false, false };
static Encoder s_b = { PIN_ENC_B_CLK, PIN_ENC_B_DT, PIN_ENC_B_SW, 0, 0, false, 0, false, false };
static uint32_t s_lastPoll = 0;
static bool     s_combo    = false;      /* A+B 同时短按 → 设置页 */
static uint32_t s_comboAt  = 0;
/* ★§8.33 双击 A / §8.37 按模式分派★：第一次短按先挂起 ENC_DOUBLE_MS，
 * 窗口内出现第二次短按 → 双击；超时没有第二次 → 才把第一次派发成单击。
 * 第一下必须记下当时的模式（s_aPendingMode），否则 300ms 内被 WEB 改了
 * 模式，单击/双击就会按新页面执行，手势飘掉。设置页内不启用延迟。 */
static bool     s_aPending     = false;
static uint32_t s_aPendingAt   = 0;
static RadioMode s_aPendingMode = MODE_FM;

/* ---------------------------------------------------------------
 * ★§8.37 AM 单击：短波 → 中波 → 长波 → 短波（按实机要求的顺序）★
 * 不用 app_cycle_am_band()（它是 LW/MW/SW 枚举顺序，默认 MW 第一下会
 * 落到 LW），这里用显式顺序表。离开 AM 时复位，重新进入 AM 第一下必为
 * 短波；WEB / 设置页改波段不影响这个「进入页面后的循环起点」。
 * --------------------------------------------------------------- */
/* ★§8.38：菜单「关闭」时 AM 页 A 单击是否仍按 §8.37 循环长/中/短波。
 * 默认 1 = 保留（三大物理波段快速切换）；设 0 = 菜单外单击无动作，
 * AM 页只有「长按弹菜单 → 旋转选 → 单击确认」一条路径。 */
#define AM_MENU_CLICK_OUTSIDE_CYCLE  1

static const AmBand kAmClickOrder[3] = { AM_SW, AM_MW, AM_LW };
static uint8_t s_amClickIdx   = 0;
static bool    s_amClickArmed = false;

static void am_click_track_mode(RadioMode m) {
  if (m != MODE_AM) { s_amClickArmed = false; s_amClickIdx = 0; }
  else if (!s_amClickArmed) { s_amClickArmed = true; s_amClickIdx = 0; }
}
static void am_click_cycle_band() {
  if (!s_amClickArmed) { s_amClickArmed = true; s_amClickIdx = 0; }
  app_set_am_band(kAmClickOrder[s_amClickIdx]);
  s_amClickIdx = (uint8_t)((s_amClickIdx + 1) % 3);
}

/* 2 位格雷码查表：index = (lastAB << 2) | ab，返回 -1 / 0 / +1 */
static const int8_t QDEC[16] = {
   0, -1,  1,  0,
   1,  0,  0, -1,
  -1,  0,  0,  1,
   0,  1, -1,  0
};

static uint8_t readAB(const Encoder& e) {
  return (uint8_t)((digitalRead(e.clk) ? 2 : 0) | (digitalRead(e.dt) ? 1 : 0));
}

static void onRotate(bool isA, int dir) {
  if (isA) {
    if (ui_in_settings()) { ui_settings_rotate(dir, true); return; }
    /* ★§8.38：频率菜单内 A 旋转 = 上下选段，不调谐频率★ */
    if (ui_am_menu_active()) { ui_am_menu_move(dir); return; }
    app_tune(dir);
  } else {
    if (ui_in_settings()) { ui_settings_rotate(dir, false); return; }
    int v = (int)app.volume + dir;
    if (v < 0) v = 0;
    if (v > VOLUME_MAX) v = VOLUME_MAX;
    app_set_volume((uint8_t)v);
  }
}

/* ★§8.37：A 单击按「当时所在页面」分派，FM 保持 §8.33 行为不变★ */
static void onShort(bool isA, RadioMode atMode) {
  if (isA) {
    /* 菜单态单击由 pollOne 直接 ui_am_menu_confirm()，这里只是兜底保护 */
    if (ui_am_menu_active()) return;
    if (ui_in_settings()) { ui_settings_click(); return; }
    switch (atMode) {
      case MODE_FM:
        app_cycle_fm_preset(1);       /* FM：循环切换已保存频率 */
        break;
      case MODE_AM:
#if AM_MENU_CLICK_OUTSIDE_CYCLE
        am_click_cycle_band();        /* §8.38 菜单外仍可短→中→长波快切 */
#endif
        break;
      case MODE_NET:
      default:
        break;                        /* 网络电台：★留空无动作★ */
    }
  } else {
    /* ★§8.38：菜单内 B 短按 = 取消，不改静音★ */
    if (ui_am_menu_active()) { ui_am_menu_close(true); return; }
    if (ui_in_settings()) ui_settings_back();
    else app_toggle_mute();
  }
}

/* ★§8.37 双击 A：AM → 网络电台，网络电台 → FM；FM 保持循环切到 AM★ */
static void onDouble(bool isA, RadioMode atMode) {
  /* ★§8.38：菜单内单击是「确认」，必须立即消费，不进双击窗口★ */
  if (!isA || ui_in_settings() || ui_am_menu_active()) return;
  RadioMode target = MODE_FM;
  switch (atMode) {
    case MODE_AM:
      target = MODE_NET;
      app_set_mode(MODE_NET, true);
      break;
    case MODE_NET:
      target = MODE_FM;
      app_set_mode(MODE_FM, true);
      break;
    case MODE_FM:
    default:
      target = MODE_AM;
      app_cycle_mode();              /* FM → AM（保持 §8.33） */
      break;
  }
  am_click_track_mode(target);
}

static void onLong(bool isA) {
  if (isA) {
    if (ui_in_settings()) { ui_close_settings(); return; }
    /* ★§8.38：AM 页长按 A = 弹出 17 段频率菜单；菜单已开时长按 = 取消★
     * 这次覆盖 §8.37 的「AM 长按留空无动作」，按实机新要求执行。 */
    s_aPending = false;              /* 长按不补发挂起的单击 */
    if (ui_am_menu_active()) { ui_am_menu_close(true); return; }
    if (app.mode == MODE_AM) { ui_am_menu_open(); return; }
    /* FM 页长按仍是全局搜台；网络电台页长按仍留空无动作 */
    if (app.mode == MODE_FM) app_fm_scan_start(false);
    return;
  } else {
    /* ★ 按实机要求取消「B 长按 → 进入设置页」（§8.28）★
     * 所有页面下 B 长按都不再打开设置页；设置页的唯一入口是
     * A+B 同时短按（见 encoders_poll 的 s_combo）。
     *  · 主界面：不再静音同步、不再切页，只弹一条轻提示告知正确入口，
     *    避免误触时也一下子跳到设置页。
     *  · 设置页内：B 长按当作「返回主界面」，与 B 短按一致
     *    （A 长按本来也是退出，两边对称），保证不会卡在设置页里。
     * 不再调用 ui_open_settings()。 */
    /* ★§8.38：菜单内 B 长按也只取消，不弹「A+B」轻提示★ */
    if (ui_am_menu_active()) { ui_am_menu_close(true); return; }
    if (ui_in_settings()) {
      ui_settings_back();
    } else {
      app_set_notice("设置页：A+B 同时短按", 1600);
    }
  }
}

static void pollOne(Encoder& e, bool isA) {
  uint8_t ab = readAB(e);
  if (ab != e.lastAB) {
    int d = QDEC[(e.lastAB << 2) | ab];
    e.accum += d;
    e.lastAB = ab;
    if (e.accum >= 4 || e.accum <= -4) {
      int dir = e.accum > 0 ? 1 : -1;
      e.accum = 0;
      if (e.reverse) dir = -dir;
      onRotate(isA, dir);
    }
  }
  /* 按键：INPUT_PULLUP，按下为 LOW */
  bool pressed = (digitalRead(e.sw) == LOW);
  if (pressed) {
    if (!e.down) {
      e.down = true;
      e.downAt = millis();
      e.longFired = false;
    } else if (!e.longFired && (millis() - e.downAt) >= ENC_LONG_MS) {
      e.longFired = true;
      if (isA) s_aPending = false;     /* 长按取消待定的单击，不会补一刀 */
      onLong(isA);
    }
  } else if (e.down) {
    e.down = false;
    uint32_t held = millis() - e.downAt;
    /* 组合键期间不触发各自的短按动作 */
    if (!e.longFired && held < ENC_SHORT_MS && !s_combo) {
      /* ★§8.38：频率菜单内 A 单击 = 立即确认，绕过 300ms 双击窗口。
       * 否则第一下会被挂起、第二下被判成双击切模式，确认手势不可用。 */
      if (isA && !ui_in_settings() && ui_am_menu_active()) {
        s_aPending = false;
        ui_am_menu_confirm();
      } else if (isA && !ui_in_settings()) {
        uint32_t now = millis();
        if (s_aPending && (uint32_t)(now - s_aPendingAt) < ENC_DOUBLE_MS) {
          RadioMode at = s_aPendingMode;
          s_aPending = false;
          onDouble(true, at);
        } else {
          s_aPending = true;
          s_aPendingAt = now;
          s_aPendingMode = app.mode;  /* ★锁定第一下所在页面★ */
        }
      } else {
        if (isA) s_aPending = false;   /* 设置页内单击立即，清掉遗留 pending */
        onShort(isA, app.mode);
      }
    }
  }
}

void encoders_init() {
  Encoder* list[2] = { &s_a, &s_b };
  for (int i = 0; i < 2; i++) {
    pinMode(list[i]->clk, INPUT_PULLUP);
    pinMode(list[i]->dt,  INPUT_PULLUP);
    pinMode(list[i]->sw,  INPUT_PULLUP);
    list[i]->lastAB = readAB(*list[i]);
  }
  s_a.reverse = cfg.encAReverse;
  s_b.reverse = cfg.encBReverse;
}

void encoders_set_reverse(bool aReverse, bool bReverse) {
  s_a.reverse = aReverse;
  s_b.reverse = bReverse;
}

/* ★§8.53 息屏输入门★
 * 检测「两路 AB 变化」或「两路按键电平相对记录状态发生变化」。
 * 放在 encoders_poll() 最前面统一处理，不散到 onRotate / onShort / onDouble /
 * onLong 各个分派里，也不会打乱 §8.37 双击窗口与 §8.38 菜单手势。
 * 注意：息屏态的第一下输入会被整轮吞掉（只唤醒），所以不会误切台 / 误静音 /
 * 误进设置页；同步 lastAB / accum / down / longFired 防止唤醒后补发动作。 */
static bool enc_input_edge() {
  bool abChanged = (readAB(s_a) != s_a.lastAB) || (readAB(s_b) != s_b.lastAB);
  bool keyChanged = ((digitalRead(s_a.sw) == LOW) != s_a.down) ||
                    ((digitalRead(s_b.sw) == LOW) != s_b.down);
  return abChanged || keyChanged;
}

static void enc_sync_after_wake() {
  s_a.lastAB = readAB(s_a);
  s_b.lastAB = readAB(s_b);
  s_a.accum = s_b.accum = 0;
  Encoder* list[2] = { &s_a, &s_b };
  for (int i = 0; i < 2; i++) {
    bool pressed = (digitalRead(list[i]->sw) == LOW);
    list[i]->down = pressed;
    list[i]->downAt = millis();
    /* 息屏时按着的那一下标记成已处理，松开时不会补发短按 / 长按 */
    list[i]->longFired = pressed;
  }
  s_aPending = false;
  s_combo = false;
}

void encoders_poll() {
  if ((uint32_t)(millis() - s_lastPoll) < ENC_POLL_MS) return;
  s_lastPoll = millis();
  /* ★§8.53：有输入边沿 → 交给我处理；息屏中则唤醒并吞掉本轮全部输入★ */
  if (enc_input_edge()) {
    if (screen_sleep_on_activity()) {
      enc_sync_after_wake();
      return;
    }
    screen_sleep_note_activity();
  }
  /* 按住期间持续算活动：长按 20 秒也不会被 15 秒档误息屏 */
  if (s_a.down || s_b.down) screen_sleep_note_activity();
  /* 先按当前模式追踪 AM 单击循环：外部（WEB / 命令）切进 AM 时，
   * 重新进入页面的第一下短按必为「短波」。 */
  am_click_track_mode(app.mode);
  pollOne(s_a, true);
  pollOne(s_b, false);

  /* ★双击窗口超时：确认不是双击，才按「第一下所在页面」派发单击★ */
  if (s_aPending && (uint32_t)(millis() - s_aPendingAt) >= ENC_DOUBLE_MS) {
    RadioMode at = s_aPendingMode;
    s_aPending = false;
    /* ★§8.38：菜单期间残留的挂起单击直接丢弃，不触发 AM 波段循环★ */
    if (!ui_in_settings() && !ui_am_menu_active()) onShort(true, at);
  }
  /* 双击 / 外部命令可能在本轮改了模式，收尾再同步一次 */
  am_click_track_mode(app.mode);

  /* A+B 同时按下并一起松开 → 打开设置页 */
  /* ★§8.38：菜单打开时屏蔽 A+B 组合，避免误开设置页★ */
  if (s_a.down && s_b.down && !s_a.longFired && !s_b.longFired &&
      !ui_am_menu_active()) {
    if (!s_combo) { s_combo = true; s_comboAt = millis(); s_aPending = false; }
  }
  if (s_combo && !s_a.down && !s_b.down) {
    if (millis() - s_comboAt < (ENC_SHORT_MS + 250UL)) ui_open_settings();
    s_combo = false;
  }
}
