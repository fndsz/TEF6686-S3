#pragma once
/* WiFi 连接策略（设置页 / WEB 后台可切换）
 * 收音 WIFI_RADIO : FM/AM 下连 WiFi → SNTP 对时 → 关闭 WiFi；网络电台保持连接
 * 保持 WIFI_KEEP  : FM / AM / 网络电台全过程保持 WiFi，后台 WEB 常在线
 * 热点 WIFI_AP    : ★§8.58 纯 AP 配网★ 只发射 SZ_Radio 热点、STA 接口完全关闭，
 *                    不连外部 WiFi、不自动重连、不对时；WEB 走 192.168.4.1。
 *                    扫描附近信号时临时开 STA 接收口（不 begin、不连接、不发射），
 *                    扫完立刻回到纯 AP。保存的凭据在切回「保持/收音」后才生效。
 */
/* ★ 不能用 WiFi.mode(WIFI_AP) ★
 * config.h 的 enum WifiMode 里已有同名枚举符 WIFI_AP（策略），真机上
 * arduino-esp32 提供的是 wifi_mode_t 枚举值 WIFI_MODE_AP（值 2）。
 * ★这里故意不定义 WIFI_MODE_AP 宏★：真机由 <esp_wifi.h> 提供枚举，
 * PC 桩由 _check/stubs/WiFi.h 提供等价数值，头文件里再定义宏会把
 * 后续 include 的枚举声明污染成整数字面量。全工程一律直接用
 * WIFI_MODE_AP，避免类型歧义与宏污染。 */
#include "config.h"

/* ★ 连接稳定性诊断（§8.31）★
 * WEB /api/status 与「连接稳定性」卡片读它，用来一眼区分：
 *   - drops 一直涨 → 射频/供电/信号问题（看 rssi 与 lastDropStatus）
 *   - reconnects 一直涨 → 底层自动重连也接不回，多半是密码/AP 不在/路由器踢人
 *   - 两者都不涨但用户觉得卡 → 可能只是瞬时抖动，已被去抖滤掉
 * reconnects 统计「所有应用层显式 begin()」：看门狗兜底 / 手动立即重连 /
 * 保存配网后重连。绝大多数掉线由底层自动重连接回，不会计入这里。 */
struct WifiDiag {
  uint32_t drops;            /* 经 WIFI_DROP_CONFIRM_MS 确认的真实掉线次数 */
  uint32_t reconnects;       /* 应用层显式 begin() 次数 */
  uint32_t lastDropAt;       /* 最后一次确认掉线的 millis() */
  int      lastDropStatus;   /* 掉线时 WiFi.status() 数值；-1 = 从未掉线 */
  uint32_t upSince;          /* 本次连接建立时刻，0 = 当前离线 */
  uint32_t backoffMs;        /* 当前兜底退避间隔 */
  uint8_t  failStreak;       /* 连续兜底失败次数（成功后归零） */
  uint32_t scanThrottles;    /* 扫描节流命中次数 */
  uint32_t apDeferred;       /* §8.31 历史字段；§8.58 起纯 AP 立即起热点，恒 0 */
};

const WifiDiag& wifi_mgr_diag();
uint32_t wifi_mgr_up_ms();          /* 本次已在线时长(ms)，离线返回 0 */
bool     wifi_mgr_force_reconnect();/* WEB「立即重连」按钮 / wifiretry 命令 */

void wifi_mgr_begin();
void wifi_mgr_loop();
void wifi_mgr_set_mode(WifiMode m);
void wifi_mgr_on_mode_changed(RadioMode m);
/* ★ WiFi / USB 低噪声：关 modem sleep、降 TX 功率、拉长 AP beacon。
 * 在 start_wifi() / settings_apply() 里调用；FM/AM 下自动再降一档。 */
void wifi_mgr_apply_low_noise();
void wifi_mgr_set_low_noise(bool on);
void wifi_mgr_set_tx_level(uint8_t lvl);
const char* wifi_mgr_tx_level_name();
bool wifi_mgr_is_on();
bool wifi_mgr_is_connected();
/* ★§8.58：当前接口形态，WEB /api/status 与配网页据此提示「纯 AP 不连接」★ */
bool     wifi_mgr_is_ap_only();     /* 纯 AP 配网态（STA 关闭） */
bool     wifi_mgr_is_ap_active();   /* 热点正在发射（含扫描时的短暂 APSTA） */
const char* wifi_mgr_if_name();     /* "纯AP" / "STA" / "关闭" */
String wifi_mgr_scan_json();
bool wifi_mgr_save(const char* ssid, const char* pass);
String wifi_mgr_ip();
int   wifi_mgr_rssi();
