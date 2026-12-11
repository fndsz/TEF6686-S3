#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
TriRadio-S3 · 生成离线静态预览（无需设备）
  preview/TriRadio-S3_UI预览.html / .png     屏上 320×240 横屏 UI 六屏总览
  preview/后台WEB控制台.html    / .png       固件内嵌 web_page.h 的真实页面 + mock 数据
用法：python3 tools/gen_preview.py
"""
import os
import re
import pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "preview"
OUT.mkdir(exist_ok=True)

# ---------------------------------------------------------------- 屏上 UI 预览
SCREENS_HTML = r"""<!doctype html><html lang="zh-CN"><head><meta charset="utf-8">
<title>TriRadio-S3 · 屏上 UI 预览</title>
<style>
@font-face{font-family:MiSans;src:url('../tools/fonts/MiSans-Regular.ttf') format('truetype');font-weight:400}
*{box-sizing:border-box}
body{margin:0;background:#060a14;color:#e6edf7;font-family:MiSans,"Microsoft YaHei","WenQuanYi Micro Hei",sans-serif;padding:28px 34px}
h1{font-size:30px;margin:0 0 4px;letter-spacing:1px}
.sub{color:#8fa3c0;font-size:13px;margin:0 0 22px}
.wrap{max-width:920px}
.grid{display:grid;grid-template-columns:repeat(2,340px);gap:20px 24px}
.item{width:340px}
.tag{font-size:14px;font-weight:700;margin:0 0 8px;display:flex;align-items:center;gap:8px}
.tag i{font-style:normal;width:20px;height:20px;border-radius:50%;background:#22314f;color:#25d0d8;display:grid;place-items:center;font-size:12px}
.tag.am i{color:#ffa500}.tag.net i{color:#a78bfa}.tag.web i{color:#25d0d8}
.screen{width:320px;height:240px;background:#0b1120;border:2px solid #2a3a55;border-radius:8px;position:relative;overflow:hidden;font-size:11px}
.sb{position:absolute;left:0;top:0;width:320px;height:24px;background:#111c30;display:flex;align-items:center;justify-content:space-between;padding:0 8px;color:#8fa3c0;font-size:10px}
/* ★§8.46：实机状态栏右侧是 LV_SYMBOL_WIFI + LV_SYMBOL_BATTERY_*（LVGL 默认
   字体里的 FontAwesome 图标）。离线 HTML 没有这套字体，用 Unicode 近似：
   ≋ ≈ WiFi 弧线，▮▮▮▯ ≈ 电池竖条格数，布局与 (202,4,54)/(256,4,56) 一致。
   ★§8.48：WiFi 图标独立 class，连上是青色、断开是灰色；RSSI 数字与电池
   图标的颜色都不跟着变，和实机「只有图标上色」的做法一一对应。
  ★§8.52：CSS 默认青只是兜底，前三屏用 inline color 覆盖成各自 chip 色★ */
.sbright{display:flex;align-items:center;gap:3px;white-space:nowrap}
.sbright .ico{color:#25d0d8;font-weight:700;font-size:11px}
.sbright .batico{letter-spacing:-1px}
.sbright .wifiico{color:#25d0d8}
.sbright .wifioff{color:#8fa3c0}
/* ★§8.49：热点模式下 WiFi 图标呼吸闪烁。实机由 ui_update() 的
   millis() 三角波驱动 opa 64..255，离线 HTML 用等价的 2s CSS 动画近似。
   keyframes 首帧是 opacity:1，静态截图也能看清图标；循环起来就是呼吸。
   ★§8.54：热点态升级成「三色呼吸」——一次呼吸(2s)换一色，青→橙→紫，
   6s 一轮；下面 sbTriBreath 同时驱动 color 与 opacity，首帧定格青全亮。
   .wifibreath 旧 class 保留给 §8.49 历史三态小样，实机第 7 屏改用
   .wifitribreath；两者都不启用 LVGL 动画对象。★ */
@keyframes sbBreath{0%,100%{opacity:1}50%{opacity:.25}}
.sbright .wifibreath{animation:sbBreath 2s ease-in-out infinite}
@keyframes sbTriBreath{
  0%      {color:#25d0d8;opacity:1}
  16.66%  {color:#25d0d8;opacity:.25}
  33.33%  {color:#ffa500;opacity:1}
  50%     {color:#ffa500;opacity:.25}
  66.66%  {color:#a78bfa;opacity:1}
  83.33%  {color:#a78bfa;opacity:.25}
  100%    {color:#25d0d8;opacity:1}
}
.sbright .wifitribreath{animation:sbTriBreath 6s ease-in-out infinite}
.sbswatch{display:inline-block;width:14px;text-align:center;font-weight:700}
/* 模式标签页：与 ui.cpp 一致，chipBg 84px 宽、文字居中、字重加粗。
   固件用 MiSans-Medium 等效的 misans_16m；离线预览用系统字体 700 近似。 */
.chip{display:inline-block;width:84px;text-align:center;border-radius:9px;padding:2px 0;font-weight:700;color:#08131e;font-size:10px;box-sizing:border-box}
.card{position:absolute;background:#16233a;border-radius:7px}
.card .big{font-size:33px;font-weight:900;line-height:1;letter-spacing:-1.5px}
/* ★§8.44：实机频率大字是 misans_freq48（MiSans-Bold-Wide 48px 横向归一），
   离线 HTML 无法内嵌 7.96MB TTF，这里用 900 字重 + 收紧字距做 CSS 近似；
   真实字形与 182x52 落位见 preview/字体对比_频率大字.png。 */
/* ★ 与 ui.cpp 新布局一致：数字占上半，单位(右)/说明(左)并排在下半，互不相交 ★ */
.card .unit{position:absolute;right:8px;bottom:5px;color:#8fa3c0;font-size:12px;font-weight:700}
.card .sub2{position:absolute;left:10px;bottom:5px;color:#8fa3c0;font-size:10px}
.kv{color:#8fa3c0;font-size:10px}
.val{color:#e6edf7;font-size:13px}
.bar{height:7px;background:#2a3a55;border-radius:4px;overflow:hidden}
.bar>i{display:block;height:100%;border-radius:4px}
.scale{position:absolute;left:8px;top:118px;width:304px;height:2px;background:#2a3a55}
.tick{position:absolute;top:113px;width:2px;height:8px;background:#8fa3c0}
.cur{position:absolute;top:110px;width:4px;height:18px;border-radius:1px}
/* ★§8.34 标尺上的已存频率小钉：y=104..110 紧贴游标顶部不重叠★ */
.pmark{position:absolute;top:104px;width:3px;height:6px;background:#2E8F98;border-radius:1px}
.pmark.on{background:#25d0d8}
.slabel{position:absolute;top:128px;color:#8fa3c0;font-size:10px}
.info{position:absolute;left:8px;top:144px;width:304px;height:58px;background:#16233a;border-radius:7px}
.rds{position:absolute;left:6px;top:5px;border-radius:6px;padding:1px 6px;font-size:10px;font-weight:700;color:#08131e}
.foot{position:absolute;left:8px;top:206px;width:304px;height:28px;background:#111c30;border-radius:6px;display:flex;align-items:center;justify-content:space-between;padding:0 8px;color:#8fa3c0;font-size:10px}
.foot b{color:#e6edf7;font-weight:500}
.foot b.volmuted{color:#8fa3c0}
.mutechip{background:#ff6b3d;color:#1a1008;border-radius:5px;padding:1px 5px;font-size:9px;font-weight:700}
.mini{display:flex;gap:4px;align-items:center}
.btn{background:#22314f;border:1px solid #2a3a55;border-radius:5px;padding:2px 6px;font-size:9px;color:#e6edf7}
.pri{background:#25d0d8;color:#08131e;border:0;font-weight:700}
/* 强度卡：★与 ui.cpp §8.30 绝对坐标一一对应★
   卡片 202,0,102,72（屏上 left:210 = 8+202）；标题 y=4，dBμV y=30
   （原 22 + 1.5mm = 8px），信号条 y=54。只下移数值，条不动。 */
.sigcard{position:absolute}
.sigcard .sighead{position:absolute;left:6px;right:6px;top:4px;color:#8fa3c0;font-size:10px}
.sigcard .sighead span{float:right}
.sigcard .sigval{position:absolute;left:6px;top:30px;color:#e6edf7;font-size:13px}
.sigcard .sigbar{position:absolute;left:6px;top:54px;width:88px}
/* 固件侧 NET_PS_ALWAYS_SCROLL=0：★台名与 StreamTitle 曲目都只有文本宽于
   138px 标签才滚动★。离线预览用 JS 量 scrollWidth 等价判定，超宽才挂
   .scroll 动画；短台名 / 「等待曲目…」占位完全静止。
   ★§8.32 起两行方向不同★：台名 .marquee 左右往返（动画开头留 12%
   静止段便于截图）；曲目 .marquee.circ 单向向左连续循环，不回升。 */
.marquee{overflow:hidden;white-space:nowrap;max-width:138px}
.marquee span{display:inline-block}
.marquee.scroll:not(.circ) > span{animation:mq 9s linear infinite}
@keyframes mq{0%,12%{transform:translateX(0)}50%,62%{transform:translateX(calc(-1 * var(--mq-shift,70px)))}100%{transform:translateX(0)}}
/* ★§8.32：LV_LABEL_LONG_SCROLL_CIRCULAR 等价模拟★
   两份相同文本并排（第二份前留 24px ≈ LV_LABEL_WAIT_CHAR_COUNT 空格间隔），
   整行 translateX 单调从 0 走到 -(第一份宽+24px)，由第二份无缝接回。
   没有 playback、100% 处不回到 0，所以文字一路向左、永不荡回来。 */
.marquee.circ .mqrow{display:inline-flex;white-space:nowrap;align-items:center}
.marquee.circ .mqrow > span + span{margin-left:24px}
.marquee.circ.scroll .mqrow{animation:mqcirc 9s linear infinite}
/* 开头 20% 静止便于静态截图拍到完整开头；之后单调向左，100% 处不回 0。 */
@keyframes mqcirc{0%,20%{transform:translateX(0)}100%{transform:translateX(calc(-1 * var(--mq-shift,70px)))}}
.psdemo{max-width:920px;margin:18px 0 0;padding:12px 14px;background:#111c30;border:1px solid #2a3a55;border-radius:7px;color:#8fa3c0;font-size:12px;line-height:1.9}
.psdemo b{color:#a78bfa}
.psdemo .marquee{display:inline-block;vertical-align:middle;background:#0b1120;border-radius:4px;padding:2px 4px;color:#e6edf7;font-size:13px;font-weight:700;margin:0 6px}
.psdemo .lab{display:inline-block;min-width:150px;color:#8fa3c0;font-size:11px}
.rowline{height:20px;border-radius:4px;margin-bottom:2px;display:flex;align-items:center;padding-left:6px;font-size:10px}
.on{background:#a78bfa;color:#141026;font-weight:700}
.setrow{position:absolute;left:8px;width:304px;height:17px;background:#111c30;border-radius:3px;display:flex;justify-content:space-between;align-items:center;padding:0 8px;font-size:10px}
.setrow.sel{background:#2b3a63}
.setrow span:last-child{color:#a78bfa}
.knob{position:absolute;width:78px;height:78px;border-radius:50%;border:5px solid #25d0d8;top:44px}
.knob.b{border-color:#a78bfa;left:236px}
.knob.a{left:16px}
.knob:after{content:"↺";position:absolute;inset:0;display:grid;place-items:center;font-size:24px;color:#e6edf7}
table{position:absolute;left:8px;top:130px;width:304px;border-collapse:collapse;font-size:10px}
td{border-bottom:1px solid #1c2a44;padding:3px 4px;color:#8fa3c0}td:last-child{color:#e6edf7;text-align:right}
/* ★§8.38 说明块里的 17 段对照表：全局 table 是屏⑥手势表的绝对定位规则，
   这里必须显式复位 position:static，否则整张表会被定位到页面左上角。 */
.psdemo table.amtable{position:static;width:auto;left:auto;top:auto;margin:8px 0;border-collapse:collapse;font-size:11px}
.psdemo table.amtable td{border:1px solid #2a3a55;padding:3px 12px;color:#e6edf7;text-align:left;background:#0b1120}
.psdemo table.amtable td:last-child{color:#e6edf7;text-align:left}
.flow{position:absolute;left:8px;top:26px;width:304px;display:flex;justify-content:space-between;align-items:center;font-size:10px;font-weight:700}
.flow span{border-radius:12px;padding:3px 9px;color:#08131e}
footer{max-width:920px;color:#8fa3c0;font-size:12px;margin-top:20px;line-height:1.8;border-top:1px solid #1c2a44;padding-top:12px}
footer b{color:#25d0d8}
</style></head><body>
<h1>TriRadio-S3 · 三模式收音机 / 屏上 UI 预览</h1>
<p class="sub">ESP32-S3 N16R8 · ST7789 320×240 横屏 · LVGL 8.4 · 中文 MiSans · TEF6686 + CS4345 · 离线静态预览，与 src/ui.cpp 的 320×240 绝对坐标一一对应</p>
<div class="wrap"><div class="grid">

<!-- ① FM -->
<div class="item"><div class="tag"><i>1</i>FM 调频</div><div class="screen">
 <div class="sb"><span class="chip" style="background:#25d0d8">FM 调频</span><span>21:08</span><span class="sbright"><span class="ico wifiico" style="color:#25d0d8">≋</span> -52 <span class="ico batico">▮▮▮▯</span> 76%</span></div>
 <div class="card" style="left:8px;top:28px;width:196px;height:72px;padding:6px 10px">
   <!-- ★§8.44：freqLbl 实机字体 misans_freq48 / freqUnitLbl 实机 misans_16（均 Bold-Wide） -->
   <div class="big" style="color:#25d0d8">101.10</div><div class="unit">MHz</div><div class="sub2">调谐频率</div></div>
 <div class="card sigcard" style="left:210px;top:28px;width:102px;height:72px">
   <div class="sighead">强度 <span style="color:#25d0d8">立体声</span></div>
   <div class="sigval">58 dBμV</div>
   <div class="bar sigbar"><i style="width:72%;background:#25d0d8"></i></div></div>
 <div class="scale"></div>
 <div class="tick" style="left:14px"></div><div class="tick" style="left:64px"></div><div class="tick" style="left:114px"></div>
 <div class="tick" style="left:164px"></div><div class="tick" style="left:214px"></div><div class="tick" style="left:264px"></div><div class="tick" style="left:304px"></div>
 <!-- ★§8.39：FM 75.0~108.0 MHz，span=33000 kHz，
      x = 2+(f-75000)*296/33000 → 87.5=114 / 90.1=137 / 98.0=208 / 101.1=236 / 105.8=278 -->
 <div class="cur" style="left:236px;background:#25d0d8"></div>
 <div class="pmark" style="left:114px"></div><div class="pmark" style="left:137px"></div>
 <div class="pmark" style="left:208px"></div><div class="pmark on" style="left:236px"></div>
 <div class="pmark" style="left:278px"></div>
 <div class="slabel" style="left:8px">75.0</div><div class="slabel" style="left:140px">91.5</div><div class="slabel" style="left:264px">108.0</div>
 <div class="info"><span class="rds" style="background:#25d0d8">RDS</span>
   <div style="position:absolute;left:54px;top:5px;color:#25d0d8;font-size:11px;font-weight:700">101.10</div>
   <div style="position:absolute;left:130px;top:5px;color:#8fa3c0;font-size:10px">MHz</div>
   <!-- ★§8.50 未锁台：RDS 右段完整显示「等待电台信息」6 字（旧版被 16B 缓冲截成 5 字）★ -->
   <div style="position:absolute;left:166px;top:5px;color:#e6edf7;font-size:11px">等待电台信息</div>
   <div style="position:absolute;left:8px;top:30px;color:#8fa3c0;font-size:10px">存台 04/05 中央 音乐之声</div></div>
 <div class="foot"><span>A切台·连按换页·B音量</span><span class="mini"><b>10%</b><span class="bar" style="width:20px"><i style="width:10%;background:#25d0d8"></i></span></span></div>
</div></div>

<!-- ② AM -->
<div class="item"><div class="tag am"><i>2</i>AM 调幅（静音显示演示）</div><div class="screen">
 <div class="sb"><span class="chip" style="background:#ffa500">AM 调幅</span><span>21:08</span><span class="sbright"><span class="ico wifiico" style="color:#ffa500">≋</span> -52 <span class="ico batico">▮▮▮▯</span> 76%</span></div>
 <div class="card" style="left:8px;top:28px;width:196px;height:72px;padding:6px 10px">
   <div class="big" style="color:#ffa500">990</div><div class="unit">kHz</div><div class="sub2">中波 MW</div></div>
 <div class="card sigcard" style="left:210px;top:28px;width:102px;height:72px">
   <div class="sighead">强度 <span style="color:#ffa500">单声道</span></div>
   <div class="sigval">42 dBμV</div>
   <div class="bar sigbar"><i style="width:52%;background:#ffa500"></i></div></div>
 <div class="scale"></div>
 <div class="tick" style="left:14px"></div><div class="tick" style="left:64px"></div><div class="tick" style="left:114px"></div>
 <div class="tick" style="left:164px"></div><div class="tick" style="left:214px"></div><div class="tick" style="left:264px"></div><div class="tick" style="left:304px"></div>
 <!-- ★§8.40：02 AM 525-1605，span=1080；990 → x=2+(990-525)*296/1080≈129 -->
 <div class="cur" style="left:129px;background:#ffa500"></div>
 <div class="slabel" style="left:8px">525</div><div class="slabel" style="left:140px">1065</div><div class="slabel" style="left:264px">1605</div>
 <div class="info"><div style="position:absolute;left:8px;top:7px;color:#ffa500;font-size:12px;font-weight:700">AM / AM 525-1605 · 990 kHz</div>
   <div style="position:absolute;left:8px;top:31px;color:#8fa3c0;font-size:11px">步进 9 kHz · 模拟直出</div></div>
 <div class="foot"><span>已静音 · B 短按解除</span><span class="mini"><span class="mutechip">静音</span><b class="volmuted">10%</b><span class="bar" style="width:20px"><i style="width:10%;background:#ffa500"></i></span></span></div>
</div></div>

<!-- ③ 网络电台 -->
<div class="item"><div class="tag net"><i>3</i>网络电台（StreamTitle 超边向左循环滚动）</div><div class="screen">
 <div class="sb"><span class="chip" style="background:#a78bfa">网络电台</span><span>21:08</span><span class="sbright"><span class="ico wifiico" style="color:#a78bfa">≋</span> -52 <span class="ico batico">▮▮▮▯</span> 76%</span></div>
 <div class="card" style="left:8px;top:28px;width:150px;height:174px;padding:4px">
   <div style="color:#a78bfa;font-size:10px;margin-bottom:3px">节目列表 (8)</div>
   <div class="rowline on">1 中央 音乐之声</div><div class="rowline">2 城市之声·音乐</div>
   <div class="rowline">3 交通广播</div><div class="rowline">4 新闻综合</div>
   <div class="rowline">5 轻音乐·爵士</div><div class="rowline">6 国际在线</div></div>
 <div class="card" style="left:162px;top:28px;width:150px;height:174px;padding:6px 6px">
   <div class="kv">正在播放</div>
   <div class="marquee" style="color:#a78bfa;font-size:13px;font-weight:700;margin:2px 0"><span>中央 音乐之声</span></div>
   <div class="marquee circ" style="color:#8fa3c0;font-size:10px"><div class="mqrow"><span>Night Flight — 轻音乐精选 · Artist Edition 2026</span><span aria-hidden="true">Night Flight — 轻音乐精选 · Artist Edition 2026</span></div></div>
   <div style="margin-top:10px;font-size:10px">缓冲 <span style="float:right">78%</span></div>
   <div class="bar"><i style="width:78%;background:#a78bfa"></i></div>
   <div class="kv" style="margin-top:8px">128k · AAC · 44k</div>
   <div style="margin-top:10px;font-size:10px">● 播放 03:24</div>
   <div style="margin-top:6px;font-size:10px;color:#a78bfa;font-weight:700">IP 192.168.4.1</div></div>
 <div class="foot"><span>连按回FM·B音量/静音</span><span class="mini"><b>10%</b><span class="bar" style="width:20px"><i style="width:10%;background:#a78bfa"></i></span></span></div>
</div></div>

<!-- ④ 后台 WEB 控制台 -->
<div class="item"><div class="tag web"><i>4</i>后台 WEB 控制台（屏内缩略）</div><div class="screen">
 <div class="sb"><span class="chip" style="background:#25d0d8">后台 WEB</span><span>21:08</span><span>192.168.1.42</span></div>
 <div style="position:absolute;left:8px;top:30px;width:304px;height:18px;background:#16233a;border-radius:5px;display:flex;align-items:center;gap:4px;padding:0 6px;font-size:9px;color:#25d0d8">
   <span style="color:#ff5f57">●</span><span style="color:#febc2e">●</span><span style="color:#28c840">●</span><span style="margin-left:4px">http://sziradio-s3.local/</span></div>
 <div class="card" style="left:8px;top:54px;width:180px;height:146px;padding:8px">
   <div style="font-size:26px;font-weight:700;color:#25d0d8;line-height:1">101.10<span style="font-size:10px;color:#8fa3c0">MHz</span></div>
   <div class="kv" style="margin-top:4px">当前模式 <b style="color:#e6edf7">FM 调频</b></div>
   <div class="kv">58 dBμV · 城市之声 · 21:08</div>
   <div style="margin-top:8px;display:flex;gap:4px"><span class="btn">上一台</span><span class="btn pri">播放/停止</span><span class="btn">下一台</span></div>
   <div class="bar" style="margin-top:8px"><i style="width:10%;background:#a78bfa"></i></div>
   <div class="kv" style="margin-top:4px">音量 10% · 未静音</div></div>
 <div class="card" style="left:194px;top:54px;width:118px;height:146px;padding:6px">
   <div class="kv">节目列表 · /api/stations</div>
   <div class="rowline on" style="height:17px">1 中央 音乐之声</div>
   <div class="rowline" style="height:17px">2 城市之声</div><div class="rowline" style="height:17px">3 交通广播</div>
   <div class="rowline" style="height:17px">4 新闻综合</div><div class="rowline" style="height:17px">5 轻音乐</div>
   <div class="rowline" style="height:17px">6 国际在线</div>
   <div class="kv" style="margin-top:4px;font-size:9px">GET /api/status · /api/cmd</div></div>
 <div class="foot"><span>后台 WEB 控制 · 同一 WiFi 下浏览器打开</span><span class="mini"><b>10%</b><span class="bar" style="width:20px"><i style="width:10%;background:#25d0d8"></i></span></span></div>
</div></div>

<!-- ⑤ 设置页 -->
<div class="item"><div class="tag"><i>5</i>设置页（息屏时间 / 静音标记演示）</div><div class="screen">
 <div style="position:absolute;left:8px;top:4px;font-size:13px;font-weight:700">设置</div>
 <div style="position:absolute;left:52px;top:5px;color:#ff6b3d;font-size:10px;font-weight:700">已静音</div>
 <div style="position:absolute;right:8px;top:5px;color:#e6edf7;font-size:10px;font-weight:700">Fndsz Radio</div>
 <div style="position:absolute;left:8px;top:24px;color:#8fa3c0;font-size:10px">已静音 · A 换行 · B 改值/返回</div>
 <div class="setrow sel" style="top:44px"><span>亮度</span><span>25 %</span></div>
 <div class="setrow" style="top:62px"><span>FM 步进</span><span>100 kHz</span></div>
 <div class="setrow" style="top:80px"><span>AM 步进</span><span>9 kHz</span></div>
 <div class="setrow" style="top:98px"><span>息屏时间</span><span style="color:#25d0d8">常亮</span></div>
 <div class="setrow" style="top:116px"><span>旋钮A 方向</span><span>反向</span></div>
 <div class="setrow" style="top:134px"><span>旋钮B 方向</span><span>反向</span></div>
 <div class="setrow" style="top:152px"><span>WiFi 模式</span><span>热点·纯AP</span></div>
 <div class="setrow" style="top:170px"><span>WiFi 配网</span><span>扫描 →</span></div>
 <div class="setrow" style="top:188px"><span>时区</span><span>UTC+8</span></div>
 <div class="setrow" style="top:206px"><span>后台 WEB</span><span>开</span></div>
</div></div>

<!-- ⑥ 旋钮手势 -->
<div class="item"><div class="tag net"><i>6</i>双旋钮 · 按页面手势（§8.37 + §8.38）</div><div class="screen">
 <div class="flow"><span style="background:#25d0d8">FM 调频</span>→<span style="background:#ffa500">AM 调幅</span>→<span style="background:#a78bfa">网络电台</span></div>
 <div style="position:absolute;left:8px;top:44px;width:304px;text-align:center;font-size:10px;color:#8fa3c0">旋钮 A 手势按当前页面分派　｜　旋钮 B · 音量 / 静音</div>
 <table>
  <tr><td>A 旋转</td><td>FM ±100 kHz / AM ±步进 / 网络换台</td></tr>
  <tr><td>FM 页 A</td><td><b>单击切存台 · 双击进 AM · 长按搜台</b></td></tr>
  <tr><td>AM 页 A</td><td><b>单击 短→中→长 · 双击进网络 · 长按弹频段列表</b></td></tr>
  <tr><td>网络页 A</td><td><b>单击无动作 · 双击回 FM · 长按无动作</b></td></tr>
  <tr><td>B 旋转</td><td>音量 0–100 增减（100 = MAX）</td></tr>
  <tr><td>B 短按</td><td>静音 / 解除静音</td></tr>
  <tr><td>B 长按</td><td>★不进设置页★（主界面轻提示；设置页内返回）</td></tr>
  <tr><td>A+B 同时短按</td><td><b>打开设置页（唯一入口）</b></td></tr>
 </table>
</div></div>

<!-- ⑦ AM 频段列表（§8.38 创建 / §8.51 改名并删操作提示） -->
<div class="item"><div class="tag am"><i>7</i>AM 频段列表 · 长按 A 弹出（§8.51）</div><div class="screen">
 <div class="sb"><span class="chip" style="background:#ffa500">AM 调幅</span><span>21:08</span><span class="sbright"><span class="ico wifiico wifitribreath" style="color:#25d0d8">≋</span> -- <span class="ico batico">▮▮▮▯</span> 76%</span></div>
 <div style="position:absolute;left:8px;top:28px;width:304px;height:174px;background:#0b1120;opacity:.6"></div>
 <div style="position:absolute;left:16px;top:26px;width:288px;height:178px;background:#1a2740;border:1px solid #2a3a55;border-radius:10px">
  <div style="position:absolute;left:10px;top:5px;color:#ffa500;font-size:11px;font-weight:700">AM 频段列表 · 17 段</div>
  <div style="position:absolute;right:10px;top:5px;color:#8fa3c0;font-size:11px">07/17</div>
  <div style="position:absolute;left:6px;top:24px;width:276px;height:18px;background:#111c30;border-radius:4px;display:flex;align-items:center;justify-content:space-between;padding:0 8px;font-size:11px"><span style="color:#e6edf7">01 LW</span><span style="color:#8fa3c0">144-288 kHz</span></div>
  <div style="position:absolute;left:6px;top:43px;width:276px;height:18px;background:#111c30;border-radius:4px;display:flex;align-items:center;justify-content:space-between;padding:0 8px;font-size:11px"><span style="color:#e6edf7">02 AM</span><span style="color:#8fa3c0">525-1605 kHz</span></div>
  <div style="position:absolute;left:6px;top:62px;width:276px;height:18px;background:#111c30;border-radius:4px;display:flex;align-items:center;justify-content:space-between;padding:0 8px;font-size:11px"><span style="color:#e6edf7">03 160M</span><span style="color:#8fa3c0">2300-3500 kHz</span></div>
  <div style="position:absolute;left:6px;top:81px;width:276px;height:18px;background:#111c30;border-radius:4px;display:flex;align-items:center;justify-content:space-between;padding:0 8px;font-size:11px"><span style="color:#e6edf7">04 80M</span><span style="color:#8fa3c0">3500-4000 kHz</span></div>
  <div style="position:absolute;left:6px;top:100px;width:276px;height:18px;background:#111c30;border-radius:4px;display:flex;align-items:center;justify-content:space-between;padding:0 8px;font-size:11px"><span style="color:#e6edf7">05 SW1</span><span style="color:#8fa3c0">4000-5500 kHz</span></div>
  <div style="position:absolute;left:6px;top:119px;width:276px;height:18px;background:#111c30;border-radius:4px;display:flex;align-items:center;justify-content:space-between;padding:0 8px;font-size:11px"><span style="color:#e6edf7">06 SW2</span><span style="color:#8fa3c0">5500-6500 kHz</span></div>
  <div style="position:absolute;left:6px;top:138px;width:276px;height:18px;background:#4a3208;border-radius:4px;display:flex;align-items:center;justify-content:space-between;padding:0 8px;font-size:11px"><span style="color:#ffa500">07 40M</span><span style="color:#ffa500">6500-7300 kHz</span></div>
  <!-- ★§8.51 列表内操作提示整行删除，y=158..176 改为留白★ -->
 </div>
 <div class="foot"><span>AM 频段列表</span><span class="mini"><b>10%</b><span class="bar" style="width:20px"><i style="width:10%;background:#ffa500"></i></span></span></div>
</div></div>

</div></div>
<footer>
三模式链路：<b>FM/AM</b> = TEF6686 模拟直出 → 功放前混音；<b>网络电台</b> = HTTP/ICY/HLS → WiFi → ESP32-audioI2S 解码 → I2S-TX → CS4345(Left-Justified) → 模拟 → 功放前混音。<br>
WiFi 策略：<b>收音</b>（FM/AM 对时后关闭 WiFi，网络电台保持连接）· <b>保持</b>（三模式全程在线）· <b>热点（§8.58 纯 AP 配网）</b>（只发射热点、STA 关闭、不连外部 WiFi / 不重连 / 不对时；保存凭据后切「保持/收音」才连接）。<br>
颜色不对 → README 8.6 &nbsp;·&nbsp; 中文方框 → README 8.5 &nbsp;·&nbsp; FM 无声 → README 8.7 / <b>LITHIO_PATCH.md</b> &nbsp;·&nbsp; 固件无蓝牙。
</footer>
<div class="psdemo">
 <b>台名滚动判据（README §8.23 · 本轮按实机要求改为「仅超宽才滚」）</b><br>
 判据是 LVGL 用 MiSans 16px 实测的像素宽度是否超过固定 138px 标签，不是按字符数猜；短台名静止，长台名才水平往返滚动。<br>
 <span class="lab">短台名 ≈100px &lt; 138px → 静止</span>
 <span class="marquee"><span>中央 音乐之声</span></span><br>
 <span class="lab">CSV 长台名 &gt; 138px → 滚动</span>
 <span class="marquee"><span>中央人民广播电台 音乐之声 · 经典金曲全天候</span></span>
</div>
<div class="psdemo">
 <b>本轮屏幕侧两项改动（README §8.26）</b><br>
 ① 强度卡右上角英文缩写换成中文全称：<span style="color:#25d0d8">ST → 立体声</span>、<span style="color:#ffa500">MONO → 单声道</span>。两者都是 3 字 48px，比旧 MONO 的 51px 还窄，54px 右对齐标签完整放得下，坐标一字未改；WEB 后台保持 ST/MONO 不变。<br>
 ② 状态栏模式标签页 chip：文字由左对齐改为 <b>按 84px chip 中心居中</b>，并换成 Medium 等效的加粗小字库 <code>misans_16m</code>（118 字形 / 8.1KB 位图），主字库 4010 字形一字未改，Flash 只多约 9KB。三个模式名长度不同也不会左右跳。<br>
 <span class="lab">居中 + 加粗效果</span>
 <span class="chip" style="background:#25d0d8">FM 调频</span>
 <span class="chip" style="background:#ffa500">AM 调幅</span>
 <span class="chip" style="background:#a78bfa">网络电台</span>
</div>
<div class="psdemo">
 <b>本轮两项改动（README §8.27）</b><br>
 ① <b>StreamTitle 获取不到信息</b>：ESP32-audioI2S 3.x 的 <code>msg_t</code> 里 <code>m.s</code> 是事件来源标签、<code>m.msg</code> 才是曲目正文（官方示例 <code>printf("%s: %s", m.s, m.msg)</code>）。旧版把 m.s 写进屏上那行，等于把「标签词」当歌名 → 一直看不到信息。现在取 m.msg，并加上 ICY 原始块解析（<code>StreamTitle='...';</code> 单双引号 / 转义 / 裸值）、UTF-8 安全截断、ICY &gt; ID3 &gt; 电台名优先级、换台重置。WEB 后台新增「StreamTitle 诊断」卡与 <code>icytest</code> / <code>icydiag</code> 命令。<br>
 ② 设置页标题行 <code>V12 → Fndsz Radio</code>：MiSans 16px 实测 88.9px，旧标签 76px 会裁成 <code>Fndsz Radi</code>，现加宽到 96px 右对齐，并复用上一轮的加粗小字库 <code>misans_16m</code>（ASCII 全覆盖，不新增字形、不增加 Flash）。左上角「设置」两字保留，WEB 后台与串口版本串仍是 V12。<br>
 <span class="lab">屏上那行曲目</span>
 <span style="display:inline-block;background:#0b1120;border-radius:4px;padding:2px 6px;color:#8fa3c0;font-size:13px">Night Flight — 轻音乐精选</span>
<div class="psdemo">
 <b>本轮三项改动（README §8.28）</b><br>
 ① <b>FM/AM 与网络电台响度对齐</b>：旧版 TEF6686 模拟音量有正增益（100% = +24 dB），audioI2S 只能衰减（100% = 0 dB），同一个 0..100 直接喂两条链路 → 切到网络电台必然偏小。现在把 TEF 目标 dB 统一成 <code>20log10(v/100)</code>，正好就是网络侧幅度因子 v/100 的等效 dB，两条链路在同一刻度下声压一致；100% = <b>MAX</b> = 两边共同满幅 0 dB。WEB 新增「响度对齐」卡与 <code>voltrim</code>（FM/AM 额外衰减 0..12 dB，校准硬件电平差，写 NVS）。<br>
 ② <b>取消所有页面下 B 长按进入设置页</b>：主界面 B 长按只弹一条轻提示告知正确入口，设置页内 B 长按改为返回主界面；设置页唯一入口是 <b>A+B 同时短按</b>。<br>
 ③ <b>音量 100% 显示 MAX</b>：屏上底栏、WEB 状态行、<code>volget</code> 回显统一走 <code>volume_label()</code>，0–99 仍显示百分比。<br>
 <span class="lab">100% 屏显</span>
 <span style="display:inline-block;background:#0b1120;border-radius:4px;padding:2px 6px;color:#e6edf7;font-size:13px;font-weight:700">MAX</span>
 <span class="lab">57% 屏显</span>
 <span style="display:inline-block;background:#0b1120;border-radius:4px;padding:2px 6px;color:#e6edf7;font-size:13px">57%</span>
</div>
<div class="psdemo">
 <b>本轮三项改动（README §8.29）</b><br>
 ① <b>配网热点改名</b>：<code>AP_SSID</code> → <b>SZ_Radio</b>；② <b>免密码</b>：<code>AP_PASS = ""</code> → <code>softAP()</code> 以 <code>WIFI_AUTH_OPEN</code> 启动，手机搜到直接连、不弹密码框；③ <b>本机域名</b>：<code>MDNS_HOST</code> → <code>sziradio-s3</code>，浏览器地址 <b>http://sziradio-s3.local/</b>（旧域名已失效、不再注册）。<br>
 产品名 <code>TriRadio-S3</code>、版本 <code>V12</code>、设置页 <code>Fndsz Radio</code> 品牌、音量/响度/StreamTitle 全部不变；WEB 配网卡片新增热点名与新地址提示。<br>
 <span class="lab">手机搜到的热点</span>
 <span style="display:inline-block;background:#0b1120;border-radius:4px;padding:2px 6px;color:#25d0d8;font-size:13px;font-weight:700">SZ_Radio</span>
 <span style="color:#8fa3c0;font-size:11px">免密码 · 开放</span>
 <span class="lab">浏览器地址</span>
 <span style="display:inline-block;background:#0b1120;border-radius:4px;padding:2px 6px;color:#25d0d8;font-size:12px">http://sziradio-s3.local/</span>
 <span style="color:#8fa3c0;font-size:11px">最稳仍用 http://192.168.4.1</span><br>
 <span style="color:#8fa3c0;font-size:11px">注：.local 是设备本机地址，外部解析服务一律「资源解析服务请求失败」，不是改名没生效；需在设备同网段的浏览器里打开。</span>
</div>
<div class="psdemo">
 <b>本轮屏幕侧两项改动（README §8.30）</b><br>
 ① <b>StreamTitle 超边改为滚动</b>：右卡片 y=48 的灰色曲目行原为单行 CLIP，长曲目后半截被直接裁掉。现在与台名共用「仅超宽才滚」的通用组件 <code>ui_scroll.h</code>：LVGL 按 MiSans 16px 实测宽度，文本 &gt; 138px 才滚动、完整可读（本节当时为往返，★§8.32 起曲目改为单向向左循环★）；「等待曲目…」占位与短曲目静止。★两行各自一份缓存★，任一行文本变化都不会打断另一行的动画；从超长切回短文本时先切 CLIP 归零旧动画与偏移。<br>
 ② <b>FM / AM 页 dBμV 下移 1.5 mm</b>：2.8" 320×240 点距 0.18 mm → 5.56 px/mm，<code>MM_TO_PX(15) = 8 px</code>。数值标签 y 22 → <b>30</b>，标签底 52，下方信号条 y=54 仍留 2px；标题「强度」、立体声/单声道、信号条、颜色联动全部不动。<br>
 <span class="lab">短台名 ≈100px &lt; 138px → 静止</span>
 <span class="marquee"><span>中央 音乐之声</span></span><br>
 <span class="lab">长 StreamTitle &gt; 138px → ★向左循环★</span>
 <span class="marquee circ"><div class="mqrow"><span>Night Flight — 轻音乐精选 · Artist Edition 2026</span><span aria-hidden="true">Night Flight — 轻音乐精选 · Artist Edition 2026</span></div></span><br>
 <span class="lab">「等待曲目…」占位 → 静止</span>
 <span class="marquee"><span>等待曲目…</span></span><br>
 <span class="lab">向左滚到中段（后半截可见）</span>
 <span style="display:inline-block;overflow:hidden;white-space:nowrap;max-width:138px;vertical-align:middle;background:#0b1120;border-radius:4px;padding:2px 4px;color:#e6edf7;font-size:13px"><span style="display:inline-block;transform:translateX(-120px)">Night Flight — 轻音乐精选 · Artist Edition 2026</span></span><br>
 <span class="lab">dBμV 屏上位移</span>
 <span style="color:#e6edf7;font-size:12px">y 22 → <b>30</b>（+8px = 1.5mm）</span>
 <span style="color:#8fa3c0;font-size:11px">信号条仍 y=54</span>
</div>
<div class="psdemo">
 <b>本轮改动：WiFi 连接稳定性（README §8.31）· 屏上 UI 一字未改</b><br>
 「常掉、经常重连」的四类根因：① 默认 TX 仅 8.5 dBm、FM/AM 降到 2 dBm → 弱信号触发 201 BEACON_TIMEOUT；② 单次 <code>WiFi.status()</code> 抖动被当成掉线；③ <code>reconnect()</code> 每 15s 硬重试、无超时无退避；④ AP+STA 下先起热点后连 STA，AP 被迫跟着切信道把客户端踢掉。<br>
 修法：★STA 在线保底 13 dBm / FM-AM 最低 8.5 dBm★、1.5s 掉线去抖 + 扫描宽限、底层 <code>setAutoReconnect(true)</code> 主重连 + 25s 看门狗退避（25→50→60s 封顶）、STA-first 同信道起热点、扫描 5s 节流、策略切换/保存配网不再整栈重建、beacon 收到 150/200 TU。<br>
 可观测性：<code>/api/status</code> 新增 <code>wifiDrops / wifiReconnects / wifiUpMs / wifiBackoffMs …</code>，WEB 控制台新增「WiFi 连接稳定性」卡片与 <code>wifiretry</code> 按钮。<br>
 <span class="lab">默认 TX</span><span style="color:#25d0d8;font-weight:700">8.5 dBm → 13 dBm</span><br>
 <span class="lab">掉线确认</span><span style="color:#25d0d8;font-weight:700">单次判定 → 连续 1.5 s</span><br>
 <span class="lab">兜底重连</span><span style="color:#25d0d8;font-weight:700">每 15 s → 25 s 起、60 s 封顶</span>
</div>
<div class="psdemo">
 <b>本轮屏幕侧改动：StreamTitle 超边改为向左滚动（README §8.32）</b><br>
 §8.30 把灰色曲目行从 CLIP 改成「超宽才滚」，但用的是 <code>LV_LABEL_LONG_SCROLL</code> —— 左右<b>往返</b>、两端停顿，长曲名会「荡回来」，观感不对。本轮按实机要求改成 <code>LV_LABEL_LONG_SCROLL_CIRCULAR</code>：★单向向左、连续循环★，LVGL 8.4 的 offset_x 从 0 单调递减到负值、不设 playback，末尾由内部重复绘制接回，不再反向。<br>
 两行模式现各自独立：<b>台名仍往返</b>（<code>NET_PS_SCROLL_MODE</code>），<b>曲目单向左滚</b>（新 <code>NET_TITLE_SCROLL_MODE</code>）。<code>ui_scroll.h</code> 的 mode 本来就是按标签存的，所以只改一行接线；缓存、宽高、归零流程、「短文本静止」判据全部不变。本工程 <code>LV_USE_BIDI=0</code>，没有 RTL 反转分支，方向确定。<br>
 离线预览 <code>.marquee.circ</code> 用两份相同文本 + 24px 间隔模拟无缝左滚；JS 仍以 <code>scrollWidth &gt; clientWidth</code> 判定超宽才挂动画，短曲目与「等待曲目…」占位静止。<br>
 <span class="lab">曲目方向</span><span style="color:#a78bfa;font-weight:700">往返 → 单向向左循环</span>
 <span class="lab">台名方向</span><span style="color:#8fa3c0">往返（不变）</span>
 <span class="lab">超宽判据</span><span style="color:#8fa3c0">实测像素宽 &gt; 138px（不变）</span>
</div>
<div class="psdemo">
 <b>本轮改动：FM 自动搜台 / 自动保存 / WEB 可编辑台名（README §8.33）</b><br>
 旧版 <code>tef_seek()</code> 只是「按步进跳一格 + 弹预留提示」，A 长按也没有真搜台。本轮换成<b>非阻塞全频段状态机</b>：87.5→108.0 MHz（★§8.39 起改为 75.0→108.0 MHz / 331 点★）按 100 kHz 逐点调谐、稳定 60ms 后读 <code>Get_Quality_Data</code> 场强，局部峰值 + 200 kHz 最小间距判定有效电台，搜完一次性写入预置表并回读校验（NVS，重启保留）。<del>覆盖搜台保留同一频率上 WEB 编辑过的台名</del> <b>（★§8.34 起改为清空旧记忆、只记新频率★）</b>。<br>
 屏上手势重排：<b>长按 A = 全局搜台</b>、<b>短按 A = 循环切换已保存频率</b>、<b>双击 A = 调频/调幅/网络电台循环</b>；单击延迟 300ms 派发，保证双击不被抢走。频率数字紧跟在 FM 信息卡「RDS」徽章后边，第二行显示「存台 04/05 + 台名」或搜台进度。<b>（★§8.37 起仅 FM 页保持这套三手势；AM / 网络电台按页面重新分派，见最下方说明块★）</b><br>
 后台 WEB 新增「FM 自动搜台 / 预置台」卡片：台名 / 频率就地编辑、单台增删清空、CSV 导入导出（<code>freq,name</code>）、信号限值 10~60 dBμV、覆盖 / 追加 / 中止搜台；<code>/api/status</code> 增加 <code>fmPresetCount / fmScanPct / fmScanFound …</code>。网络电台节目表与 FM 预置台是<b>两张独立表</b>，互不干扰。<br>
 <span class="lab">长按 A</span><span style="color:#25d0d8;font-weight:700">预留提示 → 全局搜台并自动保存</span><br>
 <span class="lab">短按 A</span><span style="color:#25d0d8;font-weight:700">切模式 → 循环切换存台</span><br>
 <span class="lab">双击 A</span><span style="color:#25d0d8;font-weight:700">★切 FM / AM / 网络★</span><br>
 <span class="lab">RDS 后</span><span style="color:#25d0d8;font-weight:700">101.10 MHz + 存台数</span>
</div>
<div class="psdemo">
 <b>本轮改动：标尺标出已存频率 · 覆盖搜台清空旧记忆 · 重启不丢（README §8.34）</b><br>
 ① <b>标尺可视化</b>：在频率卡与游标之间空白的 <code>y=76..82</code> 加一排 3×6 px 小钉，位置用与游标完全相同的 <code>2+(f-lo)×296/span</code> 公式，所以小钉、大频率数字、RDS 后频率三者永远对齐。★搜台中橙色小钉逐个亮起、游标跟着采样点从 87.5 扫到 108.0（§8.39 起 75.0→108.0）★；平时暗青 = 已存台，当前台亮青；AM / 网络模式整排隐藏。FNV-1a 签名 + 差异更新，不闪。<br>
 ② <b>按实机要求改掉两条覆盖语义</b>：§8.33 的「覆盖保留同频旧名」「空结果不清表」作废。现在 <code>append=false</code>（长按 A / WEB 全局搜台）会把<b>整张旧表作废</b>——频率、台名、顺序全部清空，只写本次搜到的频率，台名重置为 <code>FM 101.10</code>；一个台都没搜到也照常清空并落盘。报告改成「已清空上次 N 台记忆 · 本次记录 M 台」。<code>append=true</code> 追加搜台仍保留旧表与自定义台名。<br>
 ③ <b>重启不丢</b>：小钉直接读 NVS 恢复的预置表，开机即亮；覆盖后选中下标重置到第 1 个新频率。持久化、回读校验、当前台下标写盘全部沿用 §8.33，未削弱。<br>
 <span class="lab">标尺新增</span><span style="color:#25d0d8;font-weight:700">y=76..82 一排小钉（不压游标 / 标签）</span><br>
 <span class="lab">覆盖搜台</span><span style="color:#25d0d8;font-weight:700">合并旧表 → ★清空旧记忆，只记新频率★</span><br>
 <span class="lab">空结果</span><span style="color:#25d0d8;font-weight:700">保留原表 → 清空并落盘（0 台）</span><br>
 <span class="lab">重启后</span><span style="color:#25d0d8;font-weight:700">小钉位置 / 台数 / 当前台 全部复原</span>
</div>
<div class="psdemo">
 <b>紧急修复：开机 LoadProhibited 0xffffffff 连续重启（README §8.35）· 屏上 UI 一字未改</b><br>
 实机日志每次都停在 <code>[FM] 预置台：无历史记录</code> 打印完的瞬间：<code>EXCVADDR = A2 = A11 = 0xffffffff</code>、7 次 backtrace 完全一致。根因是 <b>fm_presets.cpp 把大数组全放在 8KB 的 loopTask 栈上</b>：<code>init()</code> 单帧 ≈6.6 KB（<code>char buf[4096]</code> + <code>FmPreset tmp[64]</code>）、<code>import_csv()</code> ≈7.2 KB、<code>commit_scan()</code> ≈4.8 KB、<code>persist()</code> ≈4.0 KB，函数返回时返回地址被踩成 -1 → 读 0xffffffff → 复位。<br>
 ① <b>5 份工作区搬到模块级 static</b>（BSS），栈帧降到几十字节；指针化后 <code>sizeof</code> 全部指向数组本体，回滚 memcpy 不会被截成 4 字节；每个入口显式清零，反复 init 不残留。② <b>64 个 LVGL 小钉改按需懒创建</b>：<code>ui_init()</code> 不再预建对象挤 48KB 内存池，新增精简 <code>mk_mark()</code>。③ <b>.ino 加 4 条 [BOOT] 分段日志 + 栈水位</b>，实板一眼确认。<br>
 ★为什么之前的 PC 测试全过却仍崩★：PC 默认栈 8 MB，<code>char buf[4096]</code> 完全无害，语法预检与功能回归都照不到嵌入式任务栈水位。<br>
 <span class="lab">烧录后</span><span style="color:#25d0d8;font-weight:700">应顺序出现 4 条 [BOOT] 日志且不再重启 · 栈余量数 KB</span><br>
 <span class="lab">屏上变化</span><span style="color:#8fa3c0">当时为零（标尺小钉、手势、颜色、坐标全部照旧）</span>
</div>
<div class="psdemo">
 <b>历史记录：FM 页 RDS 徽章后边的「等待电台信息」删除（README §8.36）· ★§8.50 起已改回完整显示★</b><br>
 未锁台时 <code>app_state</code> 初始化与 <code>tef_read_status()</code> 仍会把 <code>app.rdsPs</code> 写成占位（WEB <code>/api/status</code> 与诊断需要区分「还没拿到 RDS」），但<b>屏上不再摆这行字</b>：<code>ui.cpp</code> 新增 <code>fm_rds_ps_for_screen()</code>，只把 <code>等待电台信息</code> / <code>等待电台信息…</code> 映射成空串；<code>rdsPsLbl</code> 创建时也从占位改成空串，首帧不会闪一下。★真正收到 RDS PS（例如 <code>CITY FM</code>）时照常显示★。<br>
 屏① 在 §8.36 时是<code>[RDS][101.10][MHz][右段留空]</code>；★§8.50 起屏① 改为显示完整 6 字「等待电台信息」★，因为旧 16B 缓冲把它截成了 5 字。第二行仍是「存台 04/05 中央 音乐之声」。坐标、字体、颜色、差异更新、标尺小钉、A 键手势全部不动；<code>rdswait 0</code> 可回到本块描述的留空状态。<br>
 <span class="lab">未锁台右段</span><span style="color:#25d0d8;font-weight:700">§8.36 → 留空　|　★§8.50 → 完整 6 字（当前）★</span><br>
 <span class="lab">真实 PS</span><span style="color:#8fa3c0">CITY FM 等仍正常显示</span><br>
 <span class="lab">WEB 诊断</span><span style="color:#8fa3c0">/api/status 的 rds 占位保留</span>
</div>
<div class="psdemo">
 <b>本轮改动：A 键手势按页面分派（README §8.37）</b><br>
 按实机要求：<code>AM 调幅</code> 页 <b>A 单击</b> 循环 <b>短波 → 中波 → 长波</b>、<b>A 双击</b> 切到 <b>网络电台</b>、<b>A 长按留空无动作</b>；<code>网络电台</code> 页 <b>A 单击留空无动作</b>、<b>A 双击切回 FM 调频</b>、<b>A 长按留空无动作</b>。<b>FM 页三手势完全不变</b>：单击切存台 / 双击进 AM / 长按全局搜台并自动保存。<br>
 实现在 <code>encoder.cpp</code>：第一下短按仍挂起 300ms 等双击，但新增 <code>s_aPendingMode</code> <b>锁定第一下所在页面</b>，WEB 在这 300ms 内改模式也不会让单击/双击跑错页面。AM 单击不用枚举顺序的 <code>app_cycle_am_band()</code>，而是显式顺序表 <code>{AM_SW, AM_MW, AM_LW}</code>；离开 AM 复位，重新进入第一下必为短波。AM / 网络页长按直接 <code>return</code>，不弹提示、不切页、不搜台。<br>
 屏上底栏同步：FM <code>A切台·连按换页·B音量</code> / AM <code>A波段·长按菜单·B音量</code>（§8.38 起） / 网络 <code>连按回FM·B音量/静音</code>；第 ⑥ 屏手势表改成按页面三行。WEB 说明与 <code>/api/fm/info</code> 空列表提示也同步。<br>
 <span class="lab">AM 单击</span><span style="color:#25d0d8;font-weight:700">短波 → 中波 → 长波 → 短波</span><br>
 <span class="lab">AM / 网络长按</span><span style="color:#25d0d8;font-weight:700">§8.37 时留空无动作；★§8.38 起 AM 长按改为弹出 17 段频率菜单★，网络页仍无动作</span><br>
 <span class="lab">双击</span><span style="color:#25d0d8;font-weight:700">AM → 网络电台 → FM → AM</span><br>
 <span class="lab">FM 页</span><span style="color:#8fa3c0">单击切存台 / 长按搜台 / 标尺小钉 全部保留</span>
</div>
<div class="psdemo">
 <b>历史记录：AM 频率菜单 17 段（README §8.38）· ★§8.51 起屏上改称「频段列表」并删除列表内操作提示★</b><br>
 第 ⑦ 屏就是菜单弹出的样子：7 行可见窗口、选中行深橙高亮、<code>07/17</code> 计数、底部操作提示。完整清单（单位 kHz，★除第 02 段按 §8.40 改为 525-1605，其余一字不改★）：<br>
 <table class="amtable">
  <tr><td><code>LW 144-288</code></td><td><code>AM 525-1605</code></td><td><code>160M 2300-3500</code></td></tr>
  <tr><td><code>80M 3500-4000</code></td><td><code>SW1 4000-5500</code></td><td><code>SW2 5500-6500</code></td></tr>
  <tr><td><code>40M 6500-7300</code></td><td><code>SW3 7200-8000</code></td><td><code>SW4 9000-11000</code></td></tr>
  <tr><td><code>SW5 11000-13000</code></td><td><code>SW6 13000-14000</code></td><td><code>20M 14000-15000</code></td></tr>
  <tr><td><code>SW7 15000-17000</code></td><td><code>SW8 17000-18000</code></td><td><code>15M 20000-21400</code></td></tr>
  <tr><td><code>SW9 21400-22800</code></td><td><code>CB 26000-27000</code></td><td><code>—</code></td></tr>
 </table>
 两处「看起来不合理」是实机清单原文，<b>故意保留</b>：<code>40M(6500-7300)</code> 与 <code>SW3(7200-8000)</code> 重叠 7200-7300；<code>SW8</code> 截止 18000、<code>15M</code> 从 20000 起，中间无段。<code>LW 144</code> 低于旧 LW 下限 153、<code>CB 27000</code> 高于旧 SW 上限 26100，所以 <code>band_min/band_max</code> 改成读「当前菜单段」的 <code>app.amRangeLo/Hi</code>，<b>调谐钳位、标尺 3 个刻度、AM 信息卡标题一起联动</b>。<br>
 菜单内 A 单击<b>立即确认、绕过 300ms 双击窗口</b>（否则会被判成双击切到网络电台）；再长按 A / B 短按 / B 长按取消，A+B 组合键在菜单态被屏蔽。浮层<b>第一次弹出才创建</b> 7 行对象，之后只 show/hide，不挤 48KB 的 LVGL 内存池。选中段写 NVS <code>triam/seg</code>，重启不丢；WEB 等价命令 <code>ammenu SW9</code> / <code>ammenu 16</code>。<br>
 <span class="lab">菜单内 A 旋转</span><span style="color:#25d0d8;font-weight:700">上下选段，不调谐频率</span><br>
 <span class="lab">菜单内 A 单击</span><span style="color:#25d0d8;font-weight:700">★确认并调谐，段名/标尺/标题同步★</span><br>
 <span class="lab">选中后频率</span><span style="color:#8fa3c0">落在新段内保留，否则取段首（7250 在重叠区不跳）</span><br>
 <span class="lab">段名与范围</span><span style="color:#8fa3c0">全 ASCII · 字库零改动 · 编译体积不变</span><br>
 <span class="lab">FM / 网络页</span><span style="color:#8fa3c0">§8.37 手势全部照旧</span>
</div>
<div class="psdemo">
 <b>本轮改动：屏幕侧 FM 调频量程 75–108 MHz（README §8.39）</b><br>
 按实机要求把 FM 下限 <code>87.5</code> 改成 <code>75.0</code> MHz，上限 <code>108.0</code> 不变。只改 <code>config.h</code> 的 <code>FM_MIN_KHZ 75000UL</code> 一个宏，<b>屏上标尺 3 个刻度、旋钮调谐钳位与到顶回绕、全频段搜台起止、CSV / WEB 频率校验、TEF Tune_To 换算一起联动</b>。<br>
 屏① 现在显示 <code>75.0 / 91.5 / 108.0</code> 三个刻度，游标与存台小钉按 <code>x = 2+(f-75000)*296/33000</code> 重排；<code>101.10 MHz</code> 的游标从 x=196 移到 <b>x=236</b>，五颗小钉跟着量程一起右移，和频率数字仍然对齐。搜台从 206 点变成 <b>331 点</b>（33000 kHz / 100 kHz + 1），通知、串口日志、WEB 报告、CSV 报错文案全部同步成 <code>75.0→108.0</code>。<br>
 <span class="lab">屏上标尺</span><span style="color:#25d0d8;font-weight:700">87.5 / 98.0 / 108.0 → 75.0 / 91.5 / 108.0</span><br>
 <span class="lab">全局搜台</span><span style="color:#25d0d8;font-weight:700">206 点 → 331 点（75.00~108.00 MHz）</span><br>
 <span class="lab">87.50 MHz</span><span style="color:#8fa3c0">从「越界」变成合法频率；74.90 仍被拒绝</span><br>
 <span class="lab">AM / 网络 / 字库</span><span style="color:#8fa3c0">§8.38 菜单、手势、字库零改动</span><br>
 <span class="lab">射频覆盖</span><span style="color:#8fa3c0">75.0~87.5 MHz 能否真收到台取决于 TEF6686 实板与补丁，沙盒未替你实测</span>
</div>
<div class="psdemo">
 <b>本轮改动：AM 频率菜单第 02 段 531-1701 → 525-1605 kHz（README §8.40）</b><br>
 按实机要求只改 <code>am_menu.cpp</code> 17 段表里的一行：<code>{ "AM", 525, 1605, AM_MW }</code>，其余 <b>16 段名称 / 上下限 / 物理波段一字未动</b>。因为 §8.38 已把 <code>band_min/band_max</code> 改成读当前菜单段，<b>不需要改 ui.cpp 一行</b>，屏上三处自动联动：<br>
 屏② 标尺 <code>531 / 1116 / 1701</code> → <b><code>525 / 1065 / 1605</code></b>，信息卡标题 → <code>AM / AM 525-1605 · 990 kHz</code>，游标按 <code>x=2+(f-525)*296/1080</code> 重排；第 ⑦ 屏菜单第 2 行 → <b><code>02 AM 525-1605 kHz</code></b>。旋钮钳位与到顶回绕、WEB <code>ammenu AM</code>、串口开机日志也一起变。<br>
 <span class="lab">菜单 02 段</span><span style="color:#25d0d8;font-weight:700">531-1701 → 525-1605 kHz</span><br>
 <span class="lab">屏② 标尺</span><span style="color:#25d0d8;font-weight:700">525 / 1065 / 1605</span><br>
 <span class="lab">旧 MW 常量</span><span style="color:#8fa3c0">config.h 的 531 / 1602 只是未初始化兜底，故意不改；TEF 硬件 MW 522-1710，新段是合法子集</span><br>
 <span class="lab">重启</span><span style="color:#8fa3c0">NVS 存的是段下标不是范围，旧设备升级后自动套用新值；990 kHz 仍在段内，不跳段首</span><br>
 <span class="lab">其余 16 段 / FM 75-108 / 字库</span><span style="color:#8fa3c0">全部照旧，全 ASCII 数字，字库零改动</span>
</div>
<div class="psdemo">
 <b>本轮改动：音量听感曲线（README §8.41）· 修「网络电台要开到 30 才有声音」</b><br>
 能开到 30 出声说明解码 / I2S / MUTE / 功放全通，<b>不是硬件故障</b>：§8.28 为让 FM/AM 与网络严格对齐，把系统统一到<b>线性幅度</b> <code>gain=v</code>，等效 <code>20log10(v/100)</code>，低段衰减极快——<code>5% = -26 dB</code>、<code>10% = -20 dB</code>、<code>20% = -14 dB</code>、<code>30% = -10 dB</code>；叠加 CS4345 / 功放增益偏小，30 以下几乎听不见。<br>
 本轮把「屏显刻度 v」与「等效幅度 gain」解耦：<code>gain = VOL_GAIN_LUT[curve][v]</code>，TEF 写 <code>20log10(gain/100)</code> dB、网络写 <code>setVolume(gain)</code>，<b>两条链路仍由同一个 gain 驱动</b>，不会退回 §8.28 之前「网络小 24 dB」的老问题。出厂默认<b>听感曲线</b> <code>gain=10√v</code>。<br>
 <span class="lab">10% 响度</span><span style="color:#25d0d8;font-weight:700">-20 dB → -10 dB（等于旧 30%），不用再拧到 30</span><br>
 <span class="lab">5% 响度</span><span style="color:#25d0d8;font-weight:700">-26 dB → -13 dB（抬 13 dB）</span><br>
 <span class="lab">三档可切</span><span style="color:#8fa3c0">听感（默认）/ 增强 / 线性（旧行为可完整回退），<code>volcurve 0|1|2</code> 或 WEB 按钮，立即生效 + 写 NVS</span><br>
 <span class="lab">100% / 0%</span><span style="color:#8fa3c0">三条曲线都 0 dB = MAX（不放大、不削波）/ gain 0 = 静音；屏显仍是 0–100 / MAX，UI 一行未改</span><br>
 <span class="lab">FM/AM 一致性</span><span style="color:#8fa3c0">≤0.5 dB 舍入误差；voltrim 仍只降不升</span><br>
 <span class="lab">旧设备升级</span><span style="color:#8fa3c0">NVS 无 volcurve 键 → 自动用默认「听感」，音量值不迁移、不重置</span>
</div>
<div class="psdemo">
 <b>本轮改动：网络电台稳定性（README §8.42）· 断流自动恢复</b><br>
 旧版 <code>net_audio_loop()</code> 只有一句 <code>s_audio.loop()</code>：流被服务端踢掉、HTTP 超时、解码卡死之后<b>再无声，屏上却还写着「播放」</b>，只能手动切台或重启；WiFi 掉线时库内 HTTP 读还可能把整个主循环（LVGL / WiFi 重连 / WEB）拖住。本轮把<b>用户意图 s_wantPlay</b> 与<b>库运行态</b>彻底分开，加一层 250ms 节流的非阻塞看门狗（<code>s_audio.loop()</code> 仍每轮高频调用）。<br>
 <span class="lab">卡死判定</span><span style="color:#25d0d8;font-weight:700">连接 8s 无进展 / 缓冲与播放时间连续 12s 凝固 → 判失败并重连</span><br>
 <span class="lab">重连退避</span><span style="color:#25d0d8;font-weight:700">1.5 → 3 → 6 → 12 → 20s 封顶，成功后归零（不制造重连风暴）</span><br>
 <span class="lab">eof 处理</span><span style="color:#8fa3c0">只记诊断 + 2s 快速恢复路径，不在回调里立刻重连 → HLS 分片边界不会被误伤</span><br>
 <span class="lab">切台 / 重连</span><span style="color:#8fa3c0">先 <code>stopSong()</code>、<b>下一帧</b>才 <code>connecttohost()</code>；预滚静音防爆音（缓冲填满即解除，最长 4s）；重申音量曲线与 ICY 诊断</span><br>
 <span class="lab">WiFi 联动</span><span style="color:#8fa3c0">掉线主动停解码防主循环阻塞，恢复后<b>立即续播</b>且清零退避；空 URL / 非 http(s) 直接判失败</span><br>
 <span class="lab">屏上播放行</span><span style="color:#25d0d8;font-weight:700">连接中 / 重连中 / 等待 WiFi / ● 播放 / ○ 停止</span>（退避期不再误显示「停止」）<br>
 <span class="lab">WEB 命令</span><span style="color:#8fa3c0"><code>netretry</code> 立即重连 · <code>netrec 0|1</code> 开关（写 NVS）· <code>netdiag</code> 串口诊断；状态卡显示连接/自动重连/卡死/eof/WiFi 暂停恢复/连续播放/退避</span><br>
 <span class="lab">默认与兼容</span><span style="color:#8fa3c0">旧设备无 <code>netrec</code> 键 → 自动开；FM/AM、音量曲线、StreamTitle、AM 菜单、字库全部零改动</span>
</div>
<div class="psdemo">
 <b>本轮改动：接入 MiSans-Bold-Wide 字体（README §8.43）· 屏上文字变粗，布局不动</b><br>
 用户提供 <code>MiSans-Bold-Wide.ttf</code>（7.96 MB / 29601 字形 / 29414 码点 / <code>MiSans Bold</code> / unitsPerEm 1000）。实测汉字 advance = <b>1.18em</b>（16px 字号下 18.88px），数字 0 = 0.798em；直接换成原生宽体，138px 标签会从 8.6 个汉字降到 <b>7.3 个</b>，「等待 WiFi 03:24」涨到 147.9px 越界，20+ 处固定文案要重排。<br>
 <span class="lab">方案</span><span style="color:#25d0d8;font-weight:700">横向归一 H_SCALE = 1/1.18 = 0.847458</span>：A8 位图与 advance 一起缩放，<b>保留 Bold 字形粗细与轮廓，汉字宽度回到 1em（16px）</b><br>
 <span class="lab">效果</span><span style="color:#8fa3c0">整屏字重明显更粗；3759 个汉字 advance 逐字与旧 Regular 相同，所有坐标 / 宽度 / 滚动判据不变</span><br>
 <span class="lab">唯一布局改动</span><span style="color:#8fa3c0"><code>netRateLbl</code> 138 → 150px（"128k · AAC · 44k" 归一后 142.1px），右卡片 x=160 可用到 310，不挪坐标</span><br>
 <span class="lab">字库</span><span style="color:#8fa3c0"><code>misans_16.c</code> 4010 字形 / 4bpp / 位图 497281 B（旧 485617 B，<b>仅 +11.4 KB</b>）；<code>misans_16m.c</code> 118 字形 / 9259 B（+965 B）；line_height 18 / base_line 4 / bpp 4 / LARGE=0 全不变</span><br>
 <span class="lab">字集不变</span><span style="color:#8fa3c0">GB2312 一级 3755 字 + 常用标点 + 源码扫描字符，零缺字；TTF 已收进 <code>tools/fonts/</code>，两条生成脚本可直接复现</span><br>
 <span class="lab">想换回 / 想上宽体</span><span style="color:#8fa3c0"><code>MISANS_TTF=.../MiSans-Regular.ttf</code> 回旧版；<code>MISANS_H_SCALE=1</code> 生成原生 1.18em 宽体（需按 README §8.43 的适配清单改标签宽度）</span><br>
 <span class="lab">对比图</span><span style="color:#8fa3c0">见随包 <code>preview/字体对比_Bold-Wide.png</code>：旧 Regular / 归一 Bold-Wide / 原生宽体 三行放进 138px 标签框</span>
</div>
<div class="psdemo">
 <b>本轮改动：频率大字也用 MiSans-Bold-Wide（README §8.44）· 整屏字体体系统一</b><br>
 旧版频率大字 <code>freqLbl</code> 用 LVGL 内置 <code>lv_font_montserrat_48</code>、单位 <code>MHz / kHz</code> 用 <code>lv_font_montserrat_16</code>，与 §8.43 刚换掉的正文不是一套字体。本轮新增 <b>48px 频率专用字库 <code>misans_freq48.c</code></b>（同一个 <code>MiSans-Bold-Wide.ttf</code>，同 H_SCALE、同 4bpp PLAIN），大字与单位全部归入 Bold-Wide 体系。<br>
 <span class="lab">仍然归一</span><span style="color:#25d0d8;font-weight:700">H_SCALE = 0.847458（与主字库完全一致）</span>：48px 原生宽体下 <code>108.00 = 198.9px</code>、<code>27000 = 183.4px</code> 都会撑爆 182px 容器；归一后 <b>168.5 / 155.5px</b>，FM 75.00~108.00、AM 144~27000 全部零裁切<br>
 <span class="lab">垂直落位</span><span style="color:#8fa3c0">line_height=52 / base_line=8，数字顶落在 y=6、底 y=46，在 (10,0,182,52) 容器内上下各留 6px；沿用主字库 <code>ofs_y = ASCENT - y1</code> 公式</span><br>
 <span class="lab">字库</span><span style="color:#8fa3c0"><code>misans_freq48.c</code> 95 个 ASCII 字形 / 4bpp / 位图 <b>51046 B（49.8 KB）</b> / line_height 52 / LARGE=0；只给 <code>freqLbl</code> 用，Arduino IDE 自动编译根目录 .c</span><br>
 <span class="lab">单位</span><span style="color:#8fa3c0"><code>freqUnitLbl</code> 直接改 <code>&misans_16</code>（§8.43 已是 Bold-Wide 归一），<code>MHz / kHz</code> 约 36.6px，56px 标签完整可读；<code>调谐频率</code>、标尺刻度、RDS 后频率本来就是 misans_16</span><br>
 <span class="lab">省 Flash</span><span style="color:#25d0d8;font-weight:700">lv_conf.h 关掉 Montserrat 16 / 20 / 32 / 48 四档</span>（全工程再无引用），只留 14 给 <code>LV_FONT_DEFAULT</code> 与 display.cpp；新增字库 49.8 KB 由关掉的内置字体抵消，对之前那条 108% 报错只会更有利<br>
 <span class="lab">没动</span><span style="color:#8fa3c0">卡片 (0,0,196,72)、四个标签坐标与宽度、颜色、差异更新、标尺与存台小钉、AM 17 段菜单、A 键手势、FM 搜台、网络流韧性（§8.42）全部一字未改</span><br>
 <span class="lab">预览说明</span><span style="color:#8fa3c0">离线 HTML 用 900 字重做 CSS 近似，无法内嵌 7.96MB TTF；真实字形与四组频率落位见 <code>preview/字体对比_频率大字.png</code></span><br>
 <span class="lab">想上原生宽体</span><span style="color:#8fa3c0"><code>MISANS_H_SCALE=1 python3 tools/gen_misans_freq.py</code>，但需把 <code>freqLbl</code> 扩到 ≥200px 或缩到 44px，否则 108.00 会裁</span>
</div>
<div class="psdemo">
 <b>本轮改动：FM / AM / 网络电台 都没声音 → 全链路自检 + 一键恢复（README §8.45）</b> <span style="color:#ff6b3d;font-weight:700">★下述「② 试极性」已由 §8.47 结案：实机确认 GPIO45=LOW 工作★</span><br>
 三个模式同时无声，问题一定不在某个解码器或 TEF 补丁，而在三条链路<b>共用</b>的那一节。逐条审计 <code>app_set_mute()</code> / <code>apply_volume()</code> / <code>settings_load()</code> / <code>net_audio_init()</code> / <code>settings_apply()</code> / <code>app_set_mode()</code> / <code>setup()</code> 后，<b>代码里没有必然让三模式全静音的死 bug</b>——真正的问题是 <code>quietLog</code> 默认开，开机连一行音频状态都不打印，四个运行时状态全是黑盒。<br>
 <span class="lab">① 静音已开启</span><span style="color:#ff6b3d;font-weight:700">GPIO45 + TEF AUDIO_Set_Mute(1) + audioI2S setMute(true) 三重静音</span>，屏上橙色「静音」徽章<br>
 <span class="lab">② 极性（已结案）</span><span style="color:#25d0d8;font-weight:700">★旧版把宏猜反了★：按「低电平静音/高电平工作」写，开机把 GPIO45 钉在 HIGH=静音 → 三模式全无声。实机确认 LOW 工作 / HIGH 静音，§8.47 已改宏并自动归位旧 <code>muteinv</code></span><br>
 <span class="lab">③ 音量=0</span><span style="color:#8fa3c0">gain=0 → TEF -60dB 且 setVolume(0)，两条链路全哑</span><br>
 <span class="lab">④ 启动未稳</span><span style="color:#8fa3c0">§8.35 的 Guru Meditation 还在反复重启 → 看串口有没有 4 条 <code>[BOOT]</code> 与 <code>[AUD]</code></span><br>
 <span class="lab">开机自检</span><span style="color:#25d0d8;font-weight:700">[AUD] 三行强制打印，不受 quietLog 约束，只打一次不产生周期 USB 噪声</span>：栈余量 / 静音 / 音量 / curve→gain / TEF dB / I2S steps / MUTE 极性 / GPIO45 实际电平 / TEF present·initOk·active·softMute / NET wantPlay·outMute·台数<br>
 <span class="lab">audiofix</span><span style="color:#8fa3c0">清卡住的预滚静音 → <code>app_set_mute(false)</code> 统一解除 → 音量 0 回 <b>10（§8.47 默认）</b> → 网络模式保持 TEF 软静音（防串音）→ FM/AM 重调谐 / 网络重连 → <code>settings_save()</code> 写 NVS → 打印修复前后两份快照</span><br>
 <span class="lab">ampmute</span><span style="color:#8fa3c0"><code>ampmute low</code> = 工作（默认）/ <code>ampmute high</code> = 静音（调试），保留给换板或量电平；<code>ampmute release</code> 恢复自动</span><br>
 <span class="lab">WEB</span><span style="color:#8fa3c0">控制台最上方新增「★ FM / AM / 网络电台 都没声音？先点这里」卡片 + <code>/api/audio</code>，状态行每秒显示判定与 GPIO45 电平；按钮 audiofix / 读取全链路 / ampmute low·high / defreset / mute 0 / vol 10 / audiodiag</span><br>
 <span class="lab">没动</span><span style="color:#8fa3c0">音量 LUT 三档、<code>app_set_mute()</code>、<code>apply_volume()</code>、NVS 键名、§8.42 预滚静音双兜底与指数退避、§8.44 频率大字、§8.43 字库、§8.41 音量曲线、§8.35 启动栈溢出修复、AM 频率菜单（§8.38）17 段、屏上 UI 与 lv_conf.h 全部一字未改</span><br>
 <span class="lab">判读口诀</span><span style="color:#25d0d8;font-weight:700">没 [AUD] = 还在重启 → 先点 defreset / audiofix → GPIO45 应为 0 → 仍无声查功放供电</span>
</div>
<div class="psdemo">
 <b>本轮改动：状态栏 WiFi / 电量用 LVGL 默认图标 + 电池采样（README §8.46）</b><br>
 旧版 <code>(224,4,88,16)</code> 一格纯文字 <code>"WiFi -52"</code>，右侧没有电量。现在拆成 <code>(202,4,54,16)</code> WiFi + <code>(256,4,56,16)</code> 电量两格，左侧 chip 与中间时钟坐标不变。<br>
 <span class="lab">WiFi 图标</span><span style="color:#25d0d8;font-weight:700">LV_SYMBOL_WIFI（U+F1EB）</span> + RSSI 数字；<b>状态栏竖条电量</b>用 <code>LV_SYMBOL_BATTERY_EMPTY / 1 / 2 / 3 / FULL</code>（U+F240~F244），按 0-19 / 20-44 / 45-69 / 70-89 / 90-100 五档切竖条格数 + 百分比<br>
 <span class="lab">关键技术点</span><span style="color:#ff6b3d;font-weight:700">★U+F2xx 私有区码点，MiSans-Bold-Wide 里没有这些字形★</span>：给 <code>misans_16.c</code> 的 <code>lv_font_t.fallback</code> 挂 <code>LV_FONT_DEFAULT</code>（montserrat_14 自带 LVGL 内置符号段），LVGL 查不到码点自动回退 → <b>图标走 LVGL 默认字体，汉字与数字仍全部走 §8.43 Bold-Wide</b>，字重体系零回退<br>
 <span class="lab">位图零改动</span><span style="color:#8fa3c0">4010 字形 / 485.6 KB 一个字节没动，只多一个 fallback 指针；<code>gen_misans_font.py</code> 同步输出，重新生成不丢</span><br>
 <span class="lab">电量来源</span><span style="color:#8fa3c0">GPIO3 = ADC1_CH2 外部分压（BAT_DIV_RATIO 2.0），8 次平均 → <code>Vbat = raw/4095 × 3.3 × batDiv × batCal</code> → 3.30V=0% / 4.20V=100% 线性钳位；每 1s 采样，屏上与 <code>/api/status</code> 同一份镜像</span><br>
 <span class="lab">无效兜底</span><span style="color:#25d0d8;font-weight:700">电压落在 0.20~5.00V 之外 → 空电池 + "--"</span>，未接分压 / 浮空 / 分压接错都不会误报 0% 或 100%；低电量 &lt;20% 变橙且只在颜色变化时写 style，不破坏差异更新防闪烁<br>
 <span class="lab">参数现场改</span><span style="color:#8fa3c0">用户给的 <code>g_state.batDiv / batCal</code> 本工程等价为 <code>cfg.batDiv / cfg.batCal</code> + NVS 键 <code>batdiv / batcal</code>；WEB / 串口 <code>batdiv</code> / <code>batcal</code> / <code>batget</code>，<b>无需重新编译</b>；旧设备无键自动用出厂值，越界钳回</span><br>
 <span class="lab">未驱动</span><span style="color:#8fa3c0"><code>PIN_AUDIO_SRC_SEL</code>(GPIO13) 按原文保留宏与注释，本轮不驱动——现有 <code>app_set_mute()</code> 已用 TEF 软静音做两条模拟源互斥，再加 GPIO 只会引入两套状态源。两脚原图未标注，可按实际硬件改</span><br>
 <span class="lab">没动</span><span style="color:#8fa3c0">§8.43 字库 / §8.44 频率大字 / §8.42 网络流韧性 / §8.41 音量曲线 / §8.45 音频自检 / §8.35 启动栈溢出修复 / AM 频率菜单（§8.38）17 段 / 音量·静音·TEF·I2S·WiFi 链路 / <code>lv_conf.h</code> 全部一字未改</span>
</div>
<div class="psdemo">
 <b>本轮改动：四项出厂默认 + GPIO45 极性归位（README §8.47）</b><br>
 实机给出：<code>GPIO45 = LOW</code>、<b>A 键 / B 键均反向</b>、<b>亮度 25%</b>、<b>默认音量 10%</b>。<br>
 <span class="lab">① 结案</span><span style="color:#ff6b3d;font-weight:700">★「GPIO45 = LOW」把上一轮三模式无声的悬案结了★</span>：旧版按「常见功放低电平静音 / 高电平工作」猜宏，<code>setup()</code> 开机把脚钉在 <b>HIGH = 静音</b>，三条链路在功放前被统一掐断。<code>muteinv</code> 点一下有声，只是因为它把工作电平翻成了 LOW<br>
 <span class="lab">改宏</span><span style="color:#25d0d8;font-weight:700"><code>AMP_MUTE_ACTIVE=HIGH</code> / <code>AMP_MUTE_RELEASE=LOW</code> / <code>AMP_WORK_LEVEL=LOW</code> / <code>DEF_MUTE_INVERT=0</code></span>；<code>app_amp_mute_pin(false)</code> 开机即输出 LOW，不再靠反转标志绕。<code>muteinv</code> 只留给换板<br>
 <span class="lab">自检升级</span><span style="color:#8fa3c0"><code>audio_diag.h</code> 比较 <code>digitalRead(GPIO45)</code> 与期望 <code>LOW(0)</code>，不等就报「GPIO45 工作电平错误 → 三模式全无声」；<code>audiofix</code> <b>先归位极性、再解静音</b>，反过来会又写成 HIGH</span><br>
 <span class="lab">② 其余三项</span><span style="color:#8fa3c0"><code>encAReverse / encBReverse = true</code> → <code>encoders_set_reverse()</code>；<code>brightness = 25</code> → <code>display_set_brightness()</code>；<code>VOLUME_DEFAULT = 10</code>（听感曲线 gain=32 / -10 dB，<b>不会低段无声</b>）；<code>audiofix</code> 音量 0 的恢复目标也跟着变 10</span><br>
 <span class="lab">③ NVS 迁移</span><span style="color:#ff6b3d;font-weight:700">★只改出厂默认没用★</span>：老设备 <code>br / enca / encb / vol100 / muteinv</code> 会把新默认盖掉；尤其旧 <code>muteinv=true</code> 在新宏下反而把工作态变回 HIGH。故加一次性键 <code>cfgv2</code>：首次升级强制写回四项并落盘，之后<b>完全尊重</b>用户后续修改<br>
 <span class="lab">命令</span><span style="color:#8fa3c0"><code>defreset</code> 四项立即应用到硬件（GPIO45 / 编码器 / 背光 / 音量）+ 写 NVS；<code>defget</code> 回显「出厂默认 vs 当前生效值」；<code>muteinv / ampmute / enca / encb / bright / vol</code> 全部保留可单独改</span><br>
 <span class="lab">屏面</span><span style="color:#8fa3c0">本页底栏音量 57% → <b>10%</b>、设置页亮度 85% → <b>25%</b>、旋钮 A/B 方向「正向」→<b>「反向」</b>；WEB mock 同步 <code>volume:10 / brightness:25 / gain:32 / gpio45:0 / workLevel:0</code></span><br>
 <span class="lab">没动</span><span style="color:#8fa3c0">音量 LUT 三档、<code>app_set_mute()</code>、<code>apply_volume()</code>、<code>flip_level()</code> 一字未改；§8.46 状态栏图标 / 电池采样、§8.45 音频自检、§8.44 频率大字、§8.43 字库、§8.42 网络流韧性、§8.41 音量曲线、§8.35 启动栈溢出修复、AM 频率菜单（§8.38）17 段、屏上 UI 布局与 <code>lv_conf.h</code> 全部一字未改</span>
</div>
<div class="psdemo">
 <b>本轮改动：屏幕侧 WiFi 连接后状态图标为彩色（README §8.48）</b><br>
 实机要求：<code>屏幕侧修正 wifi 连接后状态图标为彩色</code>。<br>
 <span class="lab">旧版问题</span><span style="color:#ff6b3d;font-weight:700">§8.46 换了 LVGL 默认图标，但整格 <code>wifiLbl</code> 的 text_color 一直是 <code>C_DIM</code> 灰</span>——连上 WiFi 也灰、没连也灰，而离线预览里那个图标从一开始就是青色，<b>实机与预览对不上</b><br>
 <span class="lab">拆一格为两格</span><span style="color:#25d0d8;font-weight:700"><code>(202,4,18,16)</code> wifiIconLbl 只放 <code>LV_SYMBOL_WIFI</code> + <code>(220,4,36,16)</code> wifiRssiLbl 放 <code>" -52"</code></span>；<b>18 + 36 = 54px，总宽不变</b>，<code>clockLbl</code> / <code>batLbl</code> / <code>chipBg</code> 坐标一个像素没动<br>
 <span class="lab">只有图标彩色</span><span style="color:#8fa3c0">RSSI 数字永远 <code>C_DIM</code> 灰（与预览一致）；电池图标 / 百分比、时钟、模式 chip 一律不动。★没用单 label 内联重着色★，避免依赖 LVGL recolor 的版本差异导致真机编译失败</span><br>
 <span class="lab">三档颜色</span><span style="color:#8fa3c0"><b>未连接 = 灰 <code>0x8FA3C0</code></b>（旁边 <code>--</code>）· <b>已连接信号好 = 青 <code>0x25D0D8</code></b>（与 <code>C_FM</code> / 预览同款）· <b>已连接 RSSI &lt; -80 dBm = 橙 <code>0xFFA500</code></b>；不用红色以免和「静音 / 告警」撞色。逻辑在新增的 <code>statusbar.h</code>，PC 可真实编译回归</span><br>
 <span class="lab">不破坏差异更新</span><span style="color:#8fa3c0">图标文本恒为 <code>LV_SYMBOL_WIFI</code> 不需 set_text；只有颜色在灰 / 青 / 橙之间跳变时才用 <code>s_lastWifiCol</code> 挡住重复写一次 style，不会每 200ms invalidate 导致状态栏闪动</span><br>
 <span class="lab">本页两态</span><span style="color:#25d0d8;font-weight:700">前 3 屏（FM / AM / 网络电台）= 连接上常亮青色；第 7 屏（AM 频段列表）= 热点模式★呼吸闪烁★（§8.49）</span>；普通离线灰常亮不闪，见下一块内联示意，不用烧录也能对照<br>
 <span class="lab">没动</span><span style="color:#8fa3c0">§8.46 的 <code>LV_SYMBOL_*</code> 与 <code>misans_16</code> fallback、§8.47 四项出厂默认 / cfgv2 / defreset、§8.45 音频自检、§8.43/8.44 字库、§8.42 网络流韧性、§8.41 音量曲线、§8.38 AM 17 段菜单、WiFi 连接逻辑与 RSSI 采样来源、<code>lv_conf.h</code> 与字库位图 —— 全部一字未改，只是把已有状态<b>画</b>成彩色</span>
</div>
<div class="psdemo">
 <b>本轮改动：热点模式下 WiFi 标志呼吸闪烁，连接上后常亮（README §8.49）</b><br>
 实机要求：<code>屏幕侧，热点模式下 WIFI 标志呼吸闪烁，连接上后 wifi 标志常亮</code>。<br>
 <span class="lab">三态判定</span><span style="color:#25d0d8;font-weight:700">★连接上 WiFi → 常亮★（最高优先）· 未连且热点模式 <code>WIFI_AP</code> → 呼吸闪烁 · 其余离线 → 灰常亮不闪</span>；AP+STA 模式下 STA 也可能连着已存 WiFi，这时不该再闪<br>
 <span class="lab">三态小样</span><span class="sbswatch" style="color:#25d0d8">≋</span> 连接上·青常亮　<span class="sbswatch" style="color:#8fa3c0;animation:sbBreath 2s ease-in-out infinite">≋</span> 热点·呼吸（★§8.54 起改三色，见下方说明块★）　<span class="sbswatch" style="color:#8fa3c0">≋</span> 普通离线·灰常亮<br>
 <span class="lab">呼吸曲线</span><span style="color:#8fa3c0"><code>millis()</code> 整数三角波，周期 <b>2000ms</b>、<code>opa 64→255→64</code>，ui_update() 每 200ms 一拍正好 <b>10 档</b>；最小值 64(25%) 而不是 0，完全消失会像「图标没了」，25% 更像呼吸。最大 255 = <code>LV_OPA_COVER</code></span><br>
 <span class="lab">实现方式</span><span style="color:#8fa3c0">只改 18px <code>wifiIconLbl</code> 的整体 <code>lv_obj_set_style_opa()</code>；<b>不启用 LVGL 动画对象</b>，没有额外定时器、不依赖 LVGL tick / 动画开关，PC 可控时钟直接回归。<code>s_lastWifiOpa</code> 差异更新：呼吸时每拍写一次（本来就要变），<b>常亮时一帧都不写</b>，退出呼吸只补写一次 255 恢复</span><br>
 <span class="lab">颜色解耦</span><span style="color:#8fa3c0">§8.48 的三档颜色（灰 / 青 / 橙）一字未动，本轮只加透明度；RSSI 数字、电池竖条、时钟、模式 chip 全部不受影响。离线预览用等价的 <code>@keyframes sbBreath</code> 近似，首帧 opacity:1 保证静态截图也看得清</span><br>
 <span class="lab">现场验证</span><span style="color:#8fa3c0">WEB 命令速查新增 <code>wifimode ap</code>（切热点看呼吸）/ <code>wifimode radio</code>；状态卡「WiFi 图标动效」每秒回显 <code>breath / steady</code> 与当前 <code>opa</code>，<code>/api/status</code> 新增 <code>wifiMotion / wifiIconOpa</code> 两字段</span><br>
 <span class="lab">没动</span><span style="color:#8fa3c0">§8.48 拆格与配色、§8.47 四项默认、§8.46 图标 fallback、电池采样、AM 17 段菜单、音量曲线、网络流韧性、<code>lv_conf.h</code> 与字库位图、WiFi 连接逻辑与 RSSI 采样来源全部一字未改</span>
</div>
<div class="psdemo">
 <b>本轮改动：RDS 行「等待电台信息」显示不完整（README §8.50）</b><br>
 实机要求：<code>屏幕侧修正 收音机页面 RDS行 等待电台信息 显示不完整</code>。<br>
 <span class="lab">不是裁切</span><span style="color:#ff6b3d;font-weight:700">真因是 <code>app.rdsPs[16]</code> 装不下 6 汉字（UTF-8 18B + NUL = 19B）</span>，<code>snprintf</code> 按字节截成★「等待电台信」5 字★；§8.36 的精确 <code>strcmp</code> 又没匹配上，半截字反而摆到了 RDS 徽章后边。MiSans 16px 下 6 汉字只要约 <b>96px</b>，而标签有 <b>132px</b>，所以根本不是宽度问题<br>
 <span class="lab">三态对照</span><span style="color:#8fa3c0"><span style="color:#ff6b3d">等待电台信</span> 旧 · 缺「息」　→　<span style="color:#25d0d8;font-weight:700">等待电台信息</span> ★本轮 · 6 字齐全★　→　<code>CITY FM</code> 收到真实 RDS PS　→　<code>rdswait 0</code> 右段留空（回到 §8.36）</span><br>
 <span class="lab">修复 A</span><span style="color:#8fa3c0">新增 <code>rds_ps.h</code>：<code>RDS_PS_BUF 16 → 32</code>；<code>rds_ps_write()</code> 按 <b>UTF-8 字符边界</b>回退，任何容量都不会切出半个汉字。开机初始化与 <code>tef_read_status()</code> 每 1s 轮询都改用它</span><br>
 <span class="lab">修复 B</span><span style="color:#8fa3c0">占位判定从精确 <code>strcmp</code> 改成★前缀「等待电台」★，完整串 / 带省略号 / 旧截断串全部归一成完整 6 字再上屏；<code>rdsPsLbl</code> 创建时首帧就是完整文案，不闪半截。<code>/api/status</code> 的 <code>rds</code> 也走 <code>rds_ps_normalize()</code></span><br>
 <span class="lab">现场切换</span><span style="color:#25d0d8;font-weight:700"><code>rdswait 1</code> 完整显示（默认）· <code>rdswait 0</code> 留空</span>，立即生效并写 NVS；WEB 状态卡「RDS 占位显示」每秒回显<br>
 <span class="lab">没动</span><span style="color:#8fa3c0"><code>rdsPsLbl (166,4,132,20)</code> 坐标 / 宽度 / 字体 / 颜色 / 差异更新、FM 信息卡两行、标尺小钉、A 键三手势、§8.49 呼吸、§8.48 配色、§8.47 四项默认、电池采样、AM 17 段菜单、<code>lv_conf.h</code> 与字库位图全部一字未改</span>
</div>
<div class="psdemo">
 <b>本轮改动：AM 菜单改称「频段列表」· 删除列表内操作提示 · A 旋钮改正向（README §8.51）</b><br>
 实机要求：<code>屏幕侧将 AM 频率菜单改为频段列表，将列表中的操作提示删除，A 按键改为正向</code>。<br>
 <span class="lab">① 改名</span><span style="color:#25d0d8;font-weight:700">浮层标题「AM 频率菜单 · 17 段」→「AM 频段列表 · 17 段」★</span>；同为 4 汉字，190px 标签宽度不变。第 ⑦ 屏 tag、底栏菜单态文案、屏⑥ 手势表、WEB 说明、串口 <code>[AM]</code> 日志与选段通知全部同步；数据表、17 段数字、<code>ammenu</code> 命令与 NVS <code>triam/seg</code> 一个字节没动<br>
 <span class="lab">② 删提示</span><span style="color:#ff6b3d;font-weight:700">浮层 <code>y=158</code> 那行「A旋转选择 · A单击确认 · B取消」整行删除★</span>：不创建 <code>amMenuHint</code> 对象、不占 48KB LVGL 内存池，底部改留白。打开时那条带按键说明的通知、底栏菜单态的「A旋转·A单击确认·B取消」也一并去掉，底栏只留中性「AM 频段列表」。<b>非菜单态 AM 底栏仍是「A波段·长按列表·B音量」，未删</b>；菜单手势（A 旋转 / 单击 / 再长按或 B 取消）完全不变，只是屏上不再写出来<br>
 <span class="lab">③ A 正向</span><span style="color:#25d0d8;font-weight:700">§8.47 用一个 <code>DEF_ENC_REVERSE=1</code> 把 A / B 同时绑成反向，本轮拆成 <code>DEF_ENC_A_REVERSE=0</code>（正向）/ <code>DEF_ENC_B_REVERSE=1</code>（B 保持反向）★</span>。新增 <code>enc_default.h</code> 纯逻辑与 <code>cfgv3</code> 一次性迁移：老设备 NVS 里 <code>cfgv2</code> 已存在、<code>enca=true</code> 已落盘，<code>getBool(key, 默认)</code> 会盖掉新默认，所以本版首次运行强制把 A 写回正向并落盘；之后 <code>cfgv3</code> 存在就完全尊重你后续 <code>enca</code> 命令改的值，绝不反复覆盖<br>
 <span class="lab">现场确认</span><span style="color:#8fa3c0">串口 <code>[SET] §8.51 A 旋钮方向归位：正向（B 保持反向）· 已写 NVS cfgv3</code>；<code>defget</code> 分别回显 A/B 默认与当前；WEB <code>/api/status</code> 新增 <code>defEncAReverse / defEncBReverse</code>。★菜单内 A 旋转选择的手感会随全局方向一起变正★，这是「A 正向」的预期效果<br>
 <span class="lab">没动</span><span style="color:#8fa3c0">17 段范围（含 02 段 525-1605）、菜单三手势、FM 三手势、幅度 / 步进 / 标尺、§8.50 RDS 完整显示、§8.49 呼吸、§8.48 配色、电池采样、字库与 <code>lv_conf.h</code> 全部一字未改</span>
</div>
<div class="psdemo">
 <b>本轮改动：状态栏 WiFi 图标颜色跟随左上角模式徽章（README §8.52）</b><br>
 实机要求：<code>屏幕侧，将状态栏的WiFi标志颜色改成跟页面左上角的徽章颜色一致</code>。<br>
 <span class="lab">旧行为</span><span style="color:#8fa3c0">§8.48 起「已连接 = 固定青 #25D0D8，弱信号 = 橙」，而★左上角 chipBg 会随模式变★：FM 青 / AM 橙 / 网络紫。所以切到 AM / 网络页时，右边 WiFi 图标仍是青，和左边徽章对不上</span><br>
 <span class="lab">三屏对照</span><span style="color:#25d0d8;font-weight:700">屏① FM：徽章青 → 图标青</span>　<span style="color:#ffa500;font-weight:700">屏② AM：徽章橙 → 图标橙</span>　<span style="color:#a78bfa;font-weight:700">屏③ 网络：徽章紫 → 图标紫</span>　<span style="color:#8fa3c0">屏⑦ 未连接：灰 + 呼吸（§8.49 原样）</span><br>
 <span class="lab">单一来源</span><span style="color:#8fa3c0"><code>statusbar.h</code> 新增 <b><code>SB_BADGE_C_FM/AM/NET</code></b> 与 <code>sb_badge_color(mode)</code>；<code>ui.cpp</code> 的 <code>C_FM/C_AM/C_NET</code> 改成引用它们、<code>accent()</code> 改调 <code>sb_badge_color(app.mode)</code>，<code>sb_wifi_icon_color(connected, rssi, ac)</code> 连接时直接返回徽章色。<b>两处不可能再出现数字不一致</b></span><br>
 <span class="lab">弱信号</span><span style="color:#25d0d8;font-weight:700">★取消旧「-81 dBm 单独变橙」★</span><span style="color:#8fa3c0">：FM / 网络页下橙色反而与徽章不一致。弱信号仍由 <code>sb_wifi_color_name()</code> 给 <code>weak</code> 档，WEB 状态卡写「★信号偏弱★」、<code>/api/status</code> 回 <code>wifiSignal</code>，屏上 RSSI 数字本来就有；不再靠图标颜色区分</span><br>
 <span class="lab">切模式</span><span style="color:#8fa3c0"><code>ui_update()</code> 开头已算 <code>ac = accent()</code>，直接传给图标函数；<code>s_lastWifiCol</code> 差异更新在切 FM→AM→网络时各写一次 style，与 chipBg 同帧变色，其余 200ms 节拍零调用，不会闪</span><br>
 <span class="lab">没动</span><span style="color:#8fa3c0"><code>wifiIconLbl (202,4,18,16)</code>、RSSI 灰字、电池、时钟、§8.49 <code>opa</code> 呼吸与三态优先级、§8.51 频段列表、§8.50 RDS 完整 6 字、字库与 <code>lv_conf.h</code> 全部一字未改</span>
</div>
<div class="psdemo">
 <b>本轮改动：设置页「AM 波段」→「息屏时间」· WEB 后台增加息屏功能（README §8.53）</b><br>
 实机要求：<code>屏幕侧，设置页面 将AM波段 替换成 息屏时间，WEB后台增加息屏功能</code>。<br>
 <span class="lab">屏⑤ 改行</span><span style="color:#25d0d8;font-weight:700">设置页第 4 行「AM 波段 / 中波 MW」→★「息屏时间 / 常亮」★</span>；10 行总数、每行 18px 坐标、字体颜色全部不动。A / B 旋转循环 6 档：<code>0 常亮 / 15 秒 / 30 秒 / 1 分钟 / 2 分钟 / 5 分钟</code>，改完立即生效并写 NVS 键 <code>scrtim</code>。<b>AM 波段功能本身保留</b>：AM 页 A 单击循环短→中→长波、WEB <code>band</code> 命令、<code>app_cycle_am_band()</code> 都还在，只是设置页不再占这一行<br>
 <span class="lab">默认常亮</span><span style="color:#8fa3c0">★出厂默认 0 = 常亮★，老设备 NVS 无 <code>scrtim</code> 键也自动用 0 —— 升级后行为与旧版完全一致，不会「烧完屏幕莫名黑了」；想用息屏在屏上转一下或 WEB 点一下即可</span><br>
 <span class="lab">息屏动作</span><span style="color:#8fa3c0">只把背光 PWM 写 <code>display_set_brightness(0)</code>，LCD 内容仍在、唤醒零延迟，<b>不动 LVGL / 音频 / WiFi / 网络流</b>；唤醒恢复 <code>cfg.brightness</code>（默认 25%）。息屏态下 WEB 改亮度也不会偷偷点亮</span><br>
 <span class="lab">输入门</span><span style="color:#25d0d8;font-weight:700">息屏态下第一下按键 / 旋钮★只唤醒、不执行原本动作★</span><span style="color:#8fa3c0">（`encoders_poll()` 开头的 <code>enc_input_edge()</code> 整轮吞掉，并同步 AB / accum / down / longFired 防补发），不会误切台 / 误静音 / 误进设置页。按住期间持续算活动，长按 20 秒也不会被 15 秒档误息屏</span><br>
 <span class="lab">WEB 后台</span><span style="color:#8fa3c0">新增卡片：6 个档位按钮 + <code>立即息屏 / 立即唤醒 / 读回状态</code>；命令 <code>scrtim / screenoff / screenwake / scrget</code> 与屏上共用一份状态；状态卡「息屏时间 / 状态」每秒显示档位、亮屏/已息屏、剩余秒数。<code>/api/status</code> 新增 <code>screenOffSec / screenOffLabel / screenActive / screenState / screenIdleMs / screenRemainMs / screenBrightness</code> 七字段</span><br>
 <span class="lab">没动</span><span style="color:#8fa3c0">§8.52 徽章同色、§8.51 频段列表 / A 正向、§8.50 RDS 完整 6 字、§8.49 呼吸、§8.47 四项默认、电池采样、字库与 <code>lv_conf.h</code> 全部一字未改；主循环只多一行 <code>screen_sleep_loop()</code></span>
</div>
<div class="psdemo">
 <b>本轮改动：热点模式下状态栏 WiFi 标志三色呼吸（README §8.54）</b><br>
 实机要求：<code>屏幕侧 热点模式下 状态栏 WiFi标志 三色呼吸</code>。<br>
 <span class="lab">旧行为</span><span style="color:#8fa3c0">§8.49 起「未连 + 热点 AP」是★灰色图标★ + <code>opa 64↔255</code> 三角波；§8.52 让已连接图标跟随模式徽章色，但明确写了「未连接仍灰」。于是热点等配网时右边图标一直灰着，和整机三色体系不搭</span><br>
 <span class="lab">三色小样</span><span class="sbswatch" style="color:#25d0d8">≋</span> 第 1 次呼吸·青 <b>#25D0D8</b>　<span class="sbswatch" style="color:#ffa500">≋</span> 第 2 次·橙 <b>#FFA500</b>　<span class="sbswatch" style="color:#a78bfa">≋</span> 第 3 次·紫 <b>#A78BFA</b>　→　回到青。三色★直接复用 §8.52 的 <code>SB_BADGE_C_FM/AM/NET</code>★，零新增色值，chipBg / 已连接图标 / 热点呼吸图标共用同一组常量<br>
 <span class="lab">节奏</span><span style="color:#25d0d8;font-weight:700">★一次完整呼吸（2000ms）用一种颜色★</span><span style="color:#8fa3c0">，青→橙→紫→青 6 秒一轮。颜色边界正好落在 <code>opa</code> 谷值（三角波 t=0/2000），换色瞬间图标最暗，看不出跳色；每一色都完整经历 64→255→64</span><br>
 <span class="lab">三态不变</span><span style="color:#8fa3c0">① 已连 WiFi → 常亮，颜色仍跟随模式徽章（<b>不三色</b>）　② 未连 + <code>WIFI_AP</code> → ★三色呼吸★　③ 其余离线 → 灰常亮不闪。AP+STA 下 STA 连着按 ① 处理，不会一边连着一边闪</span><br>
 <span class="lab">统一决策</span><span style="color:#8fa3c0">新增 <code>sb_wifi_display_color(connected, mode, rssi, badgeColor, nowMs)</code>：屏上 <code>ui.cpp</code> 与 WEB <code>/api/status</code> 都调它，回显的 <code>wifiIconColor</code> 与屏上写的颜色永远同源。新增 <code>sb_wifi_ap_color_index / sb_wifi_ap_color / sb_wifi_ap_color_name</code> 三个纯函数，PC 可控时钟直接回归</span><br>
 <span class="lab">不闪的秘诀</span><span style="color:#8fa3c0">不加 LVGL 动画、不加定时器：<code>ui_update()</code> 200ms 节拍里用同一个 <code>millis()</code> 算颜色索引，<code>s_lastWifiCol</code> 差异更新★每 2s 只在换色那一拍写一次 style★；<code>s_lastWifiOpa</code> 仍独立按 200ms 写透明度，两个 static 缓存互不干扰</span><br>
 <span class="lab">WEB 回显</span><span style="color:#8fa3c0">状态卡「WiFi 图标动效」显示「热点模式 · ★三色呼吸★ · 当前 青（0/3）」，「WiFi 图标色 / 徽章」行同步显示当前三色；<code>/api/status</code> 新增 <code>wifiTriBreath / wifiApColorIndex / wifiApColorName</code>。现场 <code>wifimode ap</code> 观察、<code>wifimode radio</code> 退出</span><br>
 <span class="lab">离线预览</span><span style="color:#8fa3c0">第 ⑦ 屏图标改用 <code>@keyframes sbTriBreath</code>（6s，同时驱动 color 与 opacity）；静态截图按惯例定格首帧 = <b>青全亮</b>，真实三色轮播需在浏览器里看动画。旧 <code>@keyframes sbBreath</code> 与 <code>.wifibreath</code> 保留给 §8.49 历史三态小样</span><br>
 <span class="lab">没动</span><span style="color:#8fa3c0"><code>wifiIconLbl (202,4,18,16)</code>、RSSI 灰字、电池、时钟、chip、§8.49 <code>opa</code> 三角波与三态优先级、§8.53 息屏、§8.52 徽章同色、§8.51 频段列表 / A 正向、§8.50 RDS 完整 6 字、字库与 <code>lv_conf.h</code> 全部一字未改</span>
</div>
<div class="psdemo">
 <b>本轮改动：后台 WEB 精简为四个分页（README §8.55）</b><br>
 实机要求：<code>精简后台WEB页面，调整为 FM调频，AM调幅，网络电台，设置，四个分页</code>。<br>
 <span class="lab">四页小样</span><span style="display:inline-block;background:#25d0d8;color:#08131e;border-radius:8px;padding:2px 12px;font-weight:700">FM 调频</span>　<span style="display:inline-block;background:#16233a;border:1px solid #2a3a55;color:#ffa500;border-radius:8px;padding:2px 12px;font-weight:700">AM 调幅</span>　<span style="display:inline-block;background:#16233a;border:1px solid #2a3a55;color:#a78bfa;border-radius:8px;padding:2px 12px;font-weight:700">网络电台</span>　<span style="display:inline-block;background:#16233a;border:1px solid #2a3a55;color:#e6edf7;border-radius:8px;padding:2px 12px;font-weight:700">设置</span><br>
 <span class="lab">旧版问题</span><span style="color:#8fa3c0">25 张卡片全塞在一页两列里，滚轮拉不到底：FM 预置台、AM 波段、网络 CSV、息屏电池、历轮 §8.48~§8.54 版本说明混在一起。找一个功能要翻很久，手机上也挤成一团</span><br>
 <span class="lab">分页归类</span><span style="color:#25d0d8;font-weight:700">FM 调频</span><span style="color:#8fa3c0">：搜台 / 预置台、RDS 占位、FM 步进与频率、TEF 出声链路　|　</span><span style="color:#ffa500;font-weight:700">AM 调幅</span><span style="color:#8fa3c0">：波段快切、17 段频段列表、AM 步进、A 旋钮方向　|　</span><span style="color:#a78bfa;font-weight:700">网络电台</span><span style="color:#8fa3c0">：节目列表 / CSV、缓冲码率、StreamTitle、断流稳定性　|　</span><b>设置</b><span style="color:#8fa3c0">：无声排查、WiFi 配网、息屏、电池、旋钮、音量曲线、稳定性诊断、命令速查</span><br>
 <span class="lab">常驻不藏</span><span style="color:#8fa3c0">「当前状态」改成 <b>2 列紧凑网格</b>（模式 / 频率 / 信号 / 音量 / 电池 / WiFi / 图标色 / 息屏…每秒照常刷新），「快捷控制」放上下台 / 播放停止 / 静音 / 切模式 / 音量 / 频率，「最近命令返回」独立一行 —— 四页都能看见，不会因为切页丢状态</span><br>
 <span class="lab">两层精简</span><span style="color:#8fa3c0">① 按主题分页，一次只看 3~13 张卡；② 12 段超长「判读 / 根因」和 §8.48/8.49/8.52/8.54 四张纯说明卡收进 <code>&lt;details&gt;</code> 默认折叠，<b>文字一字不删</b>，需要时点开即可</span><br>
 <span class="lab">交互</span><span style="color:#8fa3c0">点 tab 用 <code>localStorage</code> 记住上次分页；首次打开按 <code>/api/status</code> 的 <code>mode</code> 自动落在对应页；常驻「切到 FM / AM / 网络电台」按钮发 <code>mode</code> 命令并同步跳页；「三模式无声排查」一键跳到设置页音频急救卡</span><br>
 <span class="lab">零破坏</span><span style="color:#25d0d8;font-weight:700">所有 81 个 DOM id 唯一且全部保留、所有 <code>cmd()</code> 按钮与 <code>/api/*</code> 接口原样</span><span style="color:#8fa3c0">；隐藏页里的元素照样被每秒 <code>status()</code> 赋值，不会报 null。固件 <code>web_page.h</code> 之外一行没改，字库零缺字</span><br>
 <span class="lab">离线预览</span><span style="color:#8fa3c0">WEB 后台截图默认定格在 FM 调频页；另附「四页全览」截图，把四个分页同时展开并加页标题，方便逐页核对卡片没有漏（★§8.56 起改为用户模板的 7 页，见下方说明块★）</span>
</div>
<div class="psdemo">
 <b>本轮改动：后台 WEB 改用用户模板 · 七页全部对应屏幕侧功能（README §8.56）</b><br>
 实机要求：<code>WEB后台用这个模板，对应屏幕侧功能</code>（用户附 <code>WEB控制台_离线演示.html</code>）。<br>
 <span class="lab">模板沿用</span><span style="color:#25d0d8;font-weight:700">header + nav(7 页) + section/card + 表格可编辑 + 拖拽 .csv + toast 提示</span><span style="color:#8fa3c0">，配色换成工程青 <code>#25d0d8</code>；header 里加一条★常驻状态行★，切页也不丢每秒刷新</span><br>
 <span class="lab">七页对应</span><span style="color:#8fa3c0"><b>状态</b>→三模式主屏与状态栏 · <b>记忆频率</b>→屏上 FM 预置台（§8.33） · <b>网络电台</b>→网络电台页 · <b>设置</b>→屏上设置页 · <b>WiFi 配网</b>→状态栏 WiFi 与热点三色呼吸（§8.54） · <b>定时</b>→息屏时间（§8.53） · <b>关于</b>→手势 / 链路 / API</span><br>
 <span class="lab">★不接假接口★</span><span style="color:#ff6b3d;font-weight:700">演示模板里的 state / set / presets.csv / stations.csv / stations/upload / timer / reboot / 屏幕旋转 / 定时休眠 / 定时广播 在本工程都不存在</span><span style="color:#8fa3c0">，一律换成真实路由：<code>/api/status</code> + <code>/api/cmd</code> + <code>/api/fm/*</code> + <code>/api/stations/*</code> + <code>/api/settings</code> + <code>/api/wifi/*</code> + <code>/api/audio</code> + <code>/api/tefdiag</code></span><br>
 <span class="lab">真实组合</span><span style="color:#8fa3c0">模板「覆盖导入」= 先 <code>POST /api/stations/clear</code> 再 <code>POST /api/stations/import</code>（两步都是真接口）；FM CSV 格式改成 <code>freq,name</code>（MHz，兼容 kHz 整数），不再用演示模板的 <code>name,band,freq_khz</code> 三列；频率设置、步进、旋钮方向、电池校准、音量曲线、FM 衰减全部走 <code>/api/cmd</code> 真实命令</span><br>
 <span class="lab">定时页如实</span><span style="color:#8fa3c0">屏上当前只有「息屏时间」6 档（0/15/30/60/120/300 秒），所以定时页只摆 <code>scrtim / screenoff / screenwake / scrget</code>；<b>定时休眠 / 定时广播没有对应屏上功能，不摆假控件、不接假接口</b>，页内明写原因</span><br>
 <span class="lab">屏上功能不丢</span><span style="color:#8fa3c0">§8.45 音频急救、§8.46 电池、§8.47 出厂默认、§8.48 彩色图标、§8.49 呼吸、§8.50 RDS、§8.51 频段列表 / A 正向、§8.52 徽章同色、§8.53 息屏、§8.54 三色呼吸、§8.31/8.42 稳定性诊断全部还在，只是挪到对应分页</span><br>
 <span class="lab">离线预览</span><span style="color:#8fa3c0">MOCK 重写：按真实路由精确分派，补 <code>text()/blob()</code> 让导出 CSV、载入清单、拖拽导入都有演示数据；另附「★七页全览★」截图，7 个 section 同时展开并加页标题</span>
</div>
<div class="psdemo">
 <b>本轮改动：出厂默认网络电台清单 = 用户导入的 48 台（README §8.57）</b><br>
 实机要求：<code>将导入设置为默认网络电台列表</code>（用户附 <code>RadioS3_stations.csv</code>，与串口日志「节目表 48 台 · 3317/30720 字节」完全一致）。<br>
 <span class="lab">旧 → 新</span><span style="color:#ff6b3d;font-weight:700">旧 <code>DEFAULT_CSV</code> = 8 台 SomaFM 示例</span><span style="color:#8fa3c0"> → </span><span style="color:#25d0d8;font-weight:700">新 = 48 台用户清单 / 3317 字节</span><span style="color:#8fa3c0">（37 条 HLS .m3u8 + 11 条 MP3 直链、34 条 https、带 query 的 149B 长 URL、IP:端口直链，全部原样）</span><br>
 <span class="lab">输入清洗</span><span style="color:#8fa3c0">用户文件本就是 <code>名称,URL</code> 两列表，表头归一成固件标准 <code>name,url</code>、CRLF、UTF-8 无 BOM；一行不删、一台不增、不按 URL 去重。随附 <code>RadioS3_stations.csv</code> 可直接拿去 WEB 导入，与 <code>/api/stations/export</code> ★逐字节一致★</span><br>
 <span class="lab">★三条语义★</span><span style="color:#25d0d8;font-weight:700">① 只在「文件系统与旧 NVS 都无记录」的首次开机载入，且不写盘　② 已导入过列表的设备读文件优先，升级不被覆盖　③ 一键清除后重启仍是 0 台，不会又冒出默认 48 台</span><span style="color:#8fa3c0">；损坏文件安全回退时回退到的是新 48 台清单</span><br>
 <span class="lab">离线预览</span><span style="color:#8fa3c0">MOCK 的 <code>STATIONS</code> 由 8 台 SomaFM 换成真实 48 台，<code>STINFO / STRESULT / /api/audio</code> 台数与字节同步成 <b>48 / 3317</b>；WEB 后台「网络电台」页表格 48 行、<code>scount</code> 显示 48 台</span><br>
 <span class="lab">WEB 模板</span><span style="color:#8fa3c0">「下载模板」示例换成本清单前 2 台（古典音乐 / CNR中国之声），页内写明出厂默认；不再用 <code>stream.example.org</code> 假地址</span><br>
 <span class="lab">字库零改动</span><span style="color:#8fa3c0">48 个台名共 <b>101 个汉字</b>，全部已在 4010 字形的 MiSans 字库内，逐字核对零缺字；<code>DEFAULT_CSV</code> 进 .rodata 约 +3.2 KB Flash，对 4bpp 瘦身版约 93% 无实质影响</span><br>
 <span class="lab">实机提醒</span><span style="color:#8fa3c0">HLS .m3u8 通常不发 ICY/ID3 元数据，StreamTitle 停在占位是流特性不是 bug（<code>icytest</code> 可判别）；经典音乐广播那条 <code>wsSession</code> 像时效 token，过期后在 WEB 直接改 URL 即可</span><br>
 <span class="lab">验证</span><span style="color:#8fa3c0"><code>test_stations</code> 54 项全过（新增 9 项）、17 套回归共 932 项、字库 96 项、20 个编译单元语法全过；干净沙盒升级模拟全过</span>
</div>
<div class="psdemo">
 <b>本轮改动：热点模式只发射热点 AP 模式进入配网状态（README §8.58）</b><br>
 实机要求：<code>热点模式只发射热点AP模式进入配网状态</code>。<br>
 <span class="lab">旧 → 新</span><span style="color:#ff6b3d;font-weight:700">旧 <code>WIFI_AP_STA</code> 双模 + STA-first 同信道跟随</span><span style="color:#8fa3c0"> → </span><span style="color:#25d0d8;font-weight:700">新 <code>WIFI_MODE_AP</code> 纯 AP 独占</span><span style="color:#8fa3c0">：STA 接口完全关闭、零 <code>WiFi.begin()</code>、不自动重连、不对时、固定 <code>AP_CHANNEL=1</code></span><br>
 <span class="lab">★四个旧现象★</span><span style="color:#8fa3c0">AP 与 STA 抢射频导致配网手机掉线 / 热点态图标因 STA 连上而常亮 / IP 行混入外部地址 / 配网时掉线重连计数还在涨 —— 根因都是「配网状态下还在连别的 WiFi」</span><br>
 <span class="lab">屏上反馈</span><span style="color:#8fa3c0">设置页 WiFi 模式行显示 <b>热点·纯AP</b>；状态栏 WiFi 图标<b>恒三色呼吸</b>（<code>connected</code> 恒 false）；网络电台页 IP 恒 <code>192.168.4.1</code>；电池 / 时钟 / RSSI 灰字坐标一字未动</span><br>
 <span class="lab">保存语义</span><span style="color:#25d0d8;font-weight:700">纯 AP 配网态保存只写 NVS、零 begin()，不踢掉正在配网的手机★</span><span style="color:#8fa3c0">；连接策略选「保持 / 收音」才关热点、启 STA、用新凭据连接（页面会随热点关闭而断开）；选「热点」继续留在配网态。WEB <code>/api/wifi/save</code> 回显 <code>apOnly / ifMode / note</code></span><br>
 <span class="lab">扫描窗口</span><span style="color:#8fa3c0">「搜索附近信号」临时切 <code>WIFI_MODE_APSTA</code> 开 STA <b>接收口</b>（不 begin / 不连接 / 不发射），扫完立刻恢复 <code>WIFI_MODE_AP</code>；这是整机唯一短暂 APSTA 时刻，稳态始终只发射热点</span><br>
 <span class="lab">★真实的坑★</span><span style="color:#ff6b3d;font-weight:700">不能写 <code>WiFi.mode(WIFI_AP)</code></span><span style="color:#8fa3c0"> —— 那是 config.h 的 WifiMode <b>策略枚举</b>；一律用 ESP-IDF 的 <code>WIFI_MODE_AP</code> 枚举值，头里也故意不补同名宏以免污染后续 include</span><br>
 <span class="lab">没动</span><span style="color:#8fa3c0"><code>statusbar.h</code> 函数逻辑（97 项断言照旧）、三份字库 / <code>lv_conf.h</code> / 分区表、屏上布局坐标、§8.31 的 STA 稳定性规则（在「保持/收音」策略下原样保留）、§8.57 默认 48 台清单</span><br>
 <span class="lab">离线预览</span><span style="color:#8fa3c0">WEB 后台 MOCK 按★纯 AP 配网态★取样：<code>wifiApOnly=true / wifiIfMode="纯AP" / wifiConnected=false / ip=192.168.4.1 / wifiTriBreath=true</code>，p4 配网页与状态卡直接可核对；屏上第⑤屏设置页行值改为「热点·纯AP」</span><br>
 <span class="lab">验证</span><span style="color:#8fa3c0"><code>test_ap</code> 65 项 / <code>test_wifi_stability</code> 98 项全过，含「纯 AP 下 60s 零 begin / 零重连 / 零掉线 / 不对时」「进纯 AP 必须停 STA」「扫描后恢复纯 AP」「切回保持才 begin 新凭据」；17 套回归、20 个编译单元语法、字库零缺字全过</span>
</div>
<div class="psdemo">
 <b>本轮改动：WEB 后台增加浏览器流媒体播放（README §8.59）</b><br>
 实机要求：<code>web后台增加播放流媒体功能，也能在手机和电脑上播放网络电台的内容</code>。<br>
 <span class="lab">★两条独立链路★</span><span style="color:#25d0d8;font-weight:700">「▶ 设备」= <code>/api/cmd?cmd=play</code> → ESP32-audioI2S → I2S → CS4345 → 设备喇叭（原有）</span><span style="color:#8fa3c0"> ／ </span><span style="color:#25d0d8;font-weight:700">「▶ 浏览器」= HTML5 <code>&lt;audio&gt;</code> 直接连清单里的真实流 URL → 手机 / 电脑自己的扬声器 / 耳机（本轮新增）</span><span style="color:#8fa3c0">。两者可同时开，只想听一处就停掉另一条</span><br>
 <span class="lab">播放器</span><span style="color:#8fa3c0">p2 页新增 <code>&lt;audio controls playsinline&gt;</code> + 当前台名 / URL / 流类型 / 状态条 + 播放·上一台·下一台·停止·同步到设备 + ★浏览器音量滑块（明确不改设备音量）★；蓝色行 = 浏览器台、紫色行 = 设备台，header 常驻条每秒回显「♫ 浏览器 xxx」</span><br>
 <span class="lab">HLS 分流</span><span style="color:#8fa3c0"><b>MP3 / ICY / 直链 11 条</b> → 原生 <code>&lt;audio&gt;</code>；<b>HLS .m3u8 37 条</b> → iOS / macOS Safari 用 <code>canPlayType('application/vnd.apple.mpegurl')</code> 原生播，桌面 Chrome / Edge / Firefox 自动加载 <code>hls.js@1.5.20</code>（CDN）走 MSE；带 <code>?wsSession=…</code> 的长 URL 也能正确判成 HLS</span><br>
 <span class="lab">★零新增固件路由★</span><span style="color:#25d0d8;font-weight:700">URL 全部来自现有 <code>/api/stations</code> 真实返回的 <code>url</code> 字段，浏览器自己连上游流</span><span style="color:#8fa3c0">，不经过 ESP32、不占 MCU / PSRAM / I2S、不影响每秒状态刷新。<code>web.cpp</code> 的 <code>server.on</code> 仍是 25 个（§8.58 基线），★没有新增任何「流转发 / 代理」端点★</span><br>
 <span class="lab">为什么不做代理</span><span style="color:#8fa3c0">Arduino <code>WebServer</code> 同步阻塞，长流转发会把 LVGL / 编码器 / 状态刷新全部卡死；且 §8.58 纯 AP 配网态设备本身没外网，代理也拉不到流。浏览器直连是唯一不增加 MCU 负担、音质无损、手机 / 电脑通用的方案</span><br>
 <span class="lab">如实边界</span><span style="color:#8fa3c0">① <code>&lt;audio&gt;</code> 媒体元素默认 no-cors 可跨域播，但 <b>hls.js 走 XHR / fetch 拉 .m3u8 与分片会受 CORS 限制</b>，上游未开放跨域的桌面 HLS 不保证可播；② 纯 AP 配网态无外网，请切「保持」后从 <code>http://sziradio-s3.local/</code> 打开；③ ICY 非标准响应 / 证书 / token 过期会失败；④ HLS 不发 ICY / ID3，播放器显示台名而非曲目名。★任何失败都明确提示改点「▶ 设备」用喇叭听，不假装成功★</span><br>
 <span class="lab">屏上零改动</span><span style="color:#8fa3c0">本轮只改 <code>web_page.h</code> 一个文件即可生效；三份字库 / <code>lv_conf.h</code> / 分区表 / 屏上布局坐标 / 全部 <code>.cpp</code> 逻辑一行未动，§8.58 纯 AP 配网与 §8.57 默认 48 台清单原样</span><br>
 <span class="lab">离线预览</span><span style="color:#8fa3c0">WEB 后台 p2 页播放器卡片与 48 行表格的「▶ 设备 / ▶ 浏览器」双按钮可直接核对；离线预览里点「▶ 浏览器」会由<b>浏览器自己</b>连上游真实流（不经过设备、此处未替你发声），无声 / 失败属网络与上游 CORS 环境</span><br>
 <span class="lab">验证</span><span style="color:#8fa3c0">新增 <code>test_web_stream.js</code>（Node.js <b>36 项真实执行</b>：纯函数分流 37 HLS / 11 直链、播放方式矩阵、零假接口、边界文案）；17 套 C++ 回归共 <b>996 项</b>、字库 <b>115 项</b>、20 个编译单元语法全过</span>
</div>
</div>
<script>
/* 离线预览等价模拟 LVGL：只有内容宽度真的超过容器才挂滚动动画 */
document.addEventListener('DOMContentLoaded',function(){
 document.querySelectorAll('.marquee').forEach(function(box){
  var circ=box.classList.contains('circ');
  var sp=circ ? box.querySelector('.mqrow > span') : box.querySelector('span');
  if(!sp)return;
  var textW=sp.scrollWidth;
  var shift=Math.max(0, textW - box.clientWidth);
  if(shift > 0){
    /* 往返滚「超出部分」即可；CIRCULAR 要滚过一整份文本 + 24px 间隔，
       第二份才正好接上，形成无缝左滚。 */
    box.style.setProperty('--mq-shift', (circ ? textW + 24 : shift)+'px');
    box.classList.add('scroll');
  } else { box.classList.remove('scroll'); sp.style.transform='none'; }
 });
});
</script>
</body></html>"""

# 排版微调：让第 6 屏手势表、第 4 屏节目列表完整落在 320×240 内
SCREENS_HTML = (SCREENS_HTML
    .replace("top:130px;width:304px;border-collapse:collapse;font-size:10px",
             "top:64px;width:304px;border-collapse:collapse;font-size:9px")
    .replace("padding:3px 4px;color:#8fa3c0}td:last-child",
             "padding:1px 4px;color:#8fa3c0}td:last-child")
    .replace("top:124px", "top:120px")
    .replace('style="height:17px"', 'style="height:15px"'))
(OUT / "TriRadio-S3_UI预览.html").write_text(SCREENS_HTML, encoding="utf-8")

# ---------------------------------------------------------------- WEB 后台预览（真实页面 + mock）
src = (ROOT / "web_page.h").read_text(encoding="utf-8")
m = re.search(r'R"HTML\((.*?)\)HTML";', src, re.S)
if not m:
    raise SystemExit("web_page.h 中未找到 R\"HTML(...)HTML\"; 页面")
page = m.group(1)

MOCK = r"""<script>
/* 预览专用：拦截 fetch，返回与 /api/status 同结构的静态数据（真实设备不需要这段） */
var STATUS={fw:"V12",mode:"FM 调频",freqKhz:101100,freq:"101.10",station:"中央 音乐之声",
 band:"中波 MW",step:100,signal:58,stereo:true,volume:10,volumeMax:100,volumeText:"10%",muted:false,rds:"城市之声 · 音乐广播",
 volumeTargetDb:-10,netVolumeSteps:32,fmAttenDb:0,
 netIndex:0,netPlaying:true,netTitle:"Night Flight — 轻音乐精选",netBuffer:78,
 netBitrate:128000,netSampleRate:44100,netCodec:"AAC",netElapsed:204,
 wifiMode:"热点",wifiOn:true,wifiConnected:false,rssi:0,ip:"192.168.4.1",clock:"21:08",
 wifiApOnly:true,wifiApActive:true,wifiIfMode:"纯AP",wifiApChannel:1,
 wifiMotion:"breath",wifiIconOpa:255,
 wifiIconColor:"#25D0D8",badgeColor:"FM 调频",wifiSignal:"off",
 wifiTriBreath:true,wifiApColorIndex:0,wifiApColorName:"cyan",
 screenOffSec:0,screenOffLabel:"常亮",screenActive:false,screenState:"awake",
 screenIdleMs:12000,screenRemainMs:0,screenBrightness:25,
 brightness:25,volumeDb:-10,volumeTargetDb:-10,netVolumeSteps:32,volumeGain:32,
 defBrightness:25,defVolume:10,defEncReverse:true,encAReverse:true,encBReverse:true,
 workLevel:0,
 volCurve:1,volCurveName:"听感",fmAttenDb:0,wifiLowNoise:true,wifiTxLevel:2,wifiTxName:"13dBm",
 wifiDrops:0,wifiReconnects:0,wifiLastDropStatus:-1,wifiLastDropAgeMs:0,
 wifiUpMs:0,wifiBackoffMs:0,wifiFailStreak:0,wifiScanThrottles:4,wifiApDeferred:0,
 quietLog:true,webEnabled:true,tefPresent:true,
 audioVerdict:"软件侧正常（若仍无声，查 GPIO45 MUTE 极性 / 功放供电）",
 audioGpio45:1,audioMuteInvert:false,audioTefActive:true,audioTefSoftMute:false,
 audioNetOutputMute:false,audioGain:75,
 batPct:76,batVolt:"3.98",batRaw:2470,batValid:true,batLevel:"3/4",
 batDiv:"2.00",batCal:"1.000",batGpio:3,
 fmPresetCount:5,fmPresetIndex:0,fmPresetName:"中央 音乐之声",fmPresetFreqKhz:101100,
 fmScanActive:false,fmScanPct:0,fmScanFound:0,fmScanFreqKhz:75000,fmScanThreshold:28,
 fmCsvBytes:112,fmSaved:true,fmVerified:true,fmStorage:"NVS(trifm)",
 icyRx:12,icyTitles:3,icyEvent:"streamtitle",icyRaw:"StreamTitle='Night Flight — 轻音乐精选';StreamUrl='';",
 icySource:"icy",icyPriority:3,icyAgeMs:1420,
 netState:"wifi-pause",netLastReason:"等待 WiFi（纯 AP 配网态无外网）",netConnects:3,netAutoRetries:2,
 netStalls:2,netEof:1,netInfoErrors:0,netWifiPauses:1,netWifiResumes:1,
 netPlayMs:0,netFailStreak:0,netBackoffMs:0,
 netWantPlay:true,netRecovering:false,netAutoRec:true};
var STATIONS=[
 {i:1,name:"古典音乐",url:"http://icecast.omroep.nl/radio4-bb-mp3"},
 {i:2,name:"CNR中国之声",url:"http://ngcdn001.cnr.cn/live/zgzs/index.m3u8"},
 {i:3,name:"CNR世界华声",url:"http://sk.cri.cn/hxfh.m3u8"},
 {i:4,name:"CNR经济之声",url:"http://ngcdn002.cnr.cn/live/jjzs/index.m3u8"},
 {i:5,name:"CNR音乐之声",url:"https://ngcdn001.cnr.cn/live/yyzs/index.m3u8"},
 {i:6,name:"CNR香港之声",url:"http://ngcdn002.cnr.cn/live/xgzs/index.m3u8"},
 {i:7,name:"经典音乐广播",url:"http://satellitepull.cnr.cn/live/wxdszs/playlist.m3u8?wsSession=d8a4b41c6557ba30cfeebcdb-174709298057895&wsIPSercert=29f90b67755e3a4646651f7aa8eb5fd6"},
 {i:8,name:"新闻听天下",url:"http://lhttp.qingting.fm/live/20500169/64k.mp3"},
 {i:9,name:"央视1综合伴音",url:"https://piccpndali.v.myalicdn.com/audio/cctv1_2.m3u8"},
 {i:10,name:"央视2财经伴音",url:"https://piccpndali.v.myalicdn.com/audio/cctv2_2.m3u8"},
 {i:11,name:"央视3综艺伴音",url:"https://piccpndali.v.myalicdn.com/audio/cctv3_2.m3u8"},
 {i:12,name:"央视4中文国际伴音",url:"https://piccpndali.v.myalicdn.com/audio/cctv4_2.m3u8"},
 {i:13,name:"央视5体育伴音",url:"https://piccpndali.v.myalicdn.com/audio/cctv5_2.m3u8"},
 {i:14,name:"央视6电影伴音",url:"https://piccpndali.v.myalicdn.com/audio/cctv6_2.m3u8"},
 {i:15,name:"央视7国防军事伴音",url:"https://piccpndali.v.myalicdn.com/audio/cctv7_2.m3u8"},
 {i:16,name:"央视8电视剧伴音",url:"https://piccpndali.v.myalicdn.com/audio/cctv8_2.m3u8"},
 {i:17,name:"央视9记录伴音",url:"https://piccpndali.v.myalicdn.com/audio/cctv9_2.m3u8"},
 {i:18,name:"央视10科教伴音",url:"https://piccpndali.v.myalicdn.com/audio/cctv10_2.m3u8"},
 {i:19,name:"央视11戏曲伴音",url:"https://piccpndali.v.myalicdn.com/audio/cctv11_2.m3u8"},
 {i:20,name:"央视12社会与法伴音",url:"https://piccpndali.v.myalicdn.com/audio/cctv12_2.m3u8"},
 {i:21,name:"央视13新闻伴音",url:"https://piccpndali.v.myalicdn.com/audio/cctv13_2.m3u8"},
 {i:22,name:"央视14台伴音",url:"https://piccpndali.v.myalicdn.com/audio/cctv14_2.m3u8"},
 {i:23,name:"央视15台伴音",url:"https://piccpndali.v.myalicdn.com/audio/cctv15_2.m3u8"},
 {i:24,name:"北京卫视",url:"https://piccpndali.v.myalicdn.com/audio/btv1_2.m3u8"},
 {i:25,name:"重庆卫视",url:"https://piccpndali.v.myalicdn.com/audio/chongqing_2.m3u8"},
 {i:26,name:"东方卫视",url:"https://piccpndali.v.myalicdn.com/audio/dongfang_2.m3u8"},
 {i:27,name:"东南卫视",url:"https://piccpndali.v.myalicdn.com/audio/dongnan_2.m3u8"},
 {i:28,name:"甘肃卫视",url:"https://piccpndali.v.myalicdn.com/audio/gansu_2.m3u8"},
 {i:29,name:"广西卫视",url:"https://piccpndali.v.myalicdn.com/audio/guangxi_2.m3u8"},
 {i:30,name:"贵州卫视",url:"https://piccpndali.v.myalicdn.com/audio/guizhou_2.m3u8"},
 {i:31,name:"黑龙江卫视",url:"https://piccpndali.v.myalicdn.com/audio/heilongjiang_2.m3u8"},
 {i:32,name:"河南卫视",url:"https://piccpndali.v.myalicdn.com/audio/henan_2.m3u8"},
 {i:33,name:"湖北卫视",url:"https://piccpndali.v.myalicdn.com/audio/hubei_2.m3u8"},
 {i:34,name:"江西卫视",url:"https://piccpndali.v.myalicdn.com/audio/jiangxi_2.m3u8"},
 {i:35,name:"辽宁卫视",url:"https://piccpndali.v.myalicdn.com/audio/liaoning_2.m3u8"},
 {i:36,name:"内蒙古卫视",url:"https://piccpndali.v.myalicdn.com/audio/neimenggu_2.m3u8"},
 {i:37,name:"宁夏卫视",url:"https://piccpndali.v.myalicdn.com/audio/ningxia_2.m3u8"},
 {i:38,name:"青海卫视",url:"https://piccpndali.v.myalicdn.com/audio/qinghai_2.m3u8"},
 {i:39,name:"山西卫视",url:"https://piccpndali.v.myalicdn.com/audio/shan1xi_2.m3u8"},
 {i:40,name:"大猫1台怀旧音乐",url:"http://183.220.53.251:7999/01"},
 {i:41,name:"大猫2台榜单音乐",url:"http://183.220.53.251:7999/02"},
 {i:42,name:"大猫3台轻音乐",url:"http://183.220.53.251:7999/03"},
 {i:43,name:"大猫4台随便听",url:"http://183.220.53.251:7999/04"},
 {i:44,name:"大猫5台点歌台",url:"http://183.220.53.251:7999/05"},
 {i:45,name:"大猫00厂播台",url:"http://183.220.53.251:7999/00"},
 {i:46,name:"似曾相识",url:"http://8.137.93.238:8003/live.mp3"},
 {i:47,name:"星空电台",url:"https://lhttp-hw.qtfm.cn/live/5022379/64k.mp3"},
 {i:48,name:"耳朵的旅行",url:"https://fm.guang.info/listen/ezradio/radio.mp3"}];
var SCAN=[{ssid:"Home-WiFi-2.4G",rssi:-42,enc:false},{ssid:"Home-WiFi-5G",rssi:-55,enc:true},
 {ssid:"CMCC-2.4G",rssi:-68,enc:false},{ssid:"Studio_AP",rssi:-74,enc:true}];
var TEFDIAG={addr:"0x64",present:true,initOk:true,opStatus:0,device:"0x0000",
 hw:"0x0000",sw:"0x0000",bootOpStatus:0,postOpStatus:3,
 postDevice:"0x080F",postHw:"0x0102",postSw:"0x0209",active:true,
 level:580,levelDbuV:58,patchBytes:2676,lutBytes:34,
 freqKhz:100700,softMute:false,volume:10,volumeMax:100,volumeDb:-10,volumeTargetDb:-10,fmAttenDb:0,
 wifiLowNoise:true,wifiTxLevel:2,quietLog:true,
 initOkNote:"initOk = 写表全ACK 或 芯片已Active；tefreinit 在 Active 时跳过补丁下载，不再误报 false",
 simulate:false,refClockHz:9216000};
/* ★§8.45 /api/audio：三模式全静音诊断（离线演示取正常快照）★ */
var AUDIO={verdict:"软件侧正常（GPIO45=LOW 工作；若仍无声查功放供电）",
 warn:"软件侧未发现异常（GPIO45 已确认 LOW=工作）：三模式仍无声 → 查功放供电 / 3.3V 瞬态压降 / 扬声器接线；换板极性不同才用 muteinv 翻转。",
 suspicious:false,muted:false,volume:10,curve:1,gain:32,muteInvert:false,gpio45:0,
 tefPresent:true,tefInitOk:true,tefActive:true,tefSoftMute:false,
 netWantPlay:true,netUserMuted:false,netPrerollMute:false,netOutputMuted:false,
 stationCount:48,mode:"FM 调频",tefDb:-2,i2sSteps:75,
 fix:{clearMute:false,restoreVolume:false,targetVolume:10,forceUnmuteNet:true,
      tefSoftMuteValue:false,retune:true,reconnectNet:false,fixGpio45:false,workLevel:0}};
var STINFO={count:48,bytes:3317,maxBytes:30720,saved:true,verified:true,
 storage:"LittleFS",path:"/triradio-stations.csv"};
var STRESULT={ok:true,report:"预览演示：导入成功 · 48 台 · 文件 3317/30720 字节 · 已存 LittleFS · 回读校验通过 · 重启保留",
 count:48,bytes:3317,maxBytes:30720,saved:true,verified:true,
 storage:"LittleFS",path:"/triradio-stations.csv",received:3317,status:STATUS};
var FMPRESETS=[
 {i:1,freqKhz:90100,freq:"90.10",name:"中央 音乐之声"},
 {i:2,freqKhz:94500,freq:"94.50",name:"城市之声·音乐"},
 {i:3,freqKhz:98700,freq:"98.70",name:"交通广播"},
 {i:4,freqKhz:101100,freq:"101.10",name:"音乐之声 · 经典"},
 {i:5,freqKhz:105800,freq:"105.80",name:"轻音乐·爵士"}];
var FMINFO={count:5,bytes:112,maxBytes:4096,saved:true,verified:true,
 storage:"NVS(trifm)",scanActive:false,scanPct:0,scanFound:0,scanThreshold:28};
var FMRESULT={ok:true,report:"预览演示：自动保存完成 · 已清空上次 3 台记忆 · 本次记录 5 台 · 列表共 5 台 · 重启保留",
 count:5,bytes:112,maxBytes:4096,saved:true,verified:true,storage:"NVS(trifm)",received:112,status:STATUS};
var SETTINGS={brightness:25,fmStep:100,amStep:[9,9,9],encAReverse:false,encBReverse:true,
 wifiMode:"热点",tz:8,webEnabled:true};
var FM_CSV="freq,name\r\n90.10,中央 音乐之声\r\n94.50,城市之声·音乐\r\n98.70,交通广播\r\n101.10,音乐之声 · 经典\r\n105.80,轻音乐·爵士\r\n";
var STATIONS_CSV="name,url\r\n"+STATIONS.map(function(t){return '"'+t.name.replace(/"/g,'""')+'",'+t.url}).join("\r\n")+"\r\n";
/* ★§8.56：新后台全部走真实 /api/*，mock 按路由精确分派，
   并补上 text()/blob() —— 模板的导出 CSV、拖拽导入都要读响应体。 */
function R(d){
 var txt=typeof d==='string'?d:JSON.stringify(d);
 return {ok:true,status:200,
  json:function(){return Promise.resolve(typeof d==='string'?JSON.parse(d):d)},
  text:function(){return Promise.resolve(txt)},
  blob:function(){return Promise.resolve(new Blob([txt],{type:'text/plain'}))}};
}
window.fetch=function(u){
 u=String(u||'');var d=STATUS;
 if(u.indexOf("/api/status")>=0)d=STATUS;
 else if(u.indexOf("/api/settings")>=0)d=SETTINGS;
 else if(u.indexOf("/api/fm/export")>=0)d=FM_CSV;
 else if(u.indexOf("/api/fm/presets")>=0)d=FMPRESETS;
 else if(u.indexOf("/api/fm/info")>=0)d=FMINFO;
 else if(u.indexOf("/api/fm/")>=0)d=FMRESULT;       /* import/rename/setfreq/add/remove/clear/scan */
 else if(u.indexOf("/api/stations/export")>=0)d=STATIONS_CSV;
 else if(u.indexOf("/api/stations/info")>=0)d=STINFO;
 else if(u.indexOf("/api/stations/")>=0)d=STRESULT; /* import/add/remove/clear */
 else if(u.indexOf("/api/stations")>=0)d=STATIONS;
 else if(u.indexOf("/api/wifi/scan")>=0)d=SCAN;
 else if(u.indexOf("/api/wifi/save")>=0)d={ok:true,apOnly:true,ifMode:"纯AP",
   note:"离线预览：纯 AP 配网态保存只写 NVS（STA 关闭）；切到「保持/收音」后才连接"};
 /* ★§8.59：浏览器播放不经过 ESP32，没有任何新的 /api 路由可拦截★ */
 else if(u.indexOf("/api/audio")>=0)d=AUDIO;
 else if(u.indexOf("/api/tefdiag")>=0)d=TEFDIAG;
 else if(u.indexOf("/api/cmd")>=0)d={ok:true,report:"离线演示：命令未真的执行"};
 return Promise.resolve(R(d));
};
/* 离线预览里「导出 CSV」不产生真实文件，给个可见反馈 */
window.addEventListener("DOMContentLoaded",function(){
 document.getElementById('stresult').textContent='离线预览：导出 / 导入为演示，真实设备会写入文件系统并回读校验';
 document.getElementById('fmresult').textContent='离线预览：FM 存台与搜台为演示数据；真实设备长按 A 搜台并写入 NVS';
 document.getElementById('audioinfo').textContent='离线预览：/api/audio 返回正常快照演示数据；真实设备开机串口会强制打印 [AUD] 三行，三模式全无声时先点 audiofix。';
 document.getElementById('pcsv').value=FM_CSV;
 document.getElementById('scsv').value=STATIONS_CSV;
 document.getElementById('sfileinfo').textContent='离线预览：拖拽 / 选择文件为演示，真实设备写入文件系统并回读校验';
 /* ★§8.59 浏览器播放器演示态：只填文本，不真的发声★ */
 set('webNow','♫ 古典音乐（离线演示 · 第 1 台）');
 set('webUrl',STATIONS[0].url);
 set('webBrNow','古典音乐 · 音频文件 · 浏览器链路');
 set('webState','离线预览：点「▶ 浏览器」会由浏览器直接连上游真实流（不经过 ESP32），声音从手机 / 电脑扬声器出；此处未真的发声。');
 var ws=document.getElementById('webState');if(ws)ws.className='ps warn';
 /* webDevNow 交给 load() 用真实 /api/status 的 netIndex 回显，不覆盖 */
 /* ★演示「蓝色行 = 浏览器台」：只置索引与列表，不真的发声★ */
 s_webList=STATIONS;s_webIdx=0;
 renderStations(STATIONS);
});
</script>"""
page = page.replace("<head>", "<head>" + MOCK, 1)
page = page.replace("</body>", "<script>load();loadLists();</script></body>", 1)
page = page.replace("<html lang=\"zh-CN\">", "<html lang=\"zh-CN\"><!-- 离线预览版：注入 mock，固件内嵌页为 web_page.h 原文 -->")
(OUT / "后台WEB控制台.html").write_text(page, encoding="utf-8")

# ★§8.56：另存一份「七页全览」——把 7 个 section 同时展开并加页标题。
# web_page.h 的 <style> 已内嵌 .allpage 规则，这里只给 body 挂一个 class。
allpage = page.replace("<body>", "<body class=\"allpage\">", 1)
(OUT / "后台WEB控制台_七页全览.html").write_text(allpage, encoding="utf-8")

# ---------------------------------------------------------------- 截图
try:
    from playwright.sync_api import sync_playwright
except ImportError:
    print("playwright 未安装，HTML 已生成，跳过 PNG 截图")
    raise SystemExit(0)

CHROME = os.environ.get("CHROME_BIN")
if not CHROME:
    for _c in ("/usr/local/bin/chromium", "/usr/bin/google-chrome",
               "/usr/bin/google-chrome-stable", "/usr/bin/chromium"):
        if os.path.exists(_c):
            CHROME = _c
            break

with sync_playwright() as p:
    kw = {"headless": True, "args": ["--no-sandbox", "--disable-dev-shm-usage"]}
    if CHROME:
        kw["executable_path"] = CHROME
    browser = p.chromium.launch(**kw)
    for html, png, w, h in [
        ("TriRadio-S3_UI预览.html", "TriRadio-S3_UI预览.png", 1000, 1100),
        ("后台WEB控制台.html", "TriRadio-S3_WEB后台.png", 1180, 900),
        ("后台WEB控制台_七页全览.html", "TriRadio-S3_WEB后台_七页全览.png", 1180, 900),
    ]:
        pg = browser.new_page(viewport={"width": w, "height": h}, device_scale_factor=2)
        pg.goto((OUT / html).as_uri())
        pg.wait_for_timeout(600)
        # §8.49：HTML 里热点呼吸 CSS 动画照常循环，但 PNG 截图把无限动画
        # 定格到首帧（opacity:1），否则抓到暗帧会让人误以为「图标没显示」。
        pg.screenshot(path=str(OUT / png), full_page=True, animations="disabled")
        pg.close()
        print("截图:", OUT / png)
    browser.close()
