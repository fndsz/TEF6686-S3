#pragma once
/* 后台 WEB 控制台：内嵌 HTML，无需上传 SPIFFS/LittleFS 即可编译运行
 * 同一 WiFi 下打开 http://sziradio-s3.local/ 或设备 IP。
 *
 * ★§8.56：版式与交互沿用用户给的「WEB控制台_离线演示.html」模板★
 *   header + nav(7 页) + section/card + 表格编辑 + 拖拽 .csv + toast。
 *   但★所有接口都换成本工程固件真实存在的 /api/*，所有按钮都对应
 *   屏幕侧真实功能★：演示模板里的 state、set、presets.csv、
 *   stations/upload、timer、屏幕旋转、定时休眠/广播等 /api 下路由在本工程
 *   并不存在，一律不接假接口，改为 /api/status + /api/cmd + /api/fm/* +
 *   /api/stations/* + /api/settings + /api/wifi/* 的真实组合。
 *   对应关系：状态→三模式主屏与状态栏 / 记忆频率→FM 预置台(§8.33) /
 *   网络电台→网络电台页 / 设置→屏上设置页 / WiFi 配网→状态栏 WiFi 与
 *   热点三色呼吸(§8.54) / 定时→息屏时间(§8.53)+休眠(§8.60)+定时广播(§8.60) /
 *   关于→手势·链路·API。★§8.60 亮度 15~100、设置页 WiFi配网行改休眠时间★
 *   header 里一条常驻状态行保证切页也不丢每秒刷新。 */
