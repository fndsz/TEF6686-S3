#pragma once
/* 后台 WEB 控制台：http://sziradio-s3.local/
 * GET /api/status      原始状态 JSON（每秒刷新）
 * GET /api/stations    节目列表
 * GET /api/cmd?cmd=&val=   命令速查（与旋钮手势一致）
 * GET /api/wifi/scan   可搜索 WiFi 列表
 * POST/GET /api/wifi/save  配网保存
 * GET /api/settings    设置页读写
 * GET /api/fm/presets  ★§8.33 FM 预置台列表 [{i,freqKhz,freq,name}]★
 * GET /api/fm/export   导出 FM 预置 CSV（freq,name）
 * POST /api/fm/import  导入 FM 预置 CSV（text/plain body 或 ?csv=）
 * POST /api/fm/rename  ?idx=N&name=xxx  编辑频率名称
 * POST /api/fm/setfreq ?idx=N&freq=101.10
 * POST /api/fm/add|remove|clear
 * POST /api/fm/scan    ?mode=overwrite|append|stop  全频段搜台
 * GET /api/fm/info     持久化 / 搜台进度
 */
#include "config.h"

void web_begin();
void web_loop();