static const char WEB_PAGE_HTML[] = R"HTML(<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>TriRadio-S3 · 控制台</title>
<style>
:root{--bg:#0b1018;--panel:#131d2b;--line:#22334a;--txt:#e8f1ff;--dim:#8095b0;--acc:#25d0d8;--fm:#25d0d8;--am:#ffa500;--net:#a78bfa;--ok:#3ddc97;--warn:#ffb454;--red:#ff5c6c}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--txt);font:14px/1.5 "MiSans","Noto Sans CJK SC",system-ui,sans-serif}
header{padding:12px 20px;border-bottom:1px solid var(--line)}
.htop{display:flex;align-items:center;gap:12px;flex-wrap:wrap}
header h1{font-size:17px;margin:0;flex:1}header small{color:var(--dim)}
.url{display:inline-block;background:#10202e;border:1px solid var(--line);border-radius:6px;padding:3px 9px;color:var(--acc);font-size:12px;margin-top:6px}
#hstate{margin-top:7px;font-size:12px;color:var(--dim);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
#hstate b{color:var(--txt);font-weight:600;margin-right:10px}
#hstate .fm{color:var(--fm)}#hstate .am{color:var(--am)}#hstate .net{color:var(--net)}#hstate .warn{color:var(--warn)}
nav{display:flex;flex-wrap:wrap;gap:6px;padding:10px 20px;border-bottom:1px solid var(--line)}
nav button{background:var(--panel);color:var(--dim);border:1px solid var(--line);padding:6px 12px;border-radius:6px;cursor:pointer}
nav button.on{color:var(--bg);background:var(--acc);border-color:var(--acc);font-weight:600}
main{padding:16px 20px;max-width:1080px}section{display:none}section.on{display:block}
.card{background:var(--panel);border:1px solid var(--line);border-radius:10px;padding:14px;margin-bottom:14px}
.card h2{font-size:15px;margin:0 0 10px;color:var(--acc)}
.card h2 .tag{margin-left:8px}
.row{display:flex;flex-wrap:wrap;gap:10px;align-items:center;margin:8px 0}
label{color:var(--dim);min-width:92px;display:inline-block}
input,select,textarea,button{font:inherit;color:var(--txt);background:#0d1622;border:1px solid var(--line);border-radius:6px;padding:6px 9px}
input[type=range]{padding:0}textarea{width:100%;min-height:100px;font-family:ui-monospace,monospace;font-size:12px}
input[type=file]{display:none}
.drop{border:1px dashed var(--line);border-radius:8px;padding:16px;text-align:center;color:var(--dim);cursor:pointer;transition:.15s}
.drop:hover,.drop.over{border-color:var(--acc);color:var(--acc);background:#101f30}
.fnote{font-size:12px;color:var(--dim);margin-top:6px}
button{cursor:pointer;background:#1b2b40;border-color:#2b4560}button:hover{border-color:var(--acc)}
button.pri{background:var(--acc);color:#04121c;border-color:var(--acc);font-weight:600}button.del{color:var(--red)}
button.mini{padding:3px 8px;font-size:12px}
table{width:100%;border-collapse:collapse;font-size:13px}th,td{text-align:left;padding:7px 8px;border-bottom:1px solid var(--line)}
th{color:var(--dim);font-weight:500}td input{width:100%}
.tag{display:inline-block;padding:1px 8px;border-radius:10px;background:#1d3147;color:var(--acc);font-size:12px}
kbd{background:#1d3147;border:1px solid var(--line);border-radius:4px;padding:1px 6px}
.muted{color:var(--dim)}.ok{color:var(--ok)}.warn{color:var(--warn)}
.kv{display:flex;justify-content:space-between;font-size:12px;color:var(--dim);padding:2px 0;gap:10px}
.kv b{color:var(--txt);font-weight:500;text-align:right}
pre{background:#0d1622;border:1px solid var(--line);border-radius:7px;padding:8px;font-size:11px;color:var(--dim);white-space:pre-wrap;max-height:190px;overflow:auto}
.st{list-style:none;padding:0;margin:0}.st li{padding:5px 8px;border-radius:6px;cursor:pointer;display:flex;gap:8px;font-size:13px}
.st li:hover{background:#1b2b40}.st li.on{background:var(--net);color:#141026;font-weight:700}
details{font-size:12px;color:var(--dim);margin-top:8px}details summary{cursor:pointer;color:var(--acc)}
#msg{position:fixed;right:18px;bottom:18px;background:#10243a;border:1px solid var(--acc);padding:10px 16px;border-radius:8px;display:none;z-index:9;max-width:70vw}
.allpage section{display:block!important;margin-top:18px}
.allpage section:before{content:attr(data-title);display:block;font-size:16px;font-weight:700;color:var(--acc);border-bottom:1px solid var(--line);padding:0 0 6px;margin:0 0 10px}
.allpage nav button.on{background:var(--panel);color:var(--txt);border-color:var(--line)}
/* ★§8.59 浏览器流媒体播放器★ */
.player audio{width:100%;height:40px;margin:8px 0 4px;display:block}
.player .pt{font-size:14px;font-weight:600;color:var(--txt);word-break:break-all}
.player .pu{font-size:11px;color:var(--dim);word-break:break-all;line-height:1.4}
.player .ps{font-size:12px;padding:6px 9px;border-radius:6px;background:#0d1622;border:1px solid var(--line);margin:6px 0;color:var(--dim)}
.player .ps.ok{color:var(--ok);border-color:var(--ok)}.player .ps.warn{color:var(--warn);border-color:var(--warn)}
tbody tr.webrow{background:#123246}tbody tr.devrow{background:#2a2240}
button.mini.play{color:var(--ok)}button.mini.brw{color:var(--acc)}
/* ★§8.63 网络电台列表：固定高度 + 右侧滚动条查看，页面不拉长★ */
.stscroll{position:relative;max-height:360px;overflow-y:auto;overflow-x:hidden;border:1px solid var(--line);border-radius:8px;scrollbar-width:thin;scrollbar-color:#2b4560 #0d1622}
.stscroll::-webkit-scrollbar{width:10px}
.stscroll::-webkit-scrollbar-track{background:#0d1622;border-radius:8px}
.stscroll::-webkit-scrollbar-thumb{background:#2b4560;border-radius:8px;border:2px solid #0d1622}
.stscroll::-webkit-scrollbar-thumb:hover{background:var(--acc)}
.stscroll table{border-collapse:separate;border-spacing:0}
.stscroll thead th{position:sticky;top:0;z-index:1;background:#132033;border-bottom:1px solid var(--line)}
.stscroll tbody tr:last-child td{border-bottom:0}
</style></head><body>
<header>
<div class="htop"><h1>TriRadio-S3 · ESP32-S3 三模式收音机</h1><small id="ver">WEB 控制台 · V12</small></div>
<div class="url">http://sziradio-s3.local/ &nbsp;·&nbsp; /api/status &nbsp;·&nbsp; /api/cmd?cmd=…&amp;val=… &nbsp;·&nbsp; 热点下 http://192.168.4.1</div>
<div id="hstate">读取设备状态…</div>
</header>
<nav id="nav">
<button data-p="0" class="on">状态</button><button data-p="1">记忆频率</button>
<button data-p="2">网络电台</button><button data-p="3">设置</button>
<button data-p="4">WiFi 配网</button><button data-p="5">定时</button><button data-p="6">关于</button>
</nav>
<main>
<!-- ================= p0 状态：对应屏上三模式主屏 + 状态栏 ================= -->
<section id="p0" class="on" data-title="状态 · 三模式主屏 / 状态栏">
<div class="card"><h2>实时状态 · 每秒刷新</h2><div class="row" id="state"></div>
<div class="kv"><span>当前模式 / 频率</span><b id="mode">—</b></div>
<div class="kv"><span>波段 / 步进</span><b id="band">—</b></div>
<div class="kv"><span>信号 / 立体声</span><b id="sig">—</b></div>
<div class="kv"><span>音量 / 静音</span><b id="vol">—</b></div>
<div class="kv"><span>电池 · 分压 / 校准</span><b id="bat">—</b></div>
<div class="kv"><span>WiFi 策略 / 状态</span><b id="wifi">—</b></div>
<div class="kv"><span>WiFi 图标动效</span><b id="wifimotion">—</b></div>
<div class="kv"><span>WiFi 图标色 / 徽章</span><b id="wifiiconcolor">—</b></div>
<div class="kv"><span>IP / 时间</span><b id="ip">—</b></div>
<div class="kv"><span>RDS / ICY</span><b id="rds">—</b></div>
<div class="kv"><span>RDS 占位显示</span><b id="rdswait">—</b></div>
<div class="kv"><span>息屏时间 / 状态</span><b id="scrstate">—</b></div>
<div class="kv"><span>休眠时间 / 状态</span><b id="sleepstate2">—</b></div>
<div class="kv"><span>定时广播</span><b id="bcaststate2">—</b></div>
<div class="kv"><span>音量曲线 / 等效增益</span><b id="volcurv">—</b></div>
<div class="kv"><span>两条链路电平</span><b id="levelinfo">—</b></div>
<div class="row">
<button class="pri" onclick="cmd('toggle')">播放 / 停止</button>
<button onclick="cmd('prev')">上一台</button><button onclick="cmd('next')">下一台</button>
<button onclick="cmd('mute_toggle')">静音 / 解除</button><button onclick="cmd('boot')">重启设备</button>
</div>
</div>
<div class="card"><h2>快捷控制 · 对应屏上 A / B 旋钮与按键</h2>
<div class="row"><label>模式</label>
<button onclick="cmd('mode','fm')">FM 调频</button><button onclick="cmd('mode','am')">AM 调幅</button><button onclick="cmd('mode','net')">网络电台</button>
<span class="muted">屏上：FM 双击进 AM / AM 双击进网络 / 网络双击回 FM</span></div>
<div class="row"><label>频率 kHz</label><input id="qfreq" type="number" style="width:150px"><button class="pri" onclick="cmd('freq',v('qfreq'))">设置频率</button>
<button onclick="cmd('seek','down')">向下搜台</button><button onclick="cmd('seek','up')">向上搜台</button>
<button onclick="cmd('fmpreset','next')">下一个 FM 存台</button></div>
<div class="row"><label>音量 0–100</label><input id="qvol" type="range" min="0" max="100" onchange="cmd('vol',this.value)"><span id="qvolv">—</span>
<button onclick="cmd('mute','0')">解除静音</button><button onclick="cmd('mute','1')">静音</button>
<button onclick="cmd('vol','10')">10 默认</button><button onclick="cmd('vol','100')">100 MAX</button></div>
<div class="row"><label>AM 波段</label>
<button onclick="cmd('band','lw')">长波 LW</button><button onclick="cmd('band','mw')">中波 MW</button><button onclick="cmd('band','sw')">短波 SW</button>
<button class="pri" onclick="cmd('band','next')">循环切换</button></div>
<div class="row"><label>RDS 占位 · §8.50</label>
<button onclick="cmd('rdswait','1')">完整显示「等待电台信息」（默认）</button><button onclick="cmd('rdswait','0')">右段留空（§8.36）</button>
<span class="muted">对应屏上 FM 信息卡 RDS 行；6 字齐全不裁切</span></div>
<div class="row"><label>最近命令</label><b id="lastcmd" class="ok">—</b></div>
</div>
<div class="card"><h2>★ 三模式都没声音？先点这里（§8.45）</h2>
<div class="kv"><span>全链路判定</span><b id="audioverdict">点「读取全链路」查看</b></div>
<div class="kv"><span>GPIO45 / 极性</span><b id="audiogpio">—</b></div>
<div class="row"><button class="pri" onclick="cmd('audiofix')">① 一键恢复 audiofix</button><button onclick="audioDiag()">② 读取全链路 /api/audio</button>
<button onclick="cmd('ampmute','low')">GPIO45 = LOW（工作）</button><button onclick="cmd('ampmute','high')">GPIO45 = HIGH（静音·调试）</button></div>
<div class="row"><button class="pri" onclick="cmd('defreset')">恢复四项出厂默认 defreset</button><button onclick="cmd('defget')">defget 回显</button>
<button onclick="cmd('muteinv')">换板才点：翻转极性</button></div>
<pre id="audioinfo">点「读取全链路」看静音 / 音量 / gain / TEF / 解码器；audiofix 会一次排空软件侧掐掉声音的可能并写 NVS。</pre>
</div>
<div class="card"><h2>FM / AM 出声链路与 TEF 诊断</h2>
<div class="row"><button class="pri" onclick="cmd('fmdlag','1')">① 出声链路自检</button><button onclick="tefdiag()">② TEF 诊断 /api/tefdiag</button>
<button onclick="cmd('tefreinit')">③ 重新初始化 V102</button><button onclick="cmd('fmdlag','1')">重复自检</button></div>
<pre id="tefinfo">点「TEF 诊断」看 I2C 地址 / 补丁 / init 表 / 场强；active:true + level&gt;0 表示芯片已解调。</pre>
</div>
<div class="card"><h2>网络电台稳定性 · 连接稳定性（§8.31 / §8.42）</h2>
<div class="kv"><span>当前链路</span><b id="wifist">—</b></div>
<div class="kv"><span>确认掉线 / 兜底重连</span><b id="wificnt">—</b></div>
<div class="kv"><span>本次在线 / 退避</span><b id="wifiup">—</b></div>
<div class="kv"><span>扫描节流 / 接口形态</span><b id="wifiextra">—</b></div>
<div class="kv"><span>网络流状态 / 原因</span><b id="netst">—</b></div>
<div class="kv"><span>连续稳定播放</span><b id="netplay">—</b></div>
<div class="kv"><span>连接 / 自动重连</span><b id="netconn">—</b></div>
<div class="kv"><span>卡死 / eof / 库错误</span><b id="neterr">—</b></div>
<div class="kv"><span>WiFi 暂停 / 恢复</span><b id="netwifi">—</b></div>
<div class="kv"><span>退避 / 连续失败</span><b id="netback">—</b></div>
<div class="kv"><span>缓冲 / 码率</span><b id="bufinfo">—</b></div>
<div class="kv"><span>曲目 / 事件 / 原始串</span><b id="icytitle">—</b></div>
<div class="row"><button class="pri" onclick="cmd('wifiretry')">立即重连 WiFi</button><button class="pri" onclick="cmd('netretry')">网络流立即重连</button>
<button onclick="cmd('netrec','1')">自动重连 开</button><button onclick="cmd('netrec','0')">关</button>
<button onclick="cmd('wifitx','3')">TX 拉满 19.5dBm</button><button onclick="cmd('wifiln','0')">关低噪声</button>
<button onclick="cmd('icytest')">注入测试标题</button><button onclick="cmd('netdiag')">串口诊断</button></div>
<details><summary>StreamTitle 诊断明细 / 判读（§8.27）</summary>
<div class="kv"><span>本次连接</span><b id="icycnt">—</b></div><div class="kv"><span>最后事件</span><b id="icylast">—</b></div>
<div class="kv"><span>原始串</span><b id="icyraw" style="word-break:break-all">—</b></div>
<p class="muted">收到 0 次 = 该流没发 ICY/ID3 元数据；收到 &gt;0 但写入 0 = 正文为空；写入 &gt;0 = 链路正常。掉线数一直涨查信号 / 供电 / 路由器，兜底重连数一直涨查密码 / AP 在线。</p>
</details>
</div>
</section>
<!-- ================= p1 记忆频率：对应屏上 FM 预置台（§8.33） ================= -->
<section id="p1" data-title="记忆频率 · 屏上 FM 预置台">
<div class="card"><h2>FM 自动搜台 / 预置台 · 名称可编辑（§8.33）</h2>
<p class="muted">对应屏上 FM 页：RDS 徽章旁显示频率，A 单击切存台 / 长按全局搜台；本表台名与频率均可直接编辑。</p>
<table><thead><tr><th>#</th><th>台名（可编辑）</th><th>频率 MHz（可编辑）</th><th>操作</th></tr></thead><tbody id="presets"></tbody></table>
<div class="row"><input id="pname" placeholder="台名（可留空）"><input id="pfreq" type="number" step="0.01" placeholder="101.10" style="width:130px">
<button class="pri" onclick="addPreset()">手动添加</button></div>
<div class="row"><span class="tag">搜台状态</span><b id="fmstatus">—</b></div>
<div class="row"><button class="pri" onclick="fmScan('overwrite')">全局搜台并保存</button><button onclick="fmScan('append')">追加搜台</button>
<button class="del" onclick="fmScan('stop')">中止</button>
<button onclick="cmd('fmscan','overwrite')">命令版搜台 fmscan overwrite</button>
<label>信号限值 dBμV</label><input id="fmthrval" type="number" min="10" max="60" value="28" style="width:80px"><button onclick="cmd('fmthr',v('fmthrval'))">设置</button></div>
<div class="row"><span class="tag">存台信息</span><b id="fminfo">—</b><span class="tag">持久化</span><b id="fmstorage">—</b></div>
<div class="row"><span class="tag">操作结果</span><b id="fmresult">—</b></div>
<p class="muted">★75.0→108.0 MHz（§8.39）★，逐点扫描 331 点，场强达限值才存台；「全局搜台并保存」会清空上次记忆，要保留自定义台名请用「追加搜台」或搜台后再改名。结果写 NVS，重启不丢。</p>
</div>
<div class="card"><h2>CSV 导入 / 导出 · <span class="tag">freq,name</span></h2>
<div class="row"><button onclick="dl('/api/fm/export','fm_presets.csv')">导出 CSV</button>
<button onclick="fetch('/api/fm/export').then(r=>r.text()).then(t=>$('pcsv').value=t)">载入当前清单</button>
<button onclick="$('pcsv').value=''">清空文本框</button></div>
<textarea id="pcsv" placeholder="freq,name&#10;101.10,中央 音乐之声&#10;98.00,&quot;交通, 音乐台&quot;"></textarea>
<div class="row"><button class="pri" onclick="upCsv('/api/fm/import','pcsv','fmresult')">导入（替换整份列表）</button>
<button class="del" onclick="post('/api/fm/clear').then(fmResult)">一键清空</button>
<button onclick="dlFmTemplate()">下载模板</button></div>
<p class="muted">每行 <kbd>频率,台名</kbd>，频率用 MHz 十进制（101.10），也兼容 kHz 整数（101100）；支持表头、# 注释、双引号包字段与 "" 转义，只有一列时自动生成「FM 101.10」台名。上限 4096 字节，写后回读校验。</p>
</div>
</section>
<!-- ================= p2 网络电台：对应屏上网络电台页 ================= -->
<section id="p2" data-title="网络电台 · 浏览器流媒体播放 / 节目列表">
<div class="card player"><h2>★§8.59 浏览器流媒体播放器★ <span class="tag">手机 / 电脑直接出声</span></h2>
<p class="muted">点清单里的「▶ 浏览器」或下面的按钮，<b>手机 / 电脑的浏览器直接连这个流的 URL 播放</b>（声音从手机 / 电脑的扬声器或耳机出，不经过 ESP32、不占设备 I2S / PSRAM）。和设备喇叭播放是★两条独立链路★，可同时开，只想听一处就停掉另一条。</p>
<audio id="webAudio" controls preload="none" playsinline></audio>
<div class="pt" id="webNow">未选择电台</div>
<div class="pu" id="webUrl">—</div>
<div class="ps" id="webState">就绪 · 选择一台开始播放</div>
<div class="row">
<button class="pri" onclick="playWeb(s_webIdx<0?0:s_webIdx)">▶ 播放 / 继续</button>
<button onclick="webStep(-1)">◀ 上一台</button><button onclick="webStep(1)">下一台 ▶</button>
<button onclick="stopWeb()">■ 停止</button>
<button onclick="syncWebToDevice()">⟳ 同步到设备播放</button>
</div>
<div class="row"><label>浏览器音量</label><input id="webVol" type="range" min="0" max="100" value="80" style="flex:1;max-width:260px" oninput="setWebVol(this.value)"><b id="webVolV">80%</b>
<span class="muted">★只改浏览器音量，不改设备音量★</span></div>
<div class="kv"><span>设备当前台（/api/status）</span><b id="webDevNow">—</b></div>
<div class="kv"><span>浏览器当前台</span><b id="webBrNow">—</b></div>
<p class="muted">流类型自动判定：<b>MP3 / ICY / 直链</b> → HTML5 <code>&lt;audio&gt;</code>；<b>HLS .m3u8</b> → Safari 原生 / 桌面加载 <code>hls.js</code>（CDN）。<b>桌面 HLS 受上游 CORS 限制不保证可播</b>，失败明确提示改点「▶ 设备」。URL 取自 <kbd>/api/stations</kbd> 的 <code>url</code>；HLS 不发 ICY / ID3，播放器显示台名而非曲目名。</p>
<p class="muted">★§8.58 边界★：纯 AP 配网态（<code>SZ_Radio</code> 热点）设备无外网，浏览器也连不到第三方流。请切「保持」后在同一 WiFi 下打开 <code>http://sziradio-s3.local/</code>；热点态请用「▶ 设备」听喇叭。<code>wsSession</code> 等时效 token 过期在 WEB 改 URL 即可。</p>
</div>
<div class="card"><h2>网络电台 <span id="scount" class="tag">0 台</span></h2>
<p class="muted">★§8.57 出厂默认★：<b>RadioS3_stations.csv · 48 台 / 3317 字节</b>（古典音乐 / CNR / 央视卫视伴音 / 大猫 …）。仅「文件系统与旧 NVS 都无记录」的首次开机载入；已导入设备读文件优先，升级不覆盖；一键清除后重启仍 0 台。工程内 <code>RadioS3_stations.csv</code> 可直接导入。</p>
<div class="row"><span class="tag">★列表收纳 / 滚动查看★</span><b id="stfold">—</b>
<button class="pri" id="stfoldbtn" onclick="stToggleFold()">滚动查看全部</button>
<span class="muted">默认收纳为 5 条；点「滚动查看全部」即在本表<b>右侧滚动条</b>里查看全部 48 台（页面不拉长、表头吸顶）；当前设备台 / 浏览器台始终可见并自动滚入视野；播放、删除、节目表与 CSV 导入导出不受影响。</span></div>
<div class="stscroll" id="stscroll" aria-label="网络电台列表 · 右侧滚动条查看全部">
<table><thead><tr><th>#</th><th>台名</th><th>URL</th><th>播放 / 操作</th></tr></thead><tbody id="stations"></tbody></table>
</div>
<p class="muted">★「▶ 设备」= <kbd>/api/cmd?cmd=play</kbd> → 设备喇叭；「▶ 浏览器」= 本轮新增 → 手机 / 电脑浏览器★。蓝色行 = 浏览器正在播，紫色行 = 设备正在播。</p>
<div class="row"><input id="sname" placeholder="台名"><input id="surl" placeholder="http://… 或 https://…" style="flex:1">
<button class="pri" onclick="addStation()">单台导入</button><button class="del" onclick="post('/api/stations/clear').then(stResult)">一键清空台</button></div>
<div class="row"><span class="tag">节目表</span><b id="stinfo">—</b><span class="tag">持久化</span><b id="ststorage">—</b></div>
<div class="row"><span class="tag">操作结果</span><b id="stresult">—</b></div>
</div>
<div class="card"><h2>CSV 文件导入 / 导出 · 拖拽上传</h2>
<div class="drop" id="sdrop" onclick="$('sfile').click()">
<b>点击选择 .csv 文件</b> 或把文件拖到这里
<div class="fnote" id="sfileinfo">未选择文件 · UTF-8 / BOM 均可 · 上限 30KB</div>
</div>
<input type="file" id="sfile" accept=".csv,text/csv,text/plain">
<div class="row"><label>导入方式</label>
<select id="smode"><option value="append">追加（按 URL 去重）</option><option value="replace">覆盖（先清空再导入）</option></select>
<button class="pri" onclick="uploadStationCsv()">上传并导入</button>
<button onclick="dl('/api/stations/export','stations.csv')">导出 CSV</button>
<button onclick="dlTemplate()">下载模板</button></div>
<p class="muted">格式 <kbd>name,url</kbd>，首行表头可省略；URL 必须以 <kbd>http</kbd> 开头。支持引号包裹逗号 / 换行、CRLF、UTF-8 BOM、按 URL 去重，上限 30720 字节，台数不设上限。「覆盖」= 先 <kbd>/api/stations/clear</kbd> 再 <kbd>/api/stations/import</kbd>，两步都是真实接口。</p>
</div>
<div class="card"><h2>或粘贴 CSV 文本（兼容旧用法）</h2>
<div class="row"><button onclick="dl('/api/stations/export','stations.csv')">导出 CSV</button>
<button onclick="fetch('/api/stations/export').then(r=>r.text()).then(t=>$('scsv').value=t)">载入当前清单</button>
<button onclick="$('scsv').value=''">清空文本框</button></div>
<textarea id="scsv" placeholder="name,url&#10;古典,http://stream.example.org/classical"></textarea>
<div class="row"><button class="pri" onclick="upCsv('/api/stations/import','scsv','stresult')">导入（追加去重）</button></div>
</div>
</section>
<!-- ================= p3 设置：对应屏上设置页 ================= -->
<section id="p3" data-title="设置 · 屏上设置页">
<div class="card"><h2>设置（与屏上设置页同一份 NVS 配置）</h2>
<div class="row"><label>亮度</label><input id="bri" type="range" min="15" max="100" oninput="$('briv').textContent=this.value+'%'"><span id="briv">—</span>
<button onclick="cmd('bright','25')">25% 默认</button></div>
<div class="row"><label>FM 步进</label><select id="fmstep"><option>50</option><option selected>100</option><option>200</option></select><span class="muted">kHz（固件只接受 50/100/200）</span>
<label>AM 步进</label><select id="amstep"><option>1</option><option>3</option><option>5</option><option selected>9</option><option>10</option></select><span class="muted">kHz</span></div>
<div class="row"><label>A 键方向</label><select id="adir"><option value="0">正向</option><option value="1">反向</option></select>
<label>B 键方向</label><select id="bdir"><option value="1">反向</option><option value="0">正向</option></select>
<span class="tag">★A 正向 / B 反向★</span><span class="muted">§8.51 出厂默认，cfgv3 一次性归位</span></div>
<div class="row"><label>WiFi 模式</label><select id="wmode"><option value="radio">收音（对时后关 WiFi）</option><option value="keep">保持（三模式全程在线）</option><option value="ap">热点（★纯 AP 配网 · STA 关闭★）</option></select>
<label>时区</label><input id="tz" type="number" min="-12" max="14" style="width:70px"></div>
<div class="row"><label>分压比</label><input id="batdiv" type="number" step="0.01" style="width:110px"><label>校准</label><input id="batcal" type="number" step="0.001" style="width:110px">
<button onclick="cmd('batdiv','2.0')">分压恢复默认</button><button onclick="cmd('batcal','1.00')">校准恢复默认</button><button onclick="cmd('batget')">读回电池</button></div>
<div class="row"><label>后台 WEB</label><button onclick="cmd('web','on')">开</button><button onclick="cmd('web','off')">关</button>
<button class="pri" onclick="saveSettings()">保存设置</button><button onclick="cmd('defreset')">恢复四项出厂默认</button><button onclick="cmd('defget')">defget 回显</button></div>
<p class="muted">★§8.60 亮度范围 15%–100%★：旋钮步长 5、WEB 滑杆 min=15、<kbd>bright</kbd> 命令与老 NVS 值一律走 <code>settings_set_brightness()</code> 同一钳位，低于 15 自动归到 15；默认仍是 25%。</p>
<p class="muted">保存设置走 <kbd>/api/settings</kbd> 一次性写 brightness / fmstep / amstep / enca / encb / wifimode / tz / web / batdiv / batcal；分项按钮走 <kbd>/api/cmd</kbd>，两者都立即生效并写 NVS。GPIO45 工作 = LOW、静音 = HIGH（§8.45 实机确认）。</p>
</div>
<div class="card"><h2>音量曲线 / 响度对齐（§8.28 · §8.41）</h2>
<div class="kv"><span>当前曲线 / 等效增益</span><b id="volcurv2">—</b></div>
<div class="kv"><span>两条链路电平</span><b id="levelinfo2">—</b></div>
<div class="kv"><span>FM/AM 额外衰减</span><b id="levelatten">— dB</b></div>
<div class="kv"><span>TEF / 网络等效增益</span><b id="voldb">— dB</b></div>
<div class="row"><span class="tag">曲线</span><button class="pri" onclick="cmd('volcurve','1')">听感（默认·推荐）</button>
<button onclick="cmd('volcurve','2')">增强</button><button onclick="cmd('volcurve','0')">线性（旧行为）</button><button onclick="cmd('volget')">volget 回显</button></div>
<div class="row"><span class="tag">FM/AM 衰减</span><button class="pri" onclick="cmd('voltrim','0')">0 dB 默认</button>
<button onclick="cmd('voltrim','3')">3 dB</button><button onclick="cmd('voltrim','6')">6 dB</button><button onclick="cmd('voltrim','9')">9 dB</button><button onclick="cmd('voltrim','12')">12 dB</button></div>
<p class="muted">屏显刻度与等效幅度解耦，默认听感曲线 gain=10√v，10% 就达到旧 30% 的响度；网络侧已到 0 dB 上限，只能从 FM/AM 侧降。100% 屏上与本页都显示 MAX。</p>
</div>
<div class="card"><h2>★ AM 频段列表 / A 旋钮方向（§8.51 · 屏上）</h2>
<div class="row"><label>17 段列表</label><input id="amseg" placeholder="段号 1..17 或 SW9" style="width:170px"><button class="pri" onclick="cmd('ammenu',v('amseg'))">选中该段</button>
<button onclick="cmd('enca','0')">A 正向（默认）</button><button onclick="cmd('enca','1')">A 反向</button><button onclick="cmd('encb','1')">B 反向</button></div>
<p class="muted">屏上 AM 页：A 单击短波→中波→长波、长按弹出 17 段频段列表（§8.51 起改名，列表内操作提示已删）、双击进网络电台；02 段 525–1605 kHz（§8.40）。设置页第 4 行已改为「息屏时间」，AM 波段不占那一行。</p>
</div>
<div class="card"><h2>休眠时间（§8.60 · 屏上设置页第 8 行 + WEB 后台）</h2>
<div class="row"><label>自动休眠</label><select id="slptim">
<option value="0">0 · 不休眠（默认）</option><option value="15">15 秒</option><option value="30">30 秒</option>
<option value="60">1 分钟</option><option value="120">2 分钟</option><option value="300">5 分钟</option></select>
<button class="pri" onclick="cmd('slptim',v('slptim'))">保存档位</button></div>
<div class="row"><button onclick="cmd('slptim','0')">0 · 不休眠</button><button onclick="cmd('slptim','15')">15 秒</button>
<button onclick="cmd('slptim','30')">30 秒</button><button onclick="cmd('slptim','60')">1 分钟</button>
<button onclick="cmd('slptim','120')">2 分钟</button><button onclick="cmd('slptim','300')">5 分钟</button></div>
<div class="row"><button class="pri" onclick="cmd('sleepnow')">立即休眠</button>
<button onclick="cmd('sleepwake')">立即唤醒</button><button onclick="cmd('sleepget')">读回 sleepget</button></div>
<div class="kv"><span>休眠状态 / 倒计时</span><b id="sleepstate">—</b></div>
<div class="kv"><span>状态卡回显</span><b>每秒刷新 sleepSec / sleepLabel / sleepActive / sleepState / sleepIdleMs / sleepRemainMs</b></div>
<p class="muted">★休眠 = 息屏 + 停止播放★：网络流 <code>stop</code> + TEF soft mute + 背光写 0；WiFi / RTC / LVGL / WEB 全保持（软休眠，不是 <code>esp_deep_sleep</code>），才能被★定时广播唤醒★。第一下输入只唤醒、不执行动作。默认 0 = 不休眠；命令 <kbd>slptim / sleepnow / sleepwake / sleepget</kbd>。</p>
</div>
</section>
<!-- ================= p4 WiFi 配网：对应状态栏 WiFi 图标与热点三色呼吸 ================= -->
<section id="p4" data-title="WiFi 配网 · 纯 AP 模式">
<div class="card"><h2>WiFi 配网（★§8.58 纯 AP 模式★ · 热点下搜索附近信号生成下拉列表）</h2>
<div class="kv"><span>当前接口形态</span><b id="wififace">—</b></div>
<div class="kv"><span>配网语义</span><b>只发射 SZ_Radio 热点 · STA 接口关闭 · 不连外部 WiFi · 不自动重连 · 不对时 · 固定信道 1</b></div>
<div class="kv"><span>保存后如何连接</span><b>保存只写 NVS 且留在配网态；连接策略选「保持 / 收音」才关热点并连该 WiFi，选「热点」继续配网（页面可能随热点关闭而断开，请用外部 WiFi 下 http://sziradio-s3.local/ 重开）</b></div>
<div class="row"><button onclick="scanWifi()">扫描附近信号</button><span id="scaninfo" class="muted">点击「扫描附近信号」</span></div>
<div class="row"><label>SSID</label><select id="ssid" style="min-width:220px"><option value="">-- 选择 --</option></select><input id="ssidManual" placeholder="或手动输入"></div>
<div class="row"><label>密码</label><input id="wpass" type="password" style="min-width:220px"><span class="muted">开放网络留空</span></div>
<div class="row"><label>连接策略</label><select id="wifimode"><option value="keep">保持（推荐 · 保存后立即连接）</option><option value="radio">收音</option><option value="ap">热点（只保存 · 留在配网态）</option></select>
<button class="pri" onclick="saveWifi()">保存并连接</button></div>
<p class="muted">「收音」：FM/AM 下 NTP 对时后关 WiFi；切网络电台或双击 B 键可临时唤醒。「保持」：三模式常连。「热点」：★§8.58 纯 AP 配网★，只发射热点、STA 关闭；保存凭据后切「保持 / 收音」才连外部 WiFi。纯 AP 态网络电台停在「等待 WiFi」属预期。</p>
<div class="kv"><span>本机配网热点</span><b>SZ_Radio · 免密码（开放）</b></div>
<div class="kv"><span>本机地址</span><b>http://sziradio-s3.local/（热点下 http://192.168.4.1）</b></div>
<div class="kv"><span>旧地址已失效</span><b>http://triradio-s3.local/ 不再解析</b></div>
</div>
<div class="card"><h2>★ 热点模式 WiFi 标志三色呼吸（§8.54 · 屏幕侧状态栏）</h2>
<div class="kv"><span>实机要求</span><b>热点模式下，状态栏 WiFi 标志三色呼吸</b></div>
<div class="kv"><span>三色顺序</span><b><b style="color:#25d0d8">青 #25D0D8（FM）</b> → <b style="color:#ffa500">橙 #FFA500（AM）</b> → <b style="color:#a78bfa">紫 #A78BFA（网络）</b> → 青……；复用 §8.52 徽章常量，零新增色值</b></div>
<div class="kv"><span>节奏</span><b>一次完整呼吸（2s）用一种颜色，每色走 <code>opa 64→255→64</code>，6 秒一轮；换色边界落在明暗谷值，颜色与透明度完全解耦</b></div>
<div class="kv"><span>三态（§8.58 后）</span><b>① 已连 WiFi（仅「保持/收音」策略）→ 常亮跟随模式徽章 / ② ★热点纯 AP → 恒三色呼吸★（STA 关闭，connected 恒 false） / ③ 其余离线 → 灰常亮不闪。旧 AP+STA 双模下「STA 连着按 ①」的情形已不存在</b></div>
<div class="row"><button class="pri" onclick="cmd('wifimode','ap')">切热点看三色呼吸</button><button onclick="cmd('wifimode','radio')">切回收音模式</button>
<button onclick="cmd('wifimode','keep')">保持在线</button><button onclick="cmd('defget')">读回当前配置</button></div>
<p class="muted">状态卡每秒回显 wifiTriBreath / wifiApColorIndex / wifiApColorName，wifiIconColor 与屏上同源（sb_wifi_display_color 统一决策）。§8.52 已连接图标跟随模式徽章色；§8.48 起只有图标彩色、RSSI 灰字不变；§8.49 呼吸曲线与三态优先级未改。布局、电池、时钟未动。</p>
</div>
<div class="card"><h2>★ WiFi 连接稳定性（§8.31）/ 脉冲音抑制</h2>
<div class="kv"><span>当前链路</span><b id="wifist2">—</b></div>
<div class="kv"><span>确认掉线 / 兜底重连</span><b id="wificnt2">—</b></div>
<div class="row"><button class="pri" onclick="cmd('wifiretry')">立即重连</button><button onclick="cmd('wifitx','3')">TX 拉满 19.5dBm</button>
<button onclick="cmd('wifiln','1')">低噪声 开</button><button onclick="cmd('wifiln','0')">关</button>
<button onclick="cmd('quiet','1')">串口静默</button><button onclick="cmd('quiet','0')">恢复日志</button></div>
<p class="muted">STA 在线保底 13 dBm、FM/AM 最低 8.5 dBm；底层自动重连 + 25s 看门狗指数退避、扫描节流与状态去抖。掉线数一直涨查信号 / 供电 / 路由器；兜底重连数一直涨查密码 / AP 是否在线。</p>
</div>
</section>
<!-- ================= p5 定时：息屏(§8.53) / 休眠+定时广播(§8.60) ================= -->
<section id="p5" data-title="定时 · 息屏 / 休眠 / 定时广播">
<div class="card"><h2>息屏时间（§8.53 · 屏上设置页第 4 行 + WEB 后台）</h2>
<div class="row"><label>定时息屏</label><select id="scroff">
<option value="0">0 · 常亮（默认）</option><option value="15">15 秒</option><option value="30">30 秒</option>
<option value="60">1 分钟</option><option value="120">2 分钟</option><option value="300">5 分钟</option></select>
<button class="pri" onclick="cmd('scrtim',v('scroff'))">保存档位</button></div>
<div class="row"><button onclick="cmd('scrtim','0')">0 · 常亮</button><button onclick="cmd('scrtim','15')">15 秒</button>
<button onclick="cmd('scrtim','30')">30 秒</button><button onclick="cmd('scrtim','60')">1 分钟</button>
<button onclick="cmd('scrtim','120')">2 分钟</button><button onclick="cmd('scrtim','300')">5 分钟</button></div>
<div class="row"><button class="pri" onclick="cmd('screenoff')">立即息屏</button><button onclick="cmd('screenwake')">立即唤醒</button>
<button onclick="cmd('scrget')">读回状态 scrget</button></div>
<div class="kv"><span>息屏状态 / 倒计时</span><b id="scrdetail">—</b></div>
<div class="kv"><span>状态卡回显</span><b>顶部常驻条与「状态」页「息屏时间 / 状态」行每秒刷新 screenOffSec / screenOffLabel / screenActive / screenState / screenIdleMs / screenRemainMs / screenBrightness</b></div>
<p class="muted">息屏 = 只把背光 PWM 写 0，LCD 内容仍在、唤醒零延迟，不动 LVGL / 音频 / WiFi。第一下按键或旋钮★只唤醒、不执行原本动作★（防误触）；WEB 改亮度也不会点亮黑屏。命令 scrtim / screenoff / screenwake / scrget，NVS 键 scrtim。默认 0 = 常亮。</p>
</div>
<div class="card"><h2>定时广播（★§8.60 新增★ · 每天到点自动切台播放）</h2>
<div class="row"><label>启用</label><select id="bcastEn" onchange="s_bcastDirty=true"><option value="1">启用</option><option value="0">关闭</option></select>
<label>时间</label><input id="bcastTime" type="time" value="07:30" oninput="s_bcastDirty=true">
<label>音源</label><select id="bcastSrc" onchange="bcastSrcChange();s_bcastDirty=true">
<option value="fm">FM 调频（频率）</option><option value="am">AM 调幅（频率）</option><option value="net">网络电台（节目）</option></select></div>
<div class="row" id="bcastFreqRow"><label>频率</label><input id="bcastFreq" placeholder="98.50" style="width:130px" oninput="s_bcastDirty=true">
<span class="muted" id="bcastFreqHint">FM 填 MHz（如 98.50），也可直接填 kHz（如 98500）</span></div>
<div class="row" id="bcastNetRow" style="display:none"><label>节目</label><select id="bcastNet" data-n="-1" onchange="s_bcastDirty=true"></select>
<span class="muted">下拉来自 <kbd>/api/stations</kbd> 真实清单，台号 1-based</span></div>
<div class="row"><button class="pri" onclick="bcastSave()">保存定时广播</button>
<button onclick="cmd('bcasttest')">立即试播</button><button onclick="cmd('bcastget')">读回 bcastget</button>
<button onclick="cmd('bcastoff')">关闭定时广播</button></div>
<div class="kv"><span>当前配置</span><b id="bcaststate">—</b></div>
<div class="kv"><span>触发 / 对时</span><b id="bcastfire">—</b></div>
<div class="kv"><span>状态卡回显</span><b>每秒刷新 bcastEnabled / bcastTime / bcastSource / bcastFreqKhz / bcastNetIndex / bcastLabel / bcastLastFired / bcastTimeSynced</b></div>
<p class="muted">★可定时「电台频率」或「网络电台节目」★：FM 75.00–108.00 MHz / AM 100–30000 kHz / 清单任意一台。到点唤醒休眠→切模式→调频或选台→播放，屏上弹通知、串口打 <code>[BCAST]</code>。走 <kbd>/api/cmd?cmd=bcast</kbd>，<b>零新增路由</b>；配置写 NVS <code>trbcast</code>。格式 <code>1 07:30 fm 98500</code> / <code>am 900</code> / <code>net 12</code> / <code>0</code>。</p>
<p class="muted">★依赖 RTC 对时★：纯 AP 配网态（<code>WIFI_AP</code>）不对时，定时广播<b>不会触发</b>，状态行显示「未对时」；请切「保持 / 收音」完成 NTP。同一分钟只触发一次。静音时只切台不出声（不强行改用户静音）。演示模板 <code>timer</code> 路由依旧<b>没有接入</b>，本卡片接真实命令通道。</p>
</div>
<div class="card"><h2>休眠与息屏的分工（§8.60）</h2>
<div class="kv"><span>休眠时间 / 状态</span><b id="sleepdetail">—</b></div>
<p class="muted"><b>息屏</b>只关背光、声音照播；<b>休眠</b>再停播放 + 断网络流。两者都是软动作，WEB 改亮度不会点亮黑屏。休眠档位与「立即休眠 / 立即唤醒」在「设置」页，命令 <kbd>slptim / sleepnow / sleepwake / sleepget</kbd>；定时广播到点自动唤醒休眠并接管播放。</p>
</div>
</section>
<!-- ================= p6 关于：手势 / 链路 / API / 版本 ================= -->
<section id="p6" data-title="关于 · 手势 / 链路 / API">
<div class="card"><h2>关于 / 屏上手势</h2>
<p>固件：ESP32-S3 N16R8 · ST7789 320×240 · LVGL 8.4 · esp_lcd+spi_master/GDMA · TEF6686 V102(F8602) · CS4345 · ESP32-audioI2S · 中文 MiSans · 三模式（FM 调频 / AM 调幅 / 网络电台）</p>
<p class="muted"><b>FM</b>：A 单击切存台 / 长按全局搜台 / 双击进 AM；<b>AM</b>：A 单击短波→中波→长波 / 长按弹出 17 段「AM 频段列表」/ 双击进网络电台；<b>网络电台</b>：A 单击、长按无动作 / 双击回 FM。B 旋转音量、单击静音；A+B 同时短按进设置页（B 长按不再进入）。</p>
<p class="muted">状态栏：模式徽章（FM 青 / AM 橙 / 网络紫）+ 时钟 + WiFi 图标（已连彩色跟随徽章 / 热点三色呼吸 / 离线灰常亮）+ 电池竖条与百分比。FM 频率大字、RDS 行「等待电台信息」完整 6 字（§8.50）。</p>
<p class="muted">FM 预置 CSV 为 <kbd>freq,name</kbd>（频率 MHz 或 kHz 整数，75.0–108.0 MHz）；网络电台 CSV 为 <kbd>name,url</kbd>，可在「网络电台」页选择 / 拖拽 .csv 导入，支持追加去重与覆盖两种模式（覆盖 = 先清空再导入）。</p>
</div>
<div class="card"><h2>API 速查（全部为固件真实路由）</h2>
<p><kbd>GET /api/status</kbd> <kbd>GET /api/settings</kbd> <kbd>GET /api/cmd?cmd=…&amp;val=…</kbd> <kbd>GET /api/audio</kbd> <kbd>GET /api/tefdiag</kbd></p>
<p><kbd>GET /api/fm/presets</kbd> <kbd>GET /api/fm/info</kbd> <kbd>GET /api/fm/export</kbd> <kbd>POST /api/fm/import</kbd> <kbd>POST /api/fm/add|rename|setfreq|remove|clear|scan</kbd></p>
<p><kbd>GET /api/stations</kbd> <kbd>GET /api/stations/info</kbd> <kbd>GET /api/stations/export</kbd> <kbd>POST /api/stations/import|add|remove|clear</kbd></p>
<p class="muted">★§8.59 浏览器播放零新增路由★：播放器只取 <kbd>/api/stations</kbd> 的 <code>url</code>，由<b>手机 / 电脑浏览器自己连上游流</b>；<kbd>/api/cmd?cmd=play</kbd> 仍是设备喇叭链路。无流转发 / 代理端点 —— Arduino WebServer 同步阻塞，长流代理会卡死 LVGL。</p>
<p><kbd>GET /api/wifi/scan</kbd> <kbd>GET /api/wifi/save?ssid=&amp;pass=</kbd></p>
<p class="muted">★§8.60 定时命令★（走 <kbd>/api/cmd</kbd>，零新增路由）：<kbd>slptim 60</kbd> <kbd>sleepnow</kbd> <kbd>sleepwake</kbd> <kbd>sleepget</kbd> <kbd>bcast 1 07:30 fm 98500</kbd> <kbd>bcast 1 07:30 am 900</kbd> <kbd>bcast 1 07:30 net 12</kbd> <kbd>bcastoff</kbd> <kbd>bcastget</kbd> <kbd>bcasttest</kbd> <kbd>wifiscan</kbd>。演示模板的 <kbd>state</kbd> / <kbd>set</kbd> / <kbd>presets.csv</kbd> / <kbd>stations/upload</kbd> / <kbd>timer</kbd> / <kbd>reboot</kbd> 等假路由未接入。</p>
</div>
<div class="card"><h2>LED / 链路说明 / 版本背景</h2>
<div class="kv"><span>FM/AM 链路</span><b>TEF6686 模拟直出 → 功放前混音</b></div>
<div class="kv"><span>网络链路</span><b>HTTP/ICY/HLS → ESP32-audioI2S → I2S → CS4345</b></div>
<div class="kv"><span>静音同步</span><b>GPIO45 功放 MUTE + TEF AUDIO_Set_Mute + 解码静音</b></div>
<div class="kv"><span>电池 / 状态栏</span><b>GPIO3 ADC1_CH2 分压 2.00 · 校准 1.000（§8.46）</b></div>
<details><summary>历轮改动（8.48 图标 / 8.49 呼吸 / 8.50 RDS / 8.51 A 正向 / 8.52 徽章同色 / 8.53 息屏 / 8.54 三色 / 8.55 四分页 / 8.56 七页模板 / 8.58 纯 AP / 8.59 浏览器播放 / 8.60 休眠与定时广播）</summary>
<p class="muted">各章节依次叠加，详见 README；8.55 曾精简为四分页，8.56 起按用户模板改为七页并全部对接屏上真实功能。★本版 §8.61 只做精简，不改功能★。</p>
</details>
</div>
</section>
</main>
<div id="msg"></div>
<script>
/* ================= §8.56：全部走固件真实 /api/* ================= */
const $=id=>document.getElementById(id), v=id=>$(id).value;
function msg(t){const m=$('msg');m.textContent=t;m.style.display='block';clearTimeout(m.t);m.t=setTimeout(()=>m.style.display='none',2600)}
function get(u){return fetch(u).then(r=>r.json())}
function post(u){return fetch(u,{method:'POST'}).then(r=>r.json())}
function postText(u,body){return fetch(u,{method:'POST',headers:{'Content-Type':'text/plain;charset=UTF-8'},body:body}).then(r=>r.json())}
function esc(s){return String(s==null?'':s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]))}
function set(id,t){const e=$(id);if(e)e.textContent=t}
function cmd(c,val){
let u='/api/cmd?cmd='+encodeURIComponent(c)+(val===undefined?'':'&val='+encodeURIComponent(val));
return get(u).then(j=>{
let t=(j.ok?'✓ ':'✗ ')+c+' '+(val===undefined?'':val)+(j.report?' · '+j.report:'');
msg(t);set('lastcmd',t);load();
}).catch(e=>msg('错误 '+e));
}
function api(u,cb){return fetch(u).then(r=>r.text()).then(t=>{msg(u.split('?')[0]+' → OK');if(cb)cb(t);load()}).catch(e=>msg('错误 '+e))}
function dl(u,n){fetch(u).then(r=>r.blob()).then(b=>{const a=document.createElement('a');a.href=URL.createObjectURL(b);a.download=n;a.click();URL.revokeObjectURL(a.href)})}
function upCsv(u,id,resid){
const t=v(id);if(!t.trim()){msg('CSV 内容为空');return;}
postText(u,t).then(j=>{
msg((j.ok?'✓ ':'✗ ')+(j.report||'导入完成'));
if(resid==='fmresult')fmResult(j);if(resid==='stresult')stResult(j);
loadLists();
}).catch(e=>msg('导入失败 '+e));
}
function dlTemplate(){
/* ★§8.57：模板示例换成出厂默认清单的前 2 台，可直接对照导入★ */
const t='name,url\r\n古典音乐,http://icecast.omroep.nl/radio4-bb-mp3\r\nCNR中国之声,http://ngcdn001.cnr.cn/live/zgzs/index.m3u8\r\n';
const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([t],{type:'text/csv;charset=utf-8'}));a.download='stations_template.csv';a.click();
}
function dlFmTemplate(){
const t='freq,name\r\n101.10,中央 音乐之声\r\n98.00,交通 音乐台\r\n';
const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([t],{type:'text/csv;charset=utf-8'}));a.download='fm_presets_template.csv';a.click();
}
/* ---- 网络电台 CSV 文件：选择 / 拖拽 → FileReader → 真实 /api/stations/import ---- */
let sfileObj=null;
function pickStationFile(f){
if(!f)return;
if(f.size>30720){msg('文件超过 30KB 上限（30720 字节）');return;}
sfileObj=f;$('sfileinfo').textContent=f.name+' · '+(f.size/1024).toFixed(1)+' KB · 点击「上传并导入」';
$('sdrop').classList.add('over');
}
$('sfile').onchange=e=>pickStationFile(e.target.files[0]);
(function(){const d=$('sdrop');
d.ondragover=e=>{e.preventDefault();d.classList.add('over')};
d.ondragleave=e=>{e.preventDefault();d.classList.remove('over')};
d.ondrop=e=>{e.preventDefault();d.classList.remove('over');pickStationFile(e.dataTransfer.files[0])};})();
function uploadStationCsv(){
if(!sfileObj){msg('请先选择 .csv 文件');return;}
const mode=v('smode'),rd=new FileReader();
rd.onload=()=>{
const body=String(rd.result||'');
const doImport=()=>postText('/api/stations/import',body).then(j=>{
msg((j.ok?'✓ ':'✗ ')+(j.report||'导入完成')+(mode==='replace'?'（覆盖）':'（追加）'));stResult(j);loadLists();
}).catch(e=>msg('导入失败 '+e));
if(mode==='replace')post('/api/stations/clear').then(doImport).catch(e=>msg('清空失败 '+e));
else doImport();
};
rd.onerror=()=>msg('文件读取失败');rd.readAsText(sfileObj,'UTF-8');
}
/* ---- nav 七页切换（模板原逻辑，加 localStorage 记忆） ---- */
function showPage(n){
document.querySelectorAll('#nav button').forEach(x=>x.classList.toggle('on',+x.dataset.p===n));
document.querySelectorAll('main section').forEach(x=>x.classList.toggle('on',x.id==='p'+n));
try{localStorage.setItem('triradio_page',n);}catch(e){}
}
document.querySelectorAll('#nav button').forEach(b=>b.onclick=()=>{showPage(+b.dataset.p);window.scrollTo(0,0)});
(function(){let n=null;try{n=+localStorage.getItem('triradio_page');}catch(e){}
if(n>=0&&n<=6)showPage(n);})();
/* ---- FM 预置台（§8.33） ---- */
function fmResult(j){set('fmresult',(j.ok?'✓ ':'✗ ')+(j.report||'—'));if(j.count!==undefined)fmInfo(j);}
function fmInfo(j){if(j&&j.count!==undefined){set('fminfo',j.count+' 台 · '+j.bytes+'/'+j.maxBytes+' 字节');
set('fmstorage',(j.storage||'')+(j.saved===false?' · 未落盘':(j.verified===true?' · 已回读校验':'') ));return;}
get('/api/fm/info').then(fmInfo).catch(()=>{});}
function fmScan(mode){post('/api/fm/scan?mode='+encodeURIComponent(mode)).then(j=>{fmResult(j);loadLists();}).catch(e=>msg('搜台失败 '+e))}
function addPreset(){const f=v('pfreq').trim(),n=v('pname').trim();
if(!f){msg('频率不能为空');return;}
post('/api/fm/add?freq='+encodeURIComponent(f)+'&name='+encodeURIComponent(n)).then(j=>{
fmResult(j);if(j.ok){$('pfreq').value='';$('pname').value='';}loadLists();}).catch(e=>msg('添加失败 '+e));}
function renameP(i){post('/api/fm/rename?idx='+(i+1)+'&name='+encodeURIComponent(v('pn'+i))).then(j=>{fmResult(j);loadLists()})}
function setPfreq(i){post('/api/fm/setfreq?idx='+(i+1)+'&freq='+encodeURIComponent(v('pf'+i))).then(j=>{fmResult(j);loadLists()})}
function tuneP(i){cmd('fmpreset',String(i+1))}
function delP(i){if(!confirm('删除第 '+(i+1)+' 台？'))return;post('/api/fm/remove?idx='+(i+1)).then(j=>{fmResult(j);loadLists()})}
function renderPresets(a){
const tbody=$('presets');if(!tbody)return;tbody.innerHTML='';
if(!a||!a.length){tbody.innerHTML='<tr><td colspan="4" class="muted">暂无存台 · 屏上 FM 页长按 A 或点「全局搜台并保存」</td></tr>';return;}
a.forEach((p,i)=>{
const tr=document.createElement('tr');
tr.innerHTML='<td>'+(i+1)+'</td><td><input id="pn'+i+'" value="'+esc(p.name)+'"></td>'+
'<td><input id="pf'+i+'" value="'+esc(p.freq)+'" style="width:100px"></td>'+
'<td><button class="mini" onclick="renameP('+i+')">改名</button> <button class="mini" onclick="setPfreq('+i+')">改频率</button> '+
'<button class="mini" onclick="tuneP('+i+')">收听</button> <button class="mini del" onclick="delP('+i+')">删除</button></td>';
tbody.appendChild(tr);
});
}
/* ---- 网络电台列表 ---- */
function stResult(j){set('stresult',(j.ok?'✓ ':'✗ ')+(j.report||'—'));if(j.count!==undefined)stInfo(j);}
function stInfo(j){if(j&&j.count!==undefined){set('stinfo',j.count+' 台 · '+j.bytes+'/'+j.maxBytes+' 字节');
set('ststorage',(j.storage||'')+(j.saved===false?' · 未落盘':(j.verified===true?' · 已回读校验':'')));return;}
get('/api/stations/info').then(stInfo).catch(()=>{});}
function addStation(){const n=v('sname').trim(),u=v('surl').trim();
if(!u){msg('URL 不能为空');return;}
post('/api/stations/add?name='+encodeURIComponent(n)+'&url='+encodeURIComponent(u)).then(j=>{
stResult(j);if(j.ok){$('sname').value='';$('surl').value='';}loadLists();}).catch(e=>msg('添加失败 '+e));}
/* ==========================================================================
* ★§8.59 浏览器流媒体播放★
* --------------------------------------------------------------------------
* 两条独立链路，绝不混为一谈：
*   设备播放   playStation(i) → /api/cmd?cmd=play&val=N → ESP32-audioI2S
*              → I2S → CS4345 → 功放 → 设备喇叭（原有，一字未改）
*   浏览器播放 playWeb(i)     → <audio src=清单里的真实 URL>
*              → 手机/电脑自己的扬声器/耳机（本轮新增）
*
* ★零新增固件路由★：URL 来自现有 /api/stations 真实返回的 url 字段，
* 浏览器自己连上游流，不经过 ESP32、不占 MCU / PSRAM / I2S，也不影响
* 每秒一次的 /api/status 刷新。演示模板里没有也不该有「流转发 / 代理」这类
* 假接口 —— 设备代理会同步阻塞 Arduino WebServer，把 LVGL / 编码器 /
* 状态刷新全部卡死，而且纯 AP 配网态下设备本身没外网也拉不到流。
* ========================================================================== */
/*@PURE-START*/
var HLS_CDN='https://cdn.jsdelivr.net/npm/hls.js@1.5.20/dist/hls.min.js';
function isHlsUrl(u){return /\.m3u8(?:[?#]|$)/i.test(String(u||''));}
function isHttpUrl(u){return /^https?:\/\//i.test(String(u||''));}
function streamKind(u){
if(!isHttpUrl(u))return '无效 URL';
if(isHlsUrl(u))return 'HLS .m3u8';
if(/\.(mp3|aac|ogg|m4a|flac|wav)(?:[?#]|$)/i.test(String(u)))return '音频文件';
return 'ICY / 直链';
}
/* 纯判定：nativeHls=Safari 原生能力，hlsJs=页面是否已拿到 Hls 构造器。
* 返回 audio / native-hls / hlsjs / unsupported / invalid，node 可直接回归。 */
function browserPlayMode(u,nativeHls,hlsJs){
if(!isHttpUrl(u))return 'invalid';
if(!isHlsUrl(u))return 'audio';
if(nativeHls)return 'native-hls';
if(hlsJs)return 'hlsjs';
return 'unsupported';
}
/* ★§8.62 网络电台列表收纳★：默认只显示前 5 条，展开后全部。
* 收纳时★当前设备台 / 浏览器台始终额外可见★，避免「正在播的那台被藏起来」。
* 返回真实索引数组（0-based），播放 / 删除 / 节目表一律用真实台号，不受显示过滤影响。 */
var ST_FOLD_N=5;
function stVisibleIndices(n,expanded,webIdx,devIdx){
if(n<=0)return [];
if(expanded||n<=ST_FOLD_N){var all=[];for(var i=0;i<n;i++)all.push(i);return all;}
var v=[];for(var j=0;j<ST_FOLD_N&&j<n;j++)v.push(j);
[webIdx,devIdx].forEach(function(k){if(k>=ST_FOLD_N&&k<n&&v.indexOf(k)<0)v.push(k);});
v.sort(function(a,b){return a-b;});return v;
}
function stFoldCount(n,shown){return Math.max(0,n-shown);}
/*@PURE-END*/
var s_webList=[], s_webIdx=-1, s_devIdx=-1, s_webPlaying=false, s_hls=null, s_tearing=false,
 s_stExpanded=false;
function webState(t,cls){const e=$('webState');if(e){e.textContent=t;e.className='ps'+(cls?' '+cls:'');}}
function webFail(t){webState('✕ '+t,'warn');s_webPlaying=false;}
function webTeardown(){
const a=$('webAudio');if(!a)return;
s_tearing=true;
try{a.pause();}catch(e){}
if(s_hls){try{s_hls.destroy();}catch(e){} s_hls=null;}
try{a.removeAttribute('src');a.load();}catch(e){}
s_tearing=false;
}
function loadHlsJs(cb){
if(window.Hls){cb(!!(window.Hls.isSupported&&window.Hls.isSupported()));return;}
const sc=document.createElement('script');sc.src=HLS_CDN;sc.async=true;
sc.onload=function(){cb(!!(window.Hls&&window.Hls.isSupported&&window.Hls.isSupported()));};
sc.onerror=function(){cb(false);};
document.head.appendChild(sc);
}
function attachHls(url,a){
try{
s_hls=new Hls({enableWorker:false,lowLatencyMode:false});
s_hls.loadSource(url);s_hls.attachMedia(a);
s_hls.on(Hls.Events.MANIFEST_PARSED,function(){webState('● HLS 已解析 · 正在播放（hls.js）','ok');a.play().catch(function(e){webFail('HLS 播放被拒绝：'+(e&&e.message?e.message:'')+' · 可点「▶ 设备」听喇叭');});});
s_hls.on(Hls.Events.ERROR,function(ev,d){
if(d&&d.fatal)webFail('HLS 分片拉取失败（多为上游未开放跨域 CORS / token 过期 / 流失效）。桌面 Chrome 的 hls.js 走 fetch 会受 CORS 限制；请点「▶ 设备」用喇叭听，或换 Safari。');
});
}catch(e){webFail('hls.js 初始化失败：'+(e&&e.message?e.message:'')+' · 请点「▶ 设备」听喇叭');}
}
function playWeb(i){
const a=$('webAudio');if(!a)return;
if(!s_webList.length){webState('清单为空 · 请先导入 CSV','warn');return;}
if(i<0||i>=s_webList.length)i=0;
const st=s_webList[i];
webTeardown();
s_webIdx=i;s_webPlaying=false;
set('webNow','♫ '+st.name);
set('webUrl',st.url);
set('webBrNow',st.name+' · '+streamKind(st.url));
const native=!!(a.canPlayType&&a.canPlayType('application/vnd.apple.mpegurl'));
const mode=browserPlayMode(st.url,native,!!window.Hls);
webState('准备中 · '+streamKind(st.url)+' · 方式 '+mode,'');
if(mode==='invalid'){webFail('URL 必须以 http:// 或 https:// 开头，请在 WEB 里改这一台的 URL');}
else if(mode==='audio'||mode==='native-hls'){
a.src=st.url;
const pr=a.play();
if(pr&&pr.catch)pr.catch(function(e){webFail('浏览器无法播放该流（ICY 非标准响应 / 证书 / 流失效）：'+(e&&e.message?e.message:'')+' · 请点「▶ 设备」听喇叭');});
}else if(mode==='hlsjs'){attachHls(st.url,a);}
else{webState('HLS · 正在加载 hls.js …','');loadHlsJs(function(ok){
if(ok)attachHls(st.url,a);
else webFail('HLS 无法在浏览器播放：hls.js 未加载（纯 AP 配网态 / 无外网）或浏览器不支持 MSE。请点「▶ 设备」用喇叭听，或切到「保持」后重试。');
});}
renderStations(s_webList);stRevealRow(i);
}
function stopWeb(){
webTeardown();s_webIdx=-1;s_webPlaying=false;
set('webNow','未选择电台');set('webUrl','—');set('webBrNow','—');
webState('已停止 · 浏览器不再连上游流','');
renderStations(s_webList);
}
function webStep(d){
if(!s_webList.length){webState('清单为空 · 请先导入 CSV','warn');return;}
const n=s_webList.length;
playWeb(s_webIdx<0?0:(s_webIdx+d+n)%n);
}
function syncWebToDevice(){
if(s_webIdx<0){msg('浏览器还没选台');return;}
playStation(s_webIdx);
msg('已把第 '+(s_webIdx+1)+' 台同步到设备喇叭');
}
function setWebVol(x){
const a=$('webAudio');if(a)a.volume=(+x)/100;
set('webVolV',x+'%');
}
function playStation(i){cmd('play',String(i+1));s_devIdx=i;renderStations(s_webList);stRevealRow(i);}
function delStation(i){if(!confirm('删除第 '+(i+1)+' 台？'))return;post('/api/stations/remove?idx='+(i+1)).then(j=>{stResult(j);loadLists()})}
function renderStations(a){
const tbody=$('stations');if(!tbody)return;
s_webList=a||[];
if(s_webIdx>=s_webList.length){ /* 清单被清空/缩短：只复位，不递归 stopWeb */
if(s_webIdx!==-1){webTeardown();s_webIdx=-1;s_webPlaying=false;set('webNow','未选择电台');set('webUrl','—');set('webBrNow','—');}
}
tbody.innerHTML='';set('scount',s_webList.length+' 台');
/* ★§8.62：默认收纳为 5 条，展开后全部；选中台始终额外可见★ */
const vis=stVisibleIndices(s_webList.length,s_stExpanded,s_webIdx,s_devIdx);
const hidden=stFoldCount(s_webList.length,vis.length);
const f=$('stfold'),fb=$('stfoldbtn');
if(f)f.textContent=s_stExpanded?('已展开全部 '+s_webList.length+' 台'):
  ('收纳为 '+Math.min(ST_FOLD_N,s_webList.length)+' 条'+(hidden?' · 另收纳 '+hidden+' 台':''));
if(fb)fb.textContent=s_stExpanded?'收起为 5 条':('滚动查看全部 '+s_webList.length+' 台');
if(!s_webList.length){tbody.innerHTML='<tr><td colspan="4" class="muted">列表为空 · 请导入 CSV 或单台增加</td></tr>';return;}
vis.forEach((i)=>{
const s=s_webList[i];
const tr=document.createElement('tr');tr.setAttribute('data-i',i);
if(i===s_webIdx)tr.className='webrow';else if(i===s_devIdx)tr.className='devrow';
tr.innerHTML='<td>'+(i+1)+'</td><td>'+esc(s.name)+'</td><td class="muted" style="word-break:break-all">'+esc(s.url)+'</td>'+
'<td><button class="mini" onclick="playStation('+i+')">▶ 设备</button> '+
'<button class="mini brw" onclick="playWeb('+i+')">▶ 浏览器</button> '+
'<button class="mini del" onclick="delStation('+i+')">删除</button></td>';
tbody.appendChild(tr);
});
/* 折叠提示行：说明被收纳的范围 + 一键展开；展开态给一键收起 */
if(hidden>0){
const tr=document.createElement('tr');
tr.innerHTML='<td colspan="4" class="muted">… 已收纳 '+hidden+' 台（第 '+(ST_FOLD_N+1)+'–'+s_webList.length+' 台）· '+
'<button class="mini pri" onclick="stToggleFold()">滚动查看全部 '+s_webList.length+' 台</button> '+
'· 播放 / 删除 / 导入导出仍对全部台生效</td>';
tbody.appendChild(tr);
}else if(s_stExpanded&&s_webList.length>ST_FOLD_N){
const tr=document.createElement('tr');
tr.innerHTML='<td colspan="4" class="muted">已展开全部 '+s_webList.length+' 台 · <b>右侧滚动条查看</b> · '+
'<button class="mini" onclick="stToggleFold()">收起为 5 条</button></td>';
tbody.appendChild(tr);
}
}
function stToggleFold(){s_stExpanded=!s_stExpanded;renderStations(s_webList);
const box=$('stscroll');if(box&&s_stExpanded)box.scrollTop=0;
/* 有选中台就自动滚入视野，避免展开后「正在播的那台在下面看不见」 */
if(s_webIdx>=0)stRevealRow(s_webIdx);else if(s_devIdx>=0)stRevealRow(s_devIdx);}
/* ★§8.63：把真实台号 i 那一行滚进右侧滚动容器的可视区（不动整页 scroll）★ */
function stRevealRow(i){
const box=$('stscroll');if(!box||i<0)return;
const row=box.querySelector('tr[data-i="'+i+'"]');if(!row)return;
const top=row.offsetTop,bot=top+row.offsetHeight;
if(top<box.scrollTop||bot>box.scrollTop+box.clientHeight)
box.scrollTop=Math.max(0,top-box.clientHeight/2+row.offsetHeight/2);
}
/* 原生 audio 事件 → 状态条 / header 常驻条（不新增任何接口） */
(function(){
const a=$('webAudio');if(!a)return;
a.volume=0.8;
a.addEventListener('playing',function(){s_webPlaying=true;webState('● 浏览器播放中 · '+(s_webIdx>=0&&s_webList[s_webIdx]?s_webList[s_webIdx].name:'')+' · 声音来自手机/电脑','ok');});
a.addEventListener('waiting',function(){webState('◌ 缓冲中 …','');});
a.addEventListener('pause',function(){if(s_tearing)return;s_webPlaying=false;if(s_webIdx>=0)webState('⏸ 已暂停 · '+(s_webList[s_webIdx]?s_webList[s_webIdx].name:''),'');});
a.addEventListener('error',function(){if(s_tearing||s_webIdx<0)return;webFail('浏览器解码 / 连接失败（跨域、证书、ICY 非标准响应或流已失效）。请点「▶ 设备」用喇叭听。');});
})();
/* ---- WiFi 配网 ---- */
function scanWifi(){get('/api/wifi/scan').then(a=>{
let h='<option value="">-- 选择 --</option>';(a||[]).forEach(x=>h+='<option value="'+esc(x.ssid)+'">'+esc(x.ssid)+' ('+x.rssi+' dBm)'+(x.enc?' 🔒':'')+'</option>');
$('ssid').innerHTML=h;set('scaninfo','共扫描到 '+(a?a.length:0)+' 个信号');
}).catch(e=>msg('扫描失败 '+e))}
function saveWifi(){
const ss=v('ssid')||v('ssidManual'),pa=v('wpass'),mo=v('wifimode');
if(!ss){msg('请选择或输入 SSID');return;}
get('/api/wifi/save?ssid='+encodeURIComponent(ss)+'&pass='+encodeURIComponent(pa)).then(j=>{
/* ★§8.58：纯 AP 配网态保存只写 NVS，不启 STA★ */
msg(j.ok?(j.apOnly?'已保存 '+ss+' 到 NVS · 仍留在纯 AP 配网态（STA 关闭）；切到「保持/收音」后才连接':'已保存 '+ss+'，正在重连'):'保存失败');
if(j.note)set('scaninfo',j.note);
cmd('wifimode',mo);
}).catch(e=>msg('保存失败 '+e));
}
/* ---- 设置 ---- */
function saveSettings(){
const u='/api/settings?bright='+encodeURIComponent(v('bri'))+'&fmstep='+encodeURIComponent(v('fmstep'))+
'&amstep='+encodeURIComponent(v('amstep'))+'&enca='+encodeURIComponent(v('adir'))+'&encb='+encodeURIComponent(v('bdir'))+
'&wifimode='+encodeURIComponent(v('wmode'))+'&tz='+encodeURIComponent(v('tz'))+
'&batdiv='+encodeURIComponent(v('batdiv'))+'&batcal='+encodeURIComponent(v('batcal'));
api(u);
}
function applySettings(j){
if(!j)return;
if(j.brightness!==undefined){$('bri').value=j.brightness;set('briv',j.brightness+'%')}
if(j.fmStep!==undefined)$('fmstep').value=j.fmStep;
if(j.amStep&&j.amStep.length)$('amstep').value=j.amStep[0];
if(j.encAReverse!==undefined)$('adir').value=j.encAReverse?'1':'0';
if(j.encBReverse!==undefined)$('bdir').value=j.encBReverse?'1':'0';
if(j.wifiMode!==undefined)$('wmode').value=({'收音':'radio','保持':'keep','热点':'ap'})[j.wifiMode]||'keep';
if(j.tz!==undefined)$('tz').value=j.tz;
}
/* ---- /api/audio 与 TEF 诊断 ---- */
function audioDiag(){set('audioinfo','读取中…');get('/api/audio').then(j=>{
const L=['判定：'+j.verdict,'静音='+(j.muted?'★开★':'关')+'  音量='+j.volume+'/100  曲线='+j.curve+'  gain='+j.gain+'  TEF='+j.tefDb+'dB / I2S='+j.i2sSteps,
'GPIO45='+j.gpio45+'（工作应为 '+j.workLevel+'）  极性='+(j.muteInvert?'反转':'默认')+'  模式='+j.mode,
'TEF present='+j.tefPresent+' initOk='+j.tefInitOk+' active='+j.tefActive+' softMute='+j.tefSoftMute,
'NET wantPlay='+j.netWantPlay+' userMute='+j.netUserMuted+' preroll='+j.netPrerollMute+' outMute='+j.netOutputMuted+' 台数='+j.stationCount];
if(j.warn)L.push('提示：'+j.warn);
set('audioinfo',L.join('\n'));set('audioverdict',j.verdict);
}).catch(e=>msg('读取失败 '+e))}
function tefdiag(){set('tefinfo','读取中…');get('/api/tefdiag').then(j=>set('tefinfo',JSON.stringify(j,null,2))).catch(e=>msg('读取失败 '+e))}
/* ---- 每秒状态：header 常驻条 + 状态页所有回显 ---- */
function load(){get('/api/status').then(j=>{
const unit=j.mode==='FM 调频'?'MHz':(j.mode==='AM 调幅'?'kHz':'');
const modeCls=j.mode==='AM 调幅'?'am':(j.mode==='网络电台'?'net':'fm');
const tri=(j.wifiTriBreath===true);
const cname={cyan:'青',orange:'橙',purple:'紫'}[j.wifiApColorName]||'—';
const hs='<b class="'+modeCls+'">'+esc(j.mode)+'</b><b>'+esc(j.freq)+' '+unit+'</b><b>音量 '+(j.volumeText||j.volume)+'</b>'+
'<b>电池 '+(j.batPct<0?'--':j.batPct+'%')+'</b><b>'+(j.wifiConnected?'WiFi 已连接 '+j.rssi:'WiFi 离线')+'</b>'+
'<b>'+(tri?'★热点三色呼吸 '+cname+'★':(j.wifiMotion==='breath'?'呼吸':'图标常亮'))+'</b>'+
'<b>'+(j.wifiApOnly?'★纯AP配网★':(j.wifiIfMode||'STA'))+'</b>'+
'<b>'+(s_webPlaying?'♫ 浏览器 '+(s_webIdx>=0&&s_webList[s_webIdx]?esc(s_webList[s_webIdx].name):'播放中'):'浏览器 未播放')+'</b>'+
'<b>'+esc(j.screenOffLabel||'常亮')+(j.screenActive?' · 已息屏':'')+'</b>'+
'<b>'+(j.sleepActive?'★已休眠★':esc(j.sleepLabel||'不休眠'))+'</b>'+
'<b>'+(j.bcastEnabled?('定时广播 '+esc(j.bcastTime||'')):'定时广播 未启用')+'</b>'+
'<b>'+esc(j.clock||'')+'</b>';
const he=$('hstate');if(he)he.innerHTML=hs;
set('state','');
const st=$('state');if(st)st.innerHTML='<span class="tag">'+esc(j.mode)+'</span> 频率 <b>'+esc(j.freq)+'</b> '+unit+
' · RDS: '+esc(j.rds||j.netTitle||'--------')+' · 信号 '+(j.signal||0)+' dBμV · 电量 '+(j.batPct<0?'--':j.batPct+'%')+
' · WiFi '+(j.wifiConnected?'<span class="ok">已连接</span>':'<span class="muted">离线</span>')+' · '+esc(j.ip||'')+' '+esc(j.clock||'');
set('mode',(j.mode||'—')+' · '+(j.freq||'—')+' '+unit);
set('band',(j.band||'—')+' · '+(j.step||'—')+' kHz');
set('sig',(j.signal||0)+' dBμV · '+(j.stereo?'ST':'MONO'));
set('vol',(j.volumeText||j.volume)+' · '+(j.muted?'已静音':'未静音'));
set('bat',(j.batPct<0?'未接 / --':j.batPct+'% · '+j.batVolt+'V')+' · raw '+j.batRaw+' · '+j.batLevel+' · 分压 '+j.batDiv+' 校准 '+j.batCal);
set('wifi',(j.wifiMode||'—')+' · '+(j.wifiConnected?'已连接 '+j.rssi:'离线'));
set('wifimotion',(tri?'热点模式 · ★三色呼吸★':'连接后 · 常亮')+' · opa '+(j.wifiIconOpa||255)+'/255'+
(tri?' · 当前 '+cname+'（'+(j.wifiApColorIndex!==undefined?j.wifiApColorIndex:'—')+'/3）':''));
set('wifiiconcolor',(j.wifiIconColor||'#8FA3C0')+(tri?' · 热点三色 '+cname:' · 徽章 '+(j.badgeColor||'—'))+(j.wifiSignal==='weak'?' · ★信号偏弱★':''));
set('ip',(j.ip||'—')+' · '+(j.clock||'—'));
set('rds',j.rds||j.netTitle||'—');
set('rdswait',(j.rdsWaitShow===false?'右段留空（§8.36）':'完整显示「等待电台信息」')+' · rds='+JSON.stringify(j.rds||''));
const lab=j.screenOffLabel||'常亮',sAct=j.screenActive?'★已息屏★':'亮屏';
const rem=(j.screenOffSec>0&&!j.screenActive&&j.screenRemainMs!==undefined)?' · '+(j.screenRemainMs/1000).toFixed(1)+'s 后息屏':'';
set('scrstate',lab+' · '+sAct+rem);set('scrdetail',lab+' · '+sAct+rem+' · 空闲 '+Math.round((j.screenIdleMs||0)/1000)+'s');
/* ★§8.60 休眠 / 定时广播：状态卡 + 定时页 + header 每秒回显★ */
const slp=(j.sleepLabel||'不休眠'),slAct=j.sleepActive?'★已休眠★':'未休眠';
const slrem=(j.sleepSec>0&&!j.sleepActive&&j.sleepRemainMs!==undefined)?' · '+(j.sleepRemainMs/1000).toFixed(1)+'s 后休眠':'';
set('sleepstate',slp+' · '+slAct+slrem);
set('sleepstate2',slp+' · '+slAct+slrem);
set('sleepdetail',slp+' · '+slAct+slrem+' · 空闲 '+Math.round((j.sleepIdleMs||0)/1000)+'s');
const bl=j.bcastLabel||'未启用';
set('bcaststate',bl);set('bcaststate2',bl);
set('bcastfire',(j.bcastLastFired||'未触发')+' · 累计 '+(j.bcastFireCount||0)+' 次 · '+
(j.bcastTimeSynced?'RTC 已对时':'★未对时（纯 AP 配网态不触发）★'));
bcastFill();
if(!s_bcastLoaded && !s_bcastDirty && j.bcastTime!==undefined){
$('bcastEn').value=j.bcastEnabled?'1':'0';$('bcastTime').value=j.bcastTime;
$('bcastSrc').value=(j.bcastSource==='FM 调频'?'fm':(j.bcastSource==='AM 调幅'?'am':'net'));
$('bcastFreq').value=(j.bcastSource==='FM 调频')?(j.bcastFreqKhz/1000).toFixed(2):String(j.bcastFreqKhz);
$('bcastNet').value=String(j.bcastNetIndex||1);
bcastSrcChange();s_bcastLoaded=true;
}
set('volcurv',(j.volCurveName||'—')+'（'+(j.volCurve!==undefined?j.volCurve:'—')+'）· 屏显 '+(j.volumeText||'—')+' → 等效增益 '+(j.volumeGain||'—')+'/100');
set('volcurv2',(j.volCurveName||'—')+' · 等效增益 '+(j.volumeGain||'—')+'/100');
const li='目标 '+(j.volumeTargetDb!==undefined?(j.volumeTargetDb>0?'+':'')+j.volumeTargetDb:'—')+' dB · TEF '+(j.volumeDb!==undefined?(j.volumeDb>0?'+':'')+j.volumeDb:'—')+' dB · 网络 gain '+(j.volumeGain||'—')+'/100 · FM衰减 '+(j.fmAttenDb||0)+' dB';
set('levelinfo',li);set('levelinfo2',li);set('levelatten',(j.fmAttenDb||0)+' dB');set('voldb',(j.volumeDb!==undefined?j.volumeDb:'—')+' dB');
set('bufinfo',(j.netBuffer||0)+'% · '+Math.round((j.netBitrate||0)/1000)+' kbps · '+(j.netCodec||'—'));
set('wifist',(j.wifiMode||'—')+' · '+(j.wifiConnected?'已连接 '+(j.rssi||0)+' dBm':'离线')+' · 生效 TX '+(j.wifiTxName||'—'));
set('wifist2',(j.wifiMode||'—')+' · 生效 TX '+(j.wifiTxName||'—')+' · 最后 status '+((j.wifiLastDropStatus===undefined||j.wifiLastDropStatus<0)?'—':j.wifiLastDropStatus));
set('wificnt','确认掉线 '+(j.wifiDrops||0)+' 次 · 兜底重连 '+(j.wifiReconnects||0)+' 次 · 连续失败 '+(j.wifiFailStreak||0)+' 次');
set('wificnt2','确认掉线 '+(j.wifiDrops||0)+' 次 · 兜底重连 '+(j.wifiReconnects||0)+' 次');
set('wifiup','在线 '+Math.round((j.wifiUpMs||0)/1000)+' s · 退避 '+Math.round((j.wifiBackoffMs||0)/1000)+' s');
set('wifiextra','扫描节流命中 '+(j.wifiScanThrottles||0)+' 次 · 接口 '+(j.wifiIfMode||'—')+
(j.wifiApOnly?' · ★纯 AP 配网（STA 关闭）★':' · 纯 STA')+' · 热点信道 '+(j.wifiApChannel||1));
set('wififace',(j.wifiIfMode||'—')+(j.wifiApOnly?' · 只发射热点 · 不连外部 WiFi · 不重连 · 不对时':' · 连接外部 WiFi'));
/* ★§8.59：/api/status 的 netIndex 是 0-based；stations_json 的 i 是 1-based★ */
const prevDev=s_devIdx;
s_devIdx=(j.netIndex!==undefined)?(+j.netIndex):-1;
/* ★§8.62：屏上 / 命令换台后，收纳态立刻把当前设备台显示出来（不等 3s loadLists）★ */
if(prevDev!==s_devIdx){if(!s_stExpanded)renderStations(s_webList);if(s_devIdx>=0)stRevealRow(s_devIdx);}
set('webDevNow',(s_devIdx>=0&&s_webList[s_devIdx])
? (s_webList[s_devIdx].name+' · 设备喇叭（第 '+(s_devIdx+1)+' 台）')
: (s_devIdx>=0?('第 '+(s_devIdx+1)+' 台 · 设备喇叭'):'—'));
set('netst',(j.netState||'—')+' · '+(j.netLastReason||'—')+' · 自动重连 '+(j.netAutoRec?'开':'关'));
set('netplay',Math.round((j.netPlayMs||0)/1000)+' s'+(j.netRecovering?' · 正在恢复':''));
set('netconn',(j.netConnects||0)+' 次 · 其中自动 '+(j.netAutoRetries||0)+' 次');
set('neterr','卡死 '+(j.netStalls||0)+' · eof '+(j.netEof||0)+' · 库错误 '+(j.netInfoErrors||0));
set('netwifi','暂停 '+(j.netWifiPauses||0)+' 次 · 恢复 '+(j.netWifiResumes||0)+' 次');
set('netback',Math.round((j.netBackoffMs||0)/1000)+' s · 连续失败 '+(j.netFailStreak||0)+' 次');
set('icytitle',j.netTitle||'—');
set('icycnt','收到 '+(j.icyRx||0)+' 次元数据 · 成功写入 '+(j.icyTitles||0)+' 次 · 来源 '+(j.icySource||'none'));
set('icylast',(j.icyEvent||'（无）')+' · 优先级 '+(j.icyPriority||0));set('icyraw',j.icyRaw||'（无）');
set('fmstatus',j.fmScanActive?('搜台中 '+((j.fmScanFreqKhz||75000)/1000).toFixed(2)+' MHz · '+(j.fmScanPct||0)+'% · 已收 '+(j.fmScanFound||0)+' 台'):
('空闲 · 共 '+(j.fmPresetCount||0)+' 台 · 限值 '+(j.fmScanThreshold||28)+' dBμV'));
$('qfreq').value=j.freqKhz||'';$('qvol').value=j.volume||0;set('qvolv',(j.volumeText||j.volume)+'');
}).catch(()=>{})}
/* ---- 3 秒一次：表格 / 设置 / 存储信息 ---- */
/* ★§8.60 定时广播表单：节目下拉来自 /api/stations 真实清单★ */
var s_bcastLoaded=false, s_bcastDirty=false;
function bcastSrcChange(){
const s=$('bcastSrc').value;
$('bcastFreqRow').style.display=(s==='net'?'none':'flex');
$('bcastNetRow').style.display=(s==='net'?'flex':'none');
$('bcastFreqHint').textContent=(s==='am')?'AM 填 kHz（如 900，范围 100–30000）':
'FM 填 MHz（如 98.50），也可直接填 kHz（如 98500）';
}
function bcastFill(){
const sel=$('bcastNet');if(!sel)return;
if(sel.dataset.n===String(s_webList.length))return;
sel.dataset.n=String(s_webList.length);
const keep=sel.value;sel.innerHTML='';
s_webList.forEach(function(st,i){
const o=document.createElement('option');o.value=String(i+1);
o.textContent=(i+1)+' · '+st.name;sel.appendChild(o);});
if(keep)sel.value=keep;
}
function bcastSave(){
const en=$('bcastEn').value,t=$('bcastTime').value||'07:30',s=$('bcastSrc').value;
let v=en+' '+t+' '+s+' ';
if(s==='net')v+=String(Number($('bcastNet').value)||1);
else v+=($('bcastFreq').value.trim()||(s==='fm'?'98500':'900'));
cmd('bcast',v);
s_bcastDirty=false;s_bcastLoaded=false;   /* 下一秒按设备新配置回填 */
}
function loadLists(){
get('/api/fm/presets').then(renderPresets).catch(()=>{});
get('/api/stations').then(renderStations).catch(()=>{});
get('/api/fm/info').then(fmInfo).catch(()=>{});
get('/api/stations/info').then(stInfo).catch(()=>{});
get('/api/settings').then(applySettings).catch(()=>{});
}
load();loadLists();setInterval(load,1000);setInterval(loadLists,3000);
</script></body></html>
)HTML";
