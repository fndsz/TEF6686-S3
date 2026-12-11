# TriRadio-S3 · 三模式收音机固件

**ESP32-S3 N16R8 + ST7789 320×240 横屏 + TEF6686 (F8602 V102) + CS4345 (4056H) + 双 EC11 + 后台 WEB**
FM 调频 / AM 调幅（长波 LW · 中波 MW · 短波 SW）/ 网络电台，LVGL 8.4 中文 MiSans 界面，Arduino IDE 一键编译。

| 链路 | 走向 |
|---|---|
| FM / AM | `天线 → TEF6686 → 模拟直出 → 功放前混音 → 功放 → 喇叭` |
| 网络电台 | `HTTP / ICY / HLS → WiFi → ESP32-audioI2S 解码 → I2S-TX → CS4345 → 模拟 → 功放前混音 → 功放` |
| 控制 | `TEF6686 ← I2C(GPIO6/5) ← ESP32-S3`；`双旋钮 → 三模式 / 调谐 / 音量 / 静音`；`浏览器 → /api/cmd → 同一状态机` |

**不含蓝牙**：固件不启用任何 Bluetooth / BLE / A2DP；`Audio::settings.BT_SOURCE` 保持默认 `false`，LVGL 与 esp_lcd 侧也未引入 BT 组件。

---

## 1. 目录结构

```
TriRadio-S3/                       ← Arduino IDE 直接打开这个文件夹
├── TriRadio-S3.ino                setup()/loop() 主入口
├── config.h                       全部 GPIO、频段、模式、Settings 结构（唯一改引脚的地方）
├── app_state.h / app_state.cpp    三模式状态机、命令入口 app_cmd()、1s 刷新
├── settings.h / settings.cpp      NVS(Preferences) 持久化 + 应用
├── display.h  / display.cpp       esp_lcd + spi_master/GDMA + LVGL 8.4 flush
├── ui.h       / ui.cpp            320×240 横屏主界面 + 设置页（绝对坐标）
├── ui_scroll.h                    ★「仅超宽才滚」通用滚动标签（两行独立缓存 / 宽高 / 模式，§8.30 · §8.32）★
├── fm_presets.h / fm_presets.cpp  ★FM 预置台：freq,name CSV / 改名 / 自动保存 / NVS 回读校验（§8.33）★
├── fm_scan.h   / fm_scan.cpp      ★FM 全频段非阻塞搜台状态机：逐点采样 → 局部峰 → 自动保存（§8.33）★
├── encoder.h  / encoder.cpp       双 EC11，1ms 正交轮询，★§8.37 按页面分派 + §8.38 AM 菜单★
├── am_menu.h  / am_menu.cpp       ★§8.38 AM 频率菜单 17 段表 / 范围钳位 / NVS★
├── tef6686.h  / tef6686.cpp       TEF6686 V102 真实 I2C 协议 + 补丁下载 + init 表 + 诊断
├── tef6686_patch_v102.h           Lithio V102 p2.09 固件补丁 2676B + LUT 34B
├── tef6686_init_v102.h            上电初始化命令表（含 9.216 MHz 参考时钟）
├── net_audio.h/ net_audio.cpp     ESP32-audioI2S → CS4345 Left-Justified + ★StreamTitle(m.msg) 解析/优先级/诊断★（§8.27）
├── stations.h / stations.cpp      ★节目表 CSV 管理：导入/导出/单台增删/一键清除 + 文件系统持久化（30K，台数不限，重启不丢）
├── wifi_mgr.h / wifi_mgr.cpp      三种连接策略 + SNTP + 配网搜索 + ★连接稳定性状态机（§8.31）★
├── web.h      / web.cpp           WebServer API（status / stations / ★fm/presets|import|export|rename|scan★ / cmd …）
├── web_page.h                     内嵌后台 WEB 控制台 HTML（★FM 预置台可编辑台名 + CSV 卡片，§8.33★）
├── lv_conf.h                      LVGL 8.4 完整配置（全部 LV_USE_* 显式定义；整份复制到 libraries 目录同级）
├── misans_16.c                    ★已生成★ 中文 MiSans 16px / 4bpp 灰度 LVGL 字体（4010 字形，GB2312 一级 3755 常用字；位图 486 KB，见 §8.25）
├── misans_16m.c                   ★已生成★ 模式标签页专用小号加粗字体（MiSans-Medium 等效，118 字形 / 8.1 KB 位图，见 §8.26）
├── tools/
│   ├── gen_misans_font.py         Python：重新生成主字库（默认 4bpp + common；MISANS_BPP / CHARSET / EXTRA，见 §8.22 / §8.25）
│   ├── gen_misans_medium.py       Python：重新生成加粗小字库（Medium 优先，无 TTF 时回退描边，见 §8.26）
│   ├── gen_bpp_compare.py         Python：生成 8bpp / 4bpp 画质对比图
│   ├── check_font.py              Python：校验两个字体文件的结构与覆盖（改字库后跑一次）
│   ├── partitions_4mb_app.csv     可选：16MB Flash / app0 4MB 分区表（§8.25 方案 B，需手动复制改名）
│   ├── gen_preview.py             Python：重新生成离线预览 HTML + Chromium 截图
│   └── fonts/MiSans-Regular.ttf   字体源（小米 MiSans，免费可商用）
├── preview/                       离线静态预览（HTML + PNG，与固件同源）
├── LITHIO_PATCH.md                FM 无声 / V102 补丁 / 日志逐行判读
├── NOISE.md                       ★ WiFi/USB 脉冲音：定位实验 + 电源/地整改 + 固件抑制
├── 修复说明.txt                   最近一轮替换清单与判读速查
└── README.md                     本文档
```

---

## 2. 硬件引脚（**与 `Sheet_20261101.png` 逐行一致**）

| 外设 | 信号 | GPIO | 备注 |
|---|---|---|---|
| ST7789 屏幕 | SCLK | **8** | SPI2_HOST，40 MHz |
| | MOSI | **4** | |
| | MISO | **18** | |
| | CS | **38** | |
| | DC | **16** | |
| | RST | **17** | |
| | BL（背光） | **9** | LEDC 5 kHz / 8 bit |
| 旋钮A 调谐 | CLK / DT / SW | **42 / 41 / 40** | EC11，INPUT_PULLUP |
| 旋钮B 音量 | CLK / DT / SW | **10 / 11 / 12** | EC11，INPUT_PULLUP |
| I2C（TEF6686 控制） | SDA / SCL | **6 / 5** | 100 kHz，Addr `0x64` |
| I2S-TX → CS4345 | BCK | **2** | |
| | WS/LRCK | **43** | |
| | DOUT/SDIN | **1** | |
| | MCLK | **44** | 见 §7 |
| 功放静音 | MUTE | **45** | 低电平静音 / 高电平工作，见 §8.7 |

板上晶振 **9.216 MHz**（`config.h: TEF_REF_CLOCK_HZ`）：9.216 MHz = 192 × 48 kHz，供 TEF6686 / 外部 MCLK 用；44.1 kHz 网络流由 ESP32 内部重采样，不依赖外部晶振分频。

---

## 3. Arduino IDE 配置

**工具 → 板卡 → ESP32S3 Dev Module**，逐项设置：

| 项 | 值 |
|---|---|
| Board | `ESP32S3 Dev Module` |
| CPU Frequency | `240 MHz (WiFi)` |
| Flash Size | `16MB (128Mb)` |
| Partition Scheme | `Huge APP (3MB No OTA/1MB SPIFFS)` 或 `16M Flash (3MB APP/9.9MB FATFS)` —— **两种的 app0 都是 3MB**。当前 4bpp 字库常量约 0.5 MB，编译约 2.93 MB / 3.00 MB（93%）；若换回 8bpp 会超到 108%，见 §8.25 |
| PSRAM | **`OPI PSRAM`** ← N16R8 的 8MB 必须打开 |
| USB CDC On Boot | `Enabled`（用 USB 口看串口日志；用 UART0 也可关） |
| Upload Speed | `921600` |
| Arduino Core | **arduino-esp32 3.0.x 及以上**（audioI2S 3.x 强制要求 `ESP_ARDUINO_VERSION_MAJOR >= 3`） |

**依赖库（库管理器 / 手动放入 `~/Documents/Arduino/libraries/`）：**

| 库 | 版本 | 用途 |
|---|---|---|
| `lvgl` | **8.4.0** | UI（不要用 9.x，API 不兼容） |
| `ESP32-audioI2S` | **3.x（最新 master）** | HTTP/ICY/HLS 解码 + I2S 输出 |
| `ESP32Async/AsyncTCP` 等 | 本工程**不需要** | 用的是标准 `WebServer.h` |

> **`lv_conf.h` 必须整份复制**：把工程里的 `lv_conf.h` 覆盖到 `~/Documents/Arduino/libraries/lv_conf.h`（**与 `lvgl/` 文件夹同级，不是放进 lvgl 里面**）。不要只挑几项合并——`lv_conf_internal.h` 会把「未定义」的 `LV_USE_*` 宏补成默认 1，本文件按 v8.4 官方模板把全部 92 个 `LV_USE_*` 显式定义，就是为了杜绝隐式默认值带来的依赖冲突。
>
> 关键项：`LV_COLOR_DEPTH 16`、`LV_TICK_CUSTOM 1`（`Arduino.h` + `millis()`）、`LV_FONT_FMT_TXT_LARGE 0`、`LV_USE_FONT_COMPRESSED 0`、`LV_FONT_MONTSERRAT_14/16/20/32/48 = 1`（大号频率数字用）。中文由 `misans_16.c` 提供，**不在 LVGL 内置字体里**。`LV_FONT_FMT_TXT_LARGE 0` 时 `bitmap_index` 是 20-bit（位图 <1 MB），当前 4bpp 字库位图 485,617 B 安全在限内；切回 8bpp 是 970,413 B 也刚好在限内。详见 §8.22 / §8.25。
>
> **首次编译会比以前慢**：`misans_16.c` 现在约 2.62 MB 文本（4010 个 4bpp 字形数组），Arduino IDE 编译这个大数组通常要 1–2 分钟，属正常，不是卡死。后续增量编译不会每次全量重来。
>
> 若你用的是旧版/自改过的 `lv_conf.h`，请直接替换成随包版本再编译；只改 `LV_USE_IMG` / `LV_USE_TEXTAREA` / `LV_USE_ARC` 会漏掉 `LV_USE_ANIMIMG` / `LV_USE_SPINBOX` / `LV_USE_SPINNER` 这三个默认为 1 的控件，仍会报 `#error`（见 §8.8）。

**编译上传**：打开 `TriRadio-S3/TriRadio-S3.ino` → 验证 → 上传。首次开机若没配过 WiFi，默认「收音」策略会在 FM/AM 下短暂连 WiFi 对时；想直接进配网，把设置页「WiFi 模式」切到**热点**，手机连 **`SZ_Radio`（免密码，开放网络）**，浏览器**优先打开 `http://192.168.4.1`**（不依赖 mDNS）；`http://sziradio-s3.local/` 需客户端支持 mDNS（Windows 通常要装 Bonjour），纯热点模式下也能用但 IP 最稳。串口会打印这两个地址。热点名/密码/域名见 §8.29，旧 `TriRadio-S3` + `12345678` + `triradio-s3.local` 已全部弃用。

---

## 4. 三模式与旋钮

| 模式 | 旋钮A 旋转 | 旋钮A 单击 | 旋钮A 双击 | 旋钮A 长按 | 旋钮B 旋转 | 旋钮B 短按 | 旋钮B 长按 |
|---|---|---|---|---|---|---|---|
| **FM 调频** | ±100 kHz（可设 50/100/200） | ★循环切换已保存频率★ | ★切到 AM 调幅★ | ★全频段搜台并自动保存★ | 音量 0–100，100 = **MAX** | 静音/解除 | ★**不进设置页**★（轻提示，见 §8.28） |
| **AM 调幅** | ±步进（菜单段内回绕） | ★短波→中波→长波 循环★（菜单关闭时） | ★切到网络电台★ | ★**弹出 17 段频率菜单**★ | 音量 0–100，100 = **MAX** | 静音/解除（菜单内 = 取消） | 同上（菜单内 = 取消） |
| **网络电台** | 上/下一台 | ★**留空无动作**★ | ★切回 FM 调频★ | ★**留空无动作**★ | 音量 0–100，100 = **MAX** | 静音/解除 | 同上（不进设置页） |

> ★ **当前语义（§8.37 + §8.38）** ★：A 键手势**按当前页面分派**。§8.33 的「单击切存台 / 双击三模式循环 / 长按全局搜台」现在**只在 FM 页成立**；AM 页单击循环短/中/长波、双击进网络、**长按弹出 17 段频率菜单**；网络页单击、长按无动作，双击回 FM。第一下单击仍挂起 `ENC_DOUBLE_MS=300ms` 等双击，但会锁定当时的页面，WEB 中途改模式也不会跑错。**频率菜单弹出后 A 单击改为「立即确认」，绕过这个双击窗口**。设置页内手势保持原样（A 短按改值、A 长按退出）。

- **FM 量程（§8.39）**：**75.0–108.0 MHz**（下限由 87.5 下移）。屏上标尺 `75.0 / 91.5 / 108.0`、旋钮调谐回绕、全局搜台 331 点、CSV / WEB 频率校验一起联动。
- **音量听感曲线（§8.41）**：修「网络电台要开到 30 才有声音」。屏显刻度与等效幅度解耦，默认 `gain=10√v`，**10% 达到旧 30% 响度**；三档可现场切（`volcurve 0/1/2`），FM/AM 与网络继续同源。
- **WEB 后台增加浏览器流媒体播放，手机 / 电脑也能听网络电台（§8.59）**：p2 页新增 HTML5 播放器，与设备喇叭播放并列两条独立链路；URL 取自现有 `/api/stations`，零新增固件路由。
- **热点模式只发射热点 AP 模式进入配网状态（§8.58）**：`WIFI_AP` 策略用 `WIFI_MODE_AP` 独占，STA 关闭、不连外部 WiFi / 不重连 / 不对时，保存凭据后切「保持/收音」才连接。
- **出厂默认网络电台清单 = 用户导入的 48 台（§8.57）**：`DEFAULT_CSV` 换成 `RadioS3_stations.csv`（3317 B / 30K 上限），只在无持久化记录的首次开机载入，已导入设备不被覆盖，一键清除后重启仍是 0 台。
- **后台 WEB 改用用户模板 · 七页对应屏幕侧功能（§8.56）**：沿用 `WEB控制台_离线演示.html` 的 header/nav/section/表格编辑/拖拽 CSV/toast 版式，7 页（状态 / 记忆频率 / 网络电台 / 设置 / WiFi 配网 / 定时 / 关于）全部走固件真实 `/api/*`，演示模板的假接口与屏上没有的功能一律不接。
- **后台 WEB 精简为四个分页（§8.55，历史）**：`FM 调频 / AM 调幅 / 网络电台 / 设置` 四个 tab；状态 / 快捷控制 / 最近命令常驻，25 张卡按主题归类，12 段长判读与 4 张版本说明卡默认折叠，接口与命令零删减。
- **热点模式 WiFi 标志三色呼吸（§8.54）**：未连 + 热点 AP 时，状态栏图标按「一次呼吸换一色」循环青→橙→紫（复用 §8.52 三种徽章色，6 秒一轮），明暗仍走 §8.49 的 `opa 64→255→64`；已连/普通离线两态不变。
- **设置页「AM 波段」→「息屏时间」+ WEB 后台息屏（§8.53）**：6 档（0 常亮 / 15s / 30s / 1 / 2 / 5 分钟），默认常亮升级零行为变化；息屏只关背光，第一下输入只唤醒不执行动作；WEB 可设档位、立即息屏/唤醒、读倒计时。
- **WiFi 图标色跟随左上角模式徽章（§8.52）**：已连接时图标直接取 `chipBg` 的 `accent()`（FM 青 / AM 橙 / 网络紫），三色在 `statusbar.h` 单一来源；未连接仍灰，弱信号不再单独变橙、改由 WEB 诊断提示。
- **AM 频段列表 / 删列表内操作提示 / A 正向（§8.51）**：浮层标题「AM 频率菜单」→「AM 频段列表」，`y=158` 那行按键说明整行删除（对象不创建），底栏菜单态改中性列表名；`DEF_ENC_A_REVERSE=0` / `DEF_ENC_B_REVERSE=1` 拆开，新增 `cfgv3` 一次性迁移把老设备 NVS 里的 `enca=true` 归位正向，之后尊重 `enca` 命令。
- **RDS 行「等待电台信息」完整显示（§8.50）**：真因不是标签裁切，是 `rdsPs[16]` 装不下 6 汉字（18B+NUL=19B），`snprintf` 按字节截成「等待电台信」5 字，§8.36 的精确 `strcmp` 又没拦住。缓冲扩到 32 + UTF-8 安全写 + 占位前缀归一化，屏上补齐 6 字；`rdswait 0|1` 可现场切回留空。
- **热点模式呼吸 / 连接常亮（§8.49）**：`WIFI_AP` 且未连 STA 时 WiFi 图标按 2s 周期 `opa 64→255→64` 呼吸闪烁；**连上 WiFi 后常亮**（优先级最高）。只改 18px 图标 label 的整体透明度，`millis()` 三角波 + 差异更新，不启用 LVGL 动画对象。
- **状态栏 WiFi 图标连接后彩色（§8.48）**：拆成「18px 图标 + 36px RSSI」两个 label，**只有图标**随连接状态变色（灰 → 青，弱信号橙），RSSI 数字恒灰；总宽仍是 54px，电池与时钟坐标零改动。
- **四项出厂默认（§8.47）**：实机确认 **GPIO45 = LOW 工作 / HIGH 静音**，极性宏按硬件事实改写；**A/B 旋钮均反向、亮度 25%、默认音量 10%**。附 `cfgv2` 一次性 NVS 迁移与 `defreset / defget` 命令。
- **状态栏 LVGL 默认图标 + 电池采样（§8.46）**：WiFi 用 `LV_SYMBOL_WIFI`、电量用 `LV_SYMBOL_BATTERY_*` 竖条分级；主字库挂 `LV_FONT_DEFAULT` fallback，正文仍是 Bold-Wide。电池 ADC1_CH2 分压采样，分压比 / 校准系数可 WEB 或串口现场改并写 NVS。
- **三模式全静音排查（§8.45）**：开机强制打印 `[AUD]` 全链路自检（不受 `quietLog` 约束），新增 `/api/audio`、`audiofix` 一键恢复、`audiodiag`、`ampmute low/high` 现场试 MUTE 极性。
- **频率大字（§8.44）**：`freqLbl` / `freqUnitLbl` 也换成 MiSans-Bold-Wide（新增 48px 专用字库 `misans_freq48`），整屏字体体系统一；关掉 4 档冗余 Montserrat 抵消 Flash。
- **屏上字体（§8.43）**：接入用户提供的 `MiSans-Bold-Wide.ttf`，整屏字重变粗。横向归一 `H_SCALE=1/1.18` 让汉字仍为 16px，**所有坐标不动**；字库仅 +11.4 KB。
- **网络电台稳定性（§8.42）**：断流自动恢复。用户意图与库运行态分离、250ms 看门狗、指数退避重连、WiFi 掉线暂停/恢复续播、切台延迟一拍连接、预滚静音、屏上「连接中/重连中/等待 WiFi」、WEB `netretry`/`netrec`/`netdiag`。
- **AM 频率菜单（§8.38）**：AM 页 **长按 A** 弹出 17 段菜单 → **A 旋转**选择 → **A 单击**确认；再长按 A / B 短按 / B 长按取消。完整清单与手势见 §8.38。WEB 等价命令 `/api/cmd?cmd=ammenu&val=SW9`（也接受 `1..17`）。
- **AM 波段切换入口（§8.37 后）**：① **AM 页旋钮 A 单击**（短波→中波→长波，菜单关闭时）；② 设置页第 4 行「AM 波段」；③ WEB 后台「AM 波段」四个按钮或 `/api/cmd?cmd=band&val=lw|mw|sw|next|prev`。~~AM 模式下旋钮 A 长按~~ 自 §8.33 起曾改为 FM 全局搜台、§8.37 曾为留空无动作，**§8.38 起改为弹出频率菜单**。
- **屏上可见**（按实机精简）：AM 信息卡只保留两行——标题 `AM / 短波 SW · 7200 kHz` 等（显示当前波段与频率）+ `步进 9 kHz · 模拟直出`。不再显示 `长波 LW / 中波 MW / 短波 SW` 三块 chip，也不再挂 `A 长按换波段` 操作提示；切换时靠通知浮层反馈。功能本身（A 单击 / 设置页 / WEB）全部保留，见 §8.18 与 §8.37。
- **A + B 同时短按** = 打开设置页的**唯一入口**（组合键期间不会误触发各自的单键动作）。★ B 长按已按实机要求取消进设置页功能，见 §8.28 ★。
- 设置页：**旋钮A 换行 / 短按改值**，**旋钮B 旋转改值 / 短按返回**，A 长按直接退出。
- 旋钮正/反向可在设置页或 WEB 后台单独反转（`enca` / `encb`），不影响另一只。
- 静音时 **GPIO45 功放 MUTE + TEF6686 软静音 + 解码器静音** 三者同步；网络模式下 TEF 模拟直出始终软静音，避免与 CS4345 在功放前串音。

### 设置页内容（10 行）

`亮度 0–100%` · `FM 步进 50/100/200 kHz` · `AM 步进 1/3/5/9/10 kHz` · `AM 波段 长波/中波/短波` · `旋钮A 正向/反向` · `旋钮B 正向/反向` · `WiFi 模式 收音/保持/热点` · `WiFi 配网（扫描列表）` · `时区 UTC-12…+14` · `后台 WEB 开/关`。

### 屏幕 UI（320×240 横屏，与 `主页面PNG.png` 编号一一对应）

① 状态栏（模式徽章 / 时钟 / WiFi）② **频率卡（上行 48px 大数字，下行左侧说明 + 右侧 MHz/kHz 单位，两行互不重叠）** ③ 强度卡（标题「强度」+ 右对齐「立体声 / 单声道」+ dBμV + 信号条，坐标见 §8.21 / §8.26）④ 刻度尺（★75.0–108.0（§8.39）★ / AM 菜单段范围 + 游标）⑤ 信息卡（FM: RDS PS + 滚动 RT；AM: 当前波段+频率标题 + `步进 X kHz · 模拟直出`，两行）⑥ 底栏（操作提示 / 音量值 / 音量条）。网络电台页为**左节目列表 + 右正在播放（★台名超宽才滚、短名静止★，见 §8.23）/ 缓冲进度% / 码率·编码·采样率 / 播放计时 / 设备 IP**，对应 `uiok.png` 第 ③ 屏；IP 行紧贴「播放 / 停止」下方，见 §8.20。

---

## 5. WiFi 连接策略（设置页 / WEB 均可切）

| 策略 | FM | AM | 网络电台 | 后台 WEB |
|---|---|---|---|---|
| **收音**（默认） | 开机连 WiFi → SNTP 对时成功 → **自动关闭 WiFi** | 同左 | **始终保持连接** | 关 WiFi 时不可达，切网络电台后恢复 |
| **保持** | 全程在线 | 全程在线 | 全程在线 | 常在线 |
| **热点** | ★§8.58 纯 AP 配网★：只发射 `SZ_Radio` 热点、STA 关闭 | 同左 | 同左（无外网，网络电台会停「等待 WiFi」） | `http://192.168.4.1` 常在线 |

- 配网搜索：设置页「WiFi 配网」进入扫描列表，或 WEB 后台 `/api/wifi/scan`；开放网络屏上可直接连，**加密网络请在 WEB 后台输入密码**（`/api/wifi/save?ssid=…&pass=…`）。
- ★§8.58★ 热点策略下**保存凭据只写 NVS、不连接**；把连接策略切到「保持 / 收音」才关热点、启 STA 并用新凭据连接。扫描附近信号时临时开 STA 接收口（不 `begin`、不连接、不发射），扫完立刻回纯 AP。
- mDNS：`http://sziradio-s3.local/`（同一 WiFi 下；旧 `triradio-s3.local` 已失效，见 §8.29）。
- 配网热点：**`SZ_Radio`，免密码开放**（`config.h: AP_PASS = ""` → `WIFI_AUTH_OPEN`）。开放网络下同一覆盖范围任何人都能连进来，配完建议切回「收音」策略让 WiFi 自动关闭。
- 切换策略只调整接口形态、不整栈重建（§8.31）：进出热点会停/启 STA、关/开热点，mDNS 与 WEB 不掉线（§8.58）。

---

## 6. 后台 WEB 控制台

`GET /` 打开 `web_page.h` 内嵌页面（**不需要上传 SPIFFS/LittleFS 文件**），每秒拉 `/api/status`。

| 接口 | 说明 |
|---|---|
| `GET /api/status` | 模式/频率/波段/步进/场强/ST/音量/静音/RDS/网络缓冲/码率/WiFi/IP/时钟… |
| `GET /api/stations` | 节目列表（台名 + URL） |
| `GET /api/cmd?cmd=…&val=…` | 统一命令入口，**与旋钮手势完全同一状态机** |
| `GET /api/settings?bright=…&fmstep=…` | 设置项读写 |
| `GET /api/wifi/scan` | 附近 WiFi 列表（ssid / rssi / enc） |
| `GET /api/wifi/save?ssid=…&pass=…` | 保存并立即重连 |
| `GET /api/stations/info` | 节目表统计：`count` / `bytes` / `maxBytes` / `saved` |
| `POST /api/stations/import` | **CSV 导入**（`text/plain;charset=UTF-8` body，≤30K；也兼容 `?csv=…`） |
| `GET /api/stations/export` | **CSV 导出**（`triradio-stations.csv` 附件下载，含表头，CRLF） |
| `POST /api/stations/add?name=…&url=…` | **单台增加** |
| `POST /api/stations/remove?idx=N` | 单台删除（N 为 1-based） |
| `POST /api/stations/clear` | **一键清除全部电台** |

> 六个端点返回 `ok / report / count / bytes / maxBytes / saved / status`。详见 §8.19。

### 命令速查（与 `旋钮PNG.png` 一致）

| 命令 | 效果 |
|---|---|
| `mode fm` / `mode am` / `mode net` | 三模式直接切换 |
| `prev` / `next` | 上一台 / 下一台（FM/AM 为一个步进，网络为换台） |
| `toggle` | 播放 / 停止 |
| `vol 57` / `vol 100` | **音量 0–100**（屏显 / 旋钮 / WEB / 命令同一刻度；**100 显示 MAX = 0 dB**；双链路响度已对齐，见 §8.28） |
| `mute_toggle` / `mute on` | 静音 / 解除（GPIO45 同步） |
| `freq 101100` / `freq 990` | 设置频率（kHz，自动纠正当前模式） |
| `seek up` / `seek down` | ★启动 FM 全频段搜台并自动保存（§8.33；不再是预留提示）★ |
| `fmscan overwrite` / `fmscan append` / `fmscan stop` | ★覆盖 / 追加 / 中止搜台★ |
| `fmpreset next` / `prev` / `N` | ★循环切换 / 直达第 N 个 FM 存台★ |
| `fmthr 28` | 搜台信号限值 10~60 dBμV（立即生效） |
| `play 3` | 播放第 N 台 |
| `band lw` / `mw` / `sw` | AM 波段直达（长波 / 中波 / 短波） |
| `band next` / `band prev` | AM 波段循环切换（设置页 / WEB；§8.37 起屏上 AM 的 A 单击走「短波→中波→长波」） |
| `ammenu SW9` / `ammenu 16` | ★§8.38★ 直接选中 17 段频率菜单中的一段（名称或 1..17），调谐并落盘，重启保留 |
| `fmdlag 1` | **强制 FM 出声链路自检** → 见 §8.7 / `LITHIO_PATCH.md` |
| `tefdiag` | TEF 诊断：`/api/tefdiag` 返回 I2C 地址 / 补丁 / init 表 / ID / 场强 |
| `tefreinit` | 重新初始化（已 Active 时**跳过补丁下载**、只重发运行时配置；见 §8.13） |
| `muteinv` | 翻转 GPIO45 功放 MUTE 极性，立即生效并写入 NVS |
| `bright 85` / `fmstep 100` / `amstep 9` | 亮度 / 步进 |
| `enca 1` / `encb 0` | 旋钮 A/B 反向 / 正向 |
| `wifimode radio` / `keep` / `ap` | 连接策略 |
| `wifiln 1` / `wifiln 0` | **WiFi 低噪声开/关**（关 modem sleep + 按稳定保底调 TX + 拉长 beacon，见 §8.31） |
| `wifitx 0..3` | TX 配置档 2 / 8.5 / 13 / 19.5 dBm；★运行时有 13 dBm 保底，日志显示生效档★（§8.31） |
| `wifiretry` | ★手动触发一次显式重连并重置退避（排查用，§8.31）★ |
| `quiet 1` / `quiet 0` | 运行期串口静默 / 恢复打印（减少 USB CDC 干扰） |
| `volget` | 回显音量 / MAX → 目标 dB · TEF dB · 网络 steps · FM 衰减 |
| `voltrim 0..12` | **FM/AM 链路响度校准**（额外衰减 dB，写 NVS，见 §8.28） |
| `tz 8` / `web off` / `boot` | 时区 / 后台开关 / 重启 |

串口同样可当命令入口：在 `app_cmd()` 里挂一行读取 `Serial` 即可（WEB 与旋钮已共用，无需改业务逻辑）。

---

## 7. 音频链路要点

- **CS4345 是 Left-Justified（MSB-justified，无 Philips 1 bit 延迟），16–24 bit**。
  `net_audio.cpp` 调用 `setI2SCommFMT_LSB(true)`；ESP32-audioI2S 3.x 内部把 slot 配置切到 `I2S_STD_MSB_SLOT_DEFAULT_CONFIG`，正是 Left-Justified。旧版库没有这个 API 时代码会给出串口提示（用 SFINAE 做了兼容），请升级到 3.x。
- **MCLK 二选一**（`config.h: USE_ESP_MCLK`）：
  - `1`（默认）：`setPinout(BCK=2, WS=43, DOUT=1, MCLK=44)`，MCLK 由 ESP32 GPIO44 输出；
  - `0`：板载 **9.216 MHz 晶振**直供 CS4345 MCLK，此时 `setPinout` 传 `I2S_GPIO_UNUSED`。
  **两种时钟不要同时接到 MCLK 引脚**。
- 输出 32-bit 槽宽 / 立体声，音频库内部重采样到流的采样率；44.1 kHz 与 48 kHz 均可。
- **音量是两条独立链路，且响度已对齐（§8.28）**：FM/AM 由 TEF6686 内 `AUDIO_Set_Volume(0x30/0x0A, 0.1dB)` 决定，网络电台由 `Audio::setVolume()`（`setVolumeSteps(100)`）决定。`app_set_volume()` 同时写两者：`volume_to_db(v) = 20log10(v/100)`（查表实现，0 → -60 dB、57 → -5 dB、**100 → 0 dB = MAX**）正好就是网络侧幅度因子 `v/100` 的等效 dB，所以同一刻度下两条链路声压一致，切模式不再「网络突然变小」。`volume_to_tef_db()` 再扣一个可校准的 `fmAttenDb`（0..12 dB，WEB `voltrim`），用于抵消 TEF 模拟输出与 CS4345 的硬件电平差。详见 §8.28 / `NOISE.md §4`。
- **节目表已改为运行期可编辑**（`stations.cpp`，见 §8.19）：不再是 `app_state.cpp` 里的编译期 const 数组。首次刷入载入 48 台用户清单（§8.57），之后由 WEB 后台 CSV 导入 / 导出 / 单台增删 / 一键清除管理，写入文件系统并回读校验、重启不丢（持久化介质在 §8.24 已由 NVS 改为 LittleFS / FFat）。格式与 `e2002/yoradio` 的 `playlist.csv` 一致。**文件大小上限 30K，台数不限**。国内可达性不保证，请换成你的 ICY/HLS 地址。

---

## 8. 排错速查

### 8.5 中文显示为方框 / 豆腐块
1. 确认 `misans_16.c` 在工程根目录，Arduino IDE 会把它随 sketch 一起编译。当前是 **4010 字形**（GB2312 一级 3755 常用字 + ASCII + 常用标点 + 源码字符），详见 §8.22。
2. 确认 `lv_conf.h` 里 `LV_FONT_FMT_TXT_LARGE 0`、`LV_USE_FONT_COMPRESSED 0`；`misans_16.c` 头部有 `#if LV_FONT_FMT_TXT_LARGE != 0 #error` 兜底，配置不对会直接编译报错而不是画出乱码。
3. **改过 UI 文案后重新生成**：`python3 tools/gen_misans_font.py`。脚本会自动把源码里出现过的字符并进字集，所以只要不是运行时才导入的字符串，重生成一次就不会缺。
4. **运行时 CSV 导入的台名/SSID 若显示方框** → 字库是编译期静态的，该字符（多为繁体、二级生僻字、日文假名）不在 3755 常用字表内。两种补法见 §8.22：`MISANS_EXTRA="曦鑫淼龍灣"` 按需追加，或 `MISANS_CHARSET=full` 换 GB2312 全 6763 字（需改 `LV_FONT_FMT_TXT_LARGE 1` + Huge APP）。
4. 若仍缺字，把该字符临时写进任意 `.cpp` 注释里再生成一次；或调整脚本 `collect_chars()` 的码位范围。
5. 数字大字号用的是 LVGL 内置 `lv_font_montserrat_48`，需要 `LV_FONT_MONTSERRAT_48 1`。

### 8.6 颜色不对（两轮实拍校准的最终值）

**先分清**：手机拍 LCD 出现的横向细条纹、文字彩边、轻微色晕是**摩尔纹 + 刷新**，不是代码问题；「深蓝底变亮青蓝 / 变白、青色数字变绿 / 变红」才是真实数据错误。

**第一轮根因**：ESP32 小端，LVGL 的 RGB565 `lv_color_t` 低字节在前，`esp_lcd_panel_io_spi` 原样 DMA 送出，ST7789 按高字节在前解释 → 每像素高低字节互换。修法：`swap_rgb565_bytes()` 在 `lvgl_flush_cb()` 内**原地**交换（等价于官方 `lv_draw_sw_rgb565_swap()`，不占额外内存）。

**第二轮根因**：把 `invert_color(true)` 误改成 `false`。实拍里「青色 `#25D0D8` → 红色 `#DA2F27`、深蓝 `#0B1120` → 白 `#F4EEDF`、白字 → 黑」是**干净的按位反相**，说明字节序/RGB 已正确，只是这块 ST7789 模组需要 INVON 才正常显示。**`LCD_COLOR_INVERT` 必须是 1**。

`display.cpp` 顶部 4 个开关（最终默认值）：

| 宏 | 最终值 | 症状 → 改动 |
|---|---|---|
| `LCD_COLOR_BYTE_SWAP` | **1** | 发绿发亮、颜色脏（第一张照片）→ 取反 |
| `LCD_COLOR_ORDER_RGB` | **1** | 红蓝对调 → 取反 |
| `LCD_COLOR_INVERT` | **1** | 青变红 / 蓝变白 / 白变黑（纯反相）→ 取反 |
| `LCD_COLOR_MIRROR_X / Y` | `0 / 1` | 左右/上下镜像 → 取反 |

> ⚠️ **不要重复交换**：`lv_conf.h` 保持 `LV_COLOR_16_SWAP 0`，`panel_cfg.data_endian` 保持 `LCD_RGB_DATA_ENDIAN_BIG`。任一处也做交换都会与 flush 叠加成双交换 = 没修。

**100% 确认法**：`TriRadio-S3.ino` 的 `BOOT_COLOR_TEST` 改 `1` 编译一次，屏幕显示 **红/绿/蓝/白/黑** 五条色带（走完整 LVGL→flush→SPI 链路）。确认后改回 `0`。开机串口也会打印 `[LCD] SWAP=1 ORDER=RGB INVERT=1 MIRROR=(0,1)`。

- 背光方向相反（越调越暗）：把 `display_set_brightness()` 里的 `duty` 改成 `255 - duty`。
- 旋转/镜像方向实测正常（`swap_xy(true)`），非必要别动。
- 主题色在 `ui.cpp` 顶部 `C_BG / C_CARD / C_FM / C_AM / C_NET`。

### 8.7 FM/AM 没声音（★已定位并修复★）

**根因**：TEF6686 V102 (F8602 / Lithio) 上电后必须由 MCU 通过 I2C **下载固件补丁 + 执行完整初始化命令表**才会从 Boot 进入 Active。旧版驱动帧格式是猜的（`0x00 + 8bit cmd`），且 `tef_init()` 只发了一条 `SET_MODE`，没下载补丁 → 芯片不停在 Boot，不解调、模拟输出恒静音、`Get_Quality_Data` 读回 0。屏幕上 **信号强度显示 0 dBμV** 就是最直接证据（初始 42，只有读失败才变 0）。

现在 `tef6686.cpp` 已按 NXP 真实协议重写：帧 `[module][cmd][1][p_hi][p_lo]...`、地址自动扫描、`PatchBytes(2676B)+LutBytes(34B)` 下载、`tef_init_tab[]` 79 条初始化（含 `0x008CA000 = 9.216 MHz` 参考时钟，与本机晶振一致）、`APPL_Set_OperationMode(0)` 上电、`AUDIO_Set_Mute(0)`。详见 **`LITHIO_PATCH.md`**。

WEB 后台新增「★ FM/AM 没声音？按顺序点」卡片，四步命令：

| 命令 | 作用 |
|---|---|
| `fmdlag 1` | 强制切 FM / 解除 GPIO45+TEF 静音 / 音量 57（0 dB）/ 101.10 MHz，返回自检报告 |
| `tefdiag` | `/api/tefdiag` 返回 I2C 地址、补丁、init 表、器件 ID、场强、软静音 |
| `tefreinit` | 现场重跑 V102 补丁 + init 表，不用重启 |
| `muteinv` | **翻转 GPIO45 功放 MUTE 极性并写入 NVS**，立即生效，不用重新编译 |

**日志里 `OpStatus=0 / ID=0x0000` 不是故障**：那是**补丁下载之前**的 Boot 状态读数（芯片还没固件，读回全 0 正常）。新版已改名为「补丁前探测」，并在补丁 + init 表 + 上电之后**新增一次复检**：

```
[TEF] init 后复检: OpStatus=3 (期望 2/3/4) 芯片=已 Active  ID=0x080F HW=0x0102 SW=0x0209
```

`OpStatus` 2=Radio Standby / 3=Active FM / 4=Active AM。**「79 条写全部 ACK」只证明 I2C 通，复检这一行才是芯片真的开始解调的凭据**。详细逐行判读见 `LITHIO_PATCH.md` §7。

判读：`present:false` → 查 I2C 接线/上拉/供电；`active:false` → 补丁未真正启动，查模块复位脚 / 9.216 MHz 晶振 / 上拉后发 `tefreinit`；`active:true` 且 `levelDbuV>0` 但仍无声 → **固件侧全通，问题在功放侧**，先确认 GPIO45 工作态为 LOW（§8.47），再量功放供电与功放前混音。

### 8.8 编译报错
- **`#error "lv_animimg: lv_img is required"` / `"lv_spinbox: lv_ta is required"` / `"lv_spinner: lv_arc is required"`** → `lv_conf.h` 版本不对。LVGL 8.4 的 `lv_conf_internal.h` 会把未定义的 `LV_USE_ANIMIMG / LV_USE_SPINBOX / LV_USE_SPINNER` 补成默认 **1**，它们分别强制要求 `LV_USE_IMG / LV_USE_TEXTAREA / LV_USE_ARC`。**用随包 `lv_conf.h` 整份覆盖** `~/Documents/Arduino/libraries/lv_conf.h` 即可（它把这三个显式设为 0，同时把基础控件设为 1，双保险）。三个头文件都有 `#if LV_USE_ANIMIMG/SPINBOX/SPINNER` 保护，显式关掉后整段跳过。
- **`'lv_disp_drv_t' has no member named 'user_data'`** → LVGL 8.4 的显示驱动结构体确实没有该成员（有 `user_data` 的是 `lv_indev_drv_t`）。`display.cpp` 已改为在 `flush_cb` 里直接引用文件级 `static s_panel`，不再从 `drv` 取字段。用旧版工程会出现此错，请更新 `display.cpp`。
- `ESP_ARDUINO_VERSION_MAJOR < 3` / `i2s_std.h` 找不到 → 升级 arduino-esp32 到 3.x。
- `lv_font_montserrat_48` 未定义 → `lv_conf.h` 没放对位置或没开 `LV_FONT_MONTSERRAT_48`。
- `setI2SCommFMT_LSB` 不存在 → 升级 `ESP32-audioI2S` 到 3.x（代码有兼容兜底，不会硬报错）。
- `PSRAM not found` → 工具菜单 `PSRAM: OPI PSRAM`，N16R8 必须开。
- **`Sketch uses 3415206 bytes (108%) … text section exceeds available space`** → 见 §8.25。根因是 8bpp 字库 + 全部库把 3MB app0 撑爆，不是 RAM 问题（Global variables 才 36%）。交付版已把字库降为 **4bpp**（字形一个不少，省 484,796 B），预估回落到约 2,930,410 B（93%）。若仍想用 8bpp 画质，按 §8.25 方案 B 换 4MB app0 分区表。

---

### 8.9 中文重叠 / 字体错位 / "MHz" 只剩 "MH"

有**两个**独立原因，都已修复：

**① 字库基线算错（真正让中文变成「一排断裂细条」的原因）**
`tools/gen_misans_font.py` 把 `ofs_y` 写成了 `-y1`，漏掉整个 `ASCENT`。LVGL 8.4 的绘制公式是
`gpos.y = pos.y + (line_height - base_line) - box_h - ofs_y`。
MiSans 16px 的 `getmetrics() = (17, 5)`，`'中'` 的 bbox `(0,3,16,19)`：
- 旧值 `ofs_y=-19` → `gpos.y = pos.y+17`，汉字框整个被推到 18px label 之外，只剩一两条笔画压在下面控件上；
- 正确值 **`ofs_y = ASCENT - y1`**（`17-19=-2`）→ `gpos.y = pos.y+0`，框完整落在 `0..16`，且中英文共用同一基线。

脚本已改为从 `font.getmetrics()[0]` 动态取 ASCENT，并同步修正自检渲染公式；`misans_16.c` 已重新生成（718 字形）。

**② LVGL label 默认换行撑高**
`lv_label` 默认 `LV_LABEL_LONG_WRAP`：文字超宽自动换行并**撑高对象**。本工程所有 label 都是固定高度 + 绝对坐标，第二行会溢出压到下方控件。
修复（`ui.cpp`）：
1. `mk_label()` 统一 `lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP)` —— 单行、绝不改变对象高度，超宽裁掉。
2. 缩短确实超宽的文案：`"旋钮A 调谐/切换 · 旋钮B 音量/静音"` → `"A 调谐/切换 · B 音量/静音"`；`"128 kbps · AAC · 44 kHz"` → `"128k · AAC · 44k"`；AM 说明、设置页/配网页副标题同理。
3. `freqUnitLbl` 从 `44px + montserrat_20` 放宽到 `58px + montserrat_16` —— 原来 "MHz" 的 z 被换行裁掉才显示成 "MH"。

> 改过 UI 文案后必须重新生成字体：`python3 tools/gen_misans_font.py`（自动扫描源码里出现过的字符）。若自己加文案后出现方框，就是漏了这一步。

### 8.10 后台 WEB 打不开 / `sziradio-s3.local` 解析失败

- **`http://sziradio-s3.local/` 是设备本机地址**，只有和它处在同一局域网的终端才能访问；任何外部解析服务都访问不到（会返回「资源解析服务请求失败」），**这不是固件故障，改了域名也一样**——外部服务本来就不在设备的局域网里。用户同时贴来的 `http://triradio-s3.local/` 与 `http://sziradio-s3.local/` 两条「资源解析服务请求失败」都是这个原因，不需要在外部解析服务里打开，也不代表改名没生效。
- **最稳的连法**：手机/电脑连上设备热点 **`SZ_Radio`（免密码，开放）**，浏览器直接开 **`http://192.168.4.1`**，完全不依赖 mDNS。
- **旧版真 bug（已修）**：`MDNS.begin()` 原来只在「STA 连上外部 WiFi」的分支里调用，纯热点模式下 `WiFi.status()` 永远不是 `WL_CONNECTED`，于是 mDNS 从未启动，`.local` 自然解析不了。新版 AP 一启动就启 mDNS，并打印：
  ```
  [WEB] 热点 SSID=SZ_Radio 免密码(开放) → 浏览器打开 http://192.168.4.1/ （或 http://sziradio-s3.local/）
  [WEB] http://sziradio-s3.local/ 就绪
  ```
- 日志里 `SSID=` 为空**不是热点没起来**：那一行打印的是用户配置的 STA SSID（未配置时为空），热点名由 `config.h: AP_SSID` 决定，新版已单独打印热点名与连接认证方式。
- **STA 模式**（已连家里 WiFi）：看串口 `[WiFi] 已连接 <IP>`，浏览器开那个 IP；同网段也可用 `.local`。Windows 对 `.local` 支持不稳定（常需 Bonjour），一律优先用 IP。
- 收音模式下 FM/AM 对时成功会**自动关闭 WiFi**，此时 WEB 不可达是设计行为；切到「网络电台」或「保持/热点」策略即恢复。

### 8.11 音量调不动（旋钮 B 只改数字、声音不变）

**根因**：FM/AM 走 TEF6686 模拟直出，音量由芯片内 `AUDIO_Set_Volume(module 0x30, cmd 0x0A)` 寄存器决定，跟 ESP32-audioI2S 无关。旧版 `app_set_volume()` 只调了 `net_audio_set_volume()`（网络电台的软件音量），`do_init()` 又把 TEF 音量写死 `0 dB` → FM/AM 下旋钮 B 只改屏幕数字。

已修：新增 `tef_set_volume_db()`，`volume_to_db(0..100)` 映射 `-60..+24 dB`（57 = 0 dB），`app_set_volume()` / `app_set_mode()` / `app_set_mute(false)` / `settings_apply()` 四处统一应用两条链路。用 `volget` 或 WEB 状态里的 `volumeDb` 可确认当前档位生效。刻度后来从 0..21 统一到 0..100，见 §8.17。

> 若网络电台音量也不动，检查 ESP32-audioI2S 是否为 3.x（`setVolumeSteps(VOLUME_MAX)` 需要该 API）。
>
> **后续变更（§8.28）**：`-60..+24 dB` 映射已改为 `-60..0 dB` 的 `20log10(v/100)` 查表，用来把 FM/AM 与网络电台的响度对齐；上面这段是当时的修复记录，dB 数值以 §8.28 为准。双链路接通、`app_set_volume()` 统一应用这两点不变。

### 8.12 WiFi / USB 周期性「咕咚 / 咯噔」脉冲音

**先做三个实验定位**：① 切「收音」模式让 FM/AM 对时后自动关 WiFi → 消失就是 WiFi；② 拔 PC USB 改充电宝供电 → 消失就是 USB 供电/地环路；③ 电池 + 关 WiFi 仍有 → 屏 SPI 辐射或功放自激。

**固件侧本轮已加**（默认开、运行时可切、写 NVS）：关 modem sleep（`WIFI_PS_NONE` 消除 DTIM 周期唤醒）、TX 功率 4 档默认 **8.5 dBm**、AP beacon 100→300 TU（FM/AM 500 TU）、FM/AM 自动再降一档、`quietLog` 抑制高频串口打印、`lv_timer_handler()` 20 ms 节流。命令：`wifiln 1/0`、`wifitx 0..3`、`quiet 1/0`、`wifimode radio`。

> ★ **后续变更（§8.31）** ★：上面是当时的版本。当前固件为修「WiFi 常掉、经常重连」，默认档改为 **13 dBm**、STA 在线**保底 13 dBm**、FM/AM 最低 8.5 dBm（不再出现 2 dBm），AP beacon 收到 **150 / 200 TU**，并新增自动重连 + 看门狗退避 + 状态去抖 + 扫描节流 + STA-first。低噪声开关本身仍可一键切，命令不变，另加 `wifiretry`。关 modem sleep 保持不变——它同时也是稳定性修复项。详见 §8.31。

**但根子在电源与地，硬件必做**：TEF AVDD 独立 LDO + π 滤波（10µF–磁珠–100nF∥10nF）、功放 VDD 从 USB 入口直接取并并 470µF、AGND/DGND 单点星形接地、TEF L/R 串 1µF 隔直 + 1kΩ + 对地 1nF、SPI SCLK/MOSI 串 22~33Ω、屏排线远离天线与模拟区、USB 5V 入口加共模电感。完整清单与示波器定位法见 **`NOISE.md`**。

### 8.13 `/api/tefdiag` 里 `initOk:false` 但 `opStatus:3` / 有声音

不是故障，是 **`tefreinit` 二次执行补丁造成的假失败**：V102 补丁只能在 Boot 状态下载，芯片已经 Active 时 `0x1B` 补丁帧会被 NACK，于是「写表有失败」→ `initOk:false`；但芯片本身一直好好的（`opStatus=3` Active FM、`device=0x090E`、`level=68`、声音正常）。

已修：`tefreinit()` 先读状态，已 Active 就**跳过补丁下载**、只重发运行时配置；`initOk` 改为「写表全 ACK **或** 芯片已 Active」综合判定。旧字段 `opStatus/device/hw/sw` 也改为优先返回最新 Active 读数。`device 0x090E` = TEF6686 Lithio 系列，`hw 0x0100` = V1.0，`sw 0x0200` = V2.00，与 p2.09 补丁一致。

> `level:68` 是 0.1 dB 单位 → **6.8 dBμV**，信号偏弱；弱台下 softmute/highcut 会让人耳更敏感，建议先换强台或接好天线再评估噪声。

### 8.14 屏幕有点抖 / 轻微闪动 / 滚动横纹

**三个叠加原因，本轮一起修了**（都不是 ST7789 硬件故障，也不是摩尔纹）：

1. **背光 PWM 5 kHz 与 LVGL 30 ms 刷新（≈33 Hz）拍频** —— 最常见。屏上出现缓慢滚动的横纹或整体轻微跳动。`display.cpp: ledcAttach(PIN_LCD_BL, 20000, 8)` 提到 **20 kHz** 即可，8 bit 分辨率和亮度手感不变。
2. **`lv_timer_handler()` 被节流到 20 ms**，与 `LV_DISP_DEF_REFR_PERIOD` 30 ms 不成整数倍，实际刷新间隔在 20/40 ms 间跳变 → 节拍不均匀。改回 **5 ms** 调用，并把刷新周期设为 **33 ms**，让 LVGL 自己的定时器精确执行。
3. **`ui_update()` 每 200 ms 无条件重绘**：`lv_label_set_text()` 对栈上 `char buf[]` 不会判定「内容没变」，`lv_obj_set_style_bg_color()` / `lv_obj_set_pos()` 每次都 invalidate → 每 200 ms 一次全区域重绘。现在全部走 **差异更新**（`set_text` / `set_bg` / `set_bar` / `set_pos_x` / `show` 都带缓存比较），只有值真变了才写 LVGL。

> 第 3 条还顺带让 SPI 活动密度进一步下降，对 §8.12 的 WiFi/USB 干扰也是净收益。若换了 `lv_conf.h` 记得整份覆盖到 `libraries` 目录同级。仍抖可把 `LCD_PIXEL_CLK` 从 40 MHz 降到 26 MHz（见 `NOISE.md` P3）。

### 8.15 FM 的 `MHz` / AM 的 `kHz` 与频率数字重叠

旧布局把单位 label 放在 `(138, 40)` 的 58×22，**正好压在 48 px 频率数字的右下角**：`96.30` 约 128 px 勉强错开，`101.10`（6 字符）和 AM `26100`（5 位）一变宽就叠上去了，所以频率不同时症状不一样。

新布局把 72 px 高的频率卡切成**互不交叠的两行**：

| 区域 | 坐标（相对 `fmamPanel`） | 内容 |
|---|---|---|
| 上行 | `x=10, y=0, w=182, h=52` | 48 px 频率数字（最长 6 位约 159 px，不裁） |
| 下行左 | `x=10, y=52, w=124, h=18` | 说明（FM「调谐频率」/ AM「中波 MW」短文案） |
| 下行右 | `x=136, y=52, w=56, h=18` | `MHz` / `kHz`（montserrat_16） |

AM 的详细信息（波段 + 频率 + 步进 + 操作提示）移到下面的信息卡，不再塞进 124 px 的说明位。

### 8.16 加入长波 / 中波 / 短波切换

状态机里本来就有 `AmBand`、`app_set_am_band()`、设置页第 4 行和 `band lw/mw/sw`，缺的是**屏上可见、能直接按的入口**。本轮补齐：

- **屏上**（后已按实机要求精简，见 §8.18）：当时加入三块 chip `长波 LW / 中波 MW / 短波 SW` 与底栏 `A 长按换波段` 提示；现在这两处都已移除，只留标题行 `AM / 中波 MW · 990 kHz` + 说明行 `步进 9 kHz · 模拟直出`。
- **旋钮**：当时是 AM 模式下**旋钮 A 长按**循环切换（原位置只有空的「自动搜台预留」提示，FM / 网络电台下仍保留搜台提示，不冲突）。**§8.37 起已改为 AM 页 A 单击循环短波→中波→长波，AM 长按无动作。**
- **设置页**：第 4 行「AM 波段」不变。
- **WEB**：播放控制卡片新增四个按钮 + `band next` / `band prev` 命令。
- 切换时 `app_set_am_band()` 会**调谐到该波段各自记忆的频率**（LW 198 / MW 990 / SW 7200 kHz 默认），并弹出 `中波 MW · 990 kHz` 通知，写入 `cfg.lastAmBand` 持久化。

### 8.17 音量改 0–100 显示 + 静音显示

**全链路统一刻度**，不是只在屏上乘个系数：

| 层 | 旧 | 新 |
|---|---|---|
| `VOLUME_MAX` | 21 | **100** |
| 屏上底栏 | `V 12` | **`57%`** |
| 旋钮 B | 0–21 档 | 0–100 档 |
| `vol` 命令 / WEB 输入 | `vol 12` | `vol 57`，`min=0 max=100` |
| TEF `AUDIO_Set_Volume` | `volume_to_db(0..21)` | `volume_to_db(0..100)` |
| audioI2S `setVolumeSteps` | 21 | **100** |
| `/api/status` | `volume:12` | `volume:57` + `volumeMax:100` + `volumeText:"57%"` |

**dB 映射保持听感连续**（`config.h: volume_to_db()`）：

```
v=0   → -60 dB（近似静音）
v=1   → -31 dB
v=57  →   0 dB   ← VOLUME_DEFAULT，等同旧版 12/21
v=100 → +24 dB（TEF6686 上限）
斜率 56/100 ≈ 0.56 dB/档，整数运算无浮点、无回显误差
```

> ★ **后续变更（§8.28）** ★：上表是当时的 TEF 映射，现已改为 `db(v)=20log10(v/100)` 的 101 项查表（`0 → -60 dB`、`57 → -5 dB`、`100 → 0 dB = MAX`），目的是把 FM/AM 与网络电台响度对齐；`NVS 自动迁移`、0–100 刻度、`vol100` 键全部不变。音量 100% 时屏上/WEB/volget 显示 **`MAX`**（见 §8.28）。

**NVS 自动迁移**（`settings.cpp`）：旧固件把 0..21 存在键 `vol`，直接按新刻度读会把 12 当成 12%（≈ -25 dB），开机音量骤降。新固件检测 `vol100`：存在直接读；不存在则读旧值 `old*100/21` 换算并立刻写回 `vol100`。同时仍写旧 `vol` 键（反向换算），刷回旧固件也安全。首次全新 NVS 走默认 57。

**静音显示**（三处，全模式可见）：

- **主界面底栏**：静音时显示橙底深字 `静音` 徽章 + 音量数字变灰 + 提示行改 `已静音 · B 短按解除`；解除后徽章隐藏、数字恢复白色。底栏重排为 `提示(6..198) / 静音徽章(202..238) / 57%(242..280) / 音量条(282..302)`，各区互不交叠。
- **设置页**（独立 screen，没有底栏）：标题行显示橙色 `已静音`，副标题改 `已静音 · A 换行 · B 改值/返回`。
- **WEB 后台**：状态行 `57% · <橙色「已静音」徽章>`（或 `未静音`），整行变红；播放控制卡片新增「切换静音」按钮和 0 / 57 / 100 快捷档。

> 静音是 **GPIO45 功放 MUTE + TEF `AUDIO_Set_Mute` + audioI2S `setMute` 三者同步**（见 §4）。屏上显示的音量数字是「解除静音后会恢复到的音量」，不是当前实际输出，`volget` 会明确标注 `已静音（功放 MUTE 生效）`。

### 8.18 AM 屏上信息精简（去掉波段 chip 行与操作提示）

按实机要求，**只动 AM 信息卡与底栏文字，不动任何功能**：

| 位置 | 原来 | 现在 |
|---|---|---|
| AM 信息卡第 2 行 | 三块 chip `长波 LW / 中波 MW / 短波 SW`（当前橙底高亮） | **整行删除** |
| AM 信息卡第 3 行 | `步进 9 kHz · 模拟直出 · A 长按换波段` | **`步进 9 kHz · 模拟直出`** |
| AM 信息卡标题 | `AM / 中波 MW · 990 kHz` | 保留，上移到 `y=6..28` |
| 底栏（AM 非静音） | `A 长按换波段 · B 音量/静音` | 统一回 `A 调谐/切换 · B 音量/静音` |

信息卡由三行压成两行：`标题 y=6..28` + `说明 y=30..52`，卡片 58 px 高不变。相关 `bandChipBg/bandChipLbl` 对象、颜色缓存、`ui_update()` 里的高亮循环全部移除，少 6 个 LVGL 对象，也少一轮每帧样式比较。

**切换功能保留并迁移**：当时是 AM 模式下旋钮 A 长按、设置页第 4 行、WEB 四个波段按钮、`band next/prev` 都照常工作；**§8.37 起长按改为 A 单击**，设置页 / WEB / `band next/prev` 入口不变。切过去会弹 `短波 SW · 7200 kHz` 通知浮层，信息卡标题行同步变成 `AM / 短波 SW · 7200 kHz`，刻度尺范围切到 2300–26100。屏上不常驻一整行 chip、也不写操作提示。

WEB 后台的解说文案同步改成「信息卡标题行显示当前波段与频率」；离线预览的第 ② 屏也按新布局重绘。

### 8.19 网络电台 CSV 导入 / 导出 / 单台增删 / 一键清除

WEB 后台左栏新增「网络电台 · CSV 导入 / 导出」卡片，五个操作都能在浏览器里点完，不用改代码重新编译：

| 操作 | 前端 | 后端 | 说明 |
|---|---|---|---|
| **导入文件** | `<input type=file>` + `FileReader.readAsText(UTF-8)` | `POST /api/stations/import` | 前端先按 `Blob.size` 校验 30K，后端再校验一次 |
| **导入粘贴** | `<textarea>` | 同上 | 适合只加几台、不想建文件 |
| **导出 CSV** | 「导出 CSV」→ 下载 | `GET /api/stations/export` | 标准 CSV、含表头、CRLF，可直接改完再导回来 |
| **单台增加** | 台名 + URL 两个输入框 | `POST /api/stations/add` | 空 URL 会被拒绝；台名留空自动生成「电台 N」 |
| **单台删除** | 节目列表每行右侧「删」 | `POST /api/stations/remove?idx=N` | 1-based，带确认弹窗 |
| **一键清除** | 红色按钮 | `POST /api/stations/clear` | 带二次确认；**不可撤销**，建议先导出备份 |

**容量口径（按你的要求）**：

- **文件上限 30K = 30720 字节**（`STATIONS_CSV_MAX`），前后端双重校验；超限导入会拒绝且**不破坏现有列表**，报告里写明实际字节数。
- **台数不设上限**：`station_list` 从编译期 `const Station[]` 改成运行期动态数组（`stations.cpp`），`station_count` 为 `uint16_t` 变量。台数只由 30K 文件自然决定——PC 功能测试里 30720 字节解析出 **1432 台**并成功导入，没有 8 / 32 / 64 台之类的硬编码上限。
- 导出时会补表头、给含逗号/引号的字段加引号，规范化后可能比原文件多几十字节，所以磁盘容量上限设为 64K，保证「恰好 30K」的文件一定能存下。（旧版按 NVS 32K 分块，已由 §8.24 取代。）

**CSV 格式**（与 `e2002/yoradio` 的 `playlist.csv` 同概念）：

```csv
name,url
古典音乐,http://icecast.omroep.nl/radio4-bb-mp3
"音乐, 精选","http://a.example/stream?q=1&x=2"
"引号""台",http://q.example/x
# 这是注释行
http://only-url.example/stream
```

- 支持表头 `name,url`（也认「台名/名称」）、`#` 注释行、空行、CRLF / LF
- 标准 CSV 双引号：字段含逗号 / 引号 / 换行时包裹，内部引号写成 `""`
- **只有一列时视为 URL**，台名自动填「电台 N」
- 第二列为空的行、注释行、空行会忽略，报告里给出忽略行数
- 导出结果可直接再导入（往返一致，已做 PC 测试）

**持久化**：★ 见 §8.24 ★ 现已改为**文件系统主存**（自动探测 `LittleFS` / `FFat`），整份 CSV 写成一个带校验头的文件，原子替换 + 写后回读逐字节校验，导入后重启不丢。本节下面这段 NVS 分块描述是旧版实现，仅作历史记录：旧版用 NVS 独立命名空间 `tristations` 按 2000 B 分块写 `csv0..csv15` + `csvlen`/`csvn`，因默认 nvs 分区只有 20KB 装不下 32K，大列表会在中途写失败并留下不一致状态，导致重启回退默认清单。**一键清除后重启不会又冒出默认清单**这条行为保留（空 CSV 也会写成文件）。开机日志：

```
[NET] 存储介质 LittleFS · /triradio-stations.csv
[NET] 节目表 8 台 · 471/30720 字节 · 介质 LittleFS（30K 上限，台数不限）
```

**空列表安全**：一键清除后 `station_count=0`，`app_play_index()` / `app_next_station()` / `app_play_toggle()` / `app_set_mode(MODE_NET)` 全部加了 0 台保护（旧版 `idx %= 0` 会除零崩溃），屏上弹「电台列表为空 · 请在 WEB 导入 CSV」，WEB 会停掉正在播放的流并清空标题。WEB 的 `after_stations_change()` 还会在删台后把 `app.netIndex` 钳回合法范围。

> **首次升级注意**：`setup()` 里 `stations_init()` 必须排在 `app_state_load()` 之前（后者要读 `station_count` 和 `station_list[netIndex]`）。完整工程已排好；若只挑文件替换，请确认 `TriRadio-S3.ino` 已更新。

### 8.20 网络电台右卡片「播放 / 停止」下方显示 IP

按实机要求，在屏上网络电台页**右侧卡片**加一行设备 IP，方便不连串口、不开 WEB 也能直接看到浏览器该敲哪个地址。

**布局**（`netPanel` 相对坐标，右卡片 `x=154..304, y=0..174`）：

| y | 内容 | 颜色 |
|---|---|---|
| 4 | 正在播放 | 灰 `C_DIM` |
| 24 | 台名 | 紫 `C_NET` |
| 48 | StreamTitle 曲目（`等待曲目…` 占位静止；★超边单向向左循环滚动见 §8.32★） | 灰 |
| 68 / 88 | 缓冲百分比 / 进度条 | 白 / 紫 |
| 104 | `128k · AAC · 44k` | 灰 |
| **126** | **`● 播放 03:24` / `○ 停止 03:24`** | 白 `C_TEXT` |
| **146** | **`IP 192.168.4.1`（新增；开机占位为 `IP 0.0.0.0`）** | **紫 `C_NET`** |
| 164..174 | 底部留白 10px | — |

新标签 `netIpLbl` 为 `138×18`，与上方各行同宽同左边界，落在播放行正下方 2px 处，**不撑高卡片、不与其他行交叠**；沿用 `mk_label()` 的 `LV_LABEL_LONG_CLIP`，不会像早期那样换行压住下面控件。

**内容来源**：`app.ipStr[16]`，由每秒 `app_tick_1s()` 调 `wifi_mgr_ip()` 刷新：

- STA 连上外部 WiFi → `WiFi.localIP()`（如 `192.168.1.42`）
- 热点模式 → `WiFi.softAPIP()`（默认 `192.168.4.1`，也就是配网时浏览器该开的地址）
- WiFi 未连接 / 已在「收音」模式下被关闭 → `0.0.0.0`，屏上显示 `IP 0.0.0.0`，表示当前没有可用地址

**防裁字**：MiSans 16px 下 `IP 255.255.255.255` ≈ 144px，超过 138px 标签宽会被 CLIP 切掉末位。所以 `ui_update()` 判断 `strlen(app.ipStr) <= 12` 才加 `IP ` 前缀；超长地址（最长 15 字符的 IPv4）自动省略前缀只显示纯地址（≈126px，安全）。`set_text()` 走上一轮的差异更新，IP 不变时不会触发 SPI 重绘，不影响屏幕抖动治理。

> 本轮**没有新增任何汉字或符号**：`IP`、数字、点都在原有字库的 ASCII 覆盖区内（已校验 `0x20–0x7E` 全覆盖），`misans_16.c` **无需替换**。WEB 后台状态卡原有「IP / 时间」行保持不变。

### 8.21 强度卡 ST 位置超格（实拍复核）

实拍图里右上角的青色 `ST` 紧贴卡片边缘、像要越出格子。复核 `ui.cpp` 后确认**不是错觉，有三处越界**，且固件与离线预览的坐标本来就不一致：

| 项 | 旧值 | 问题 |
|---|---|---|
| 强度卡 | `mk_box(fmamPanel, 202, 0, 110, 72)` | 右边界 **312**，而 `fmamPanel` 只有 304 宽（`scrMain x=8..312`），超出 8px，屏幕右边一点留白都没有。离线预览一直画的是 102 宽，两边对不上 |
| `stLbl` | `(274, 4, 32, 18)` | 右边界 **306**，超出面板 2px；文字实际落在屏幕 x≈282..301，贴着屏幕最右侧 |
| `stLbl` 宽度 | 32px | `MONO` 在 MiSans 16px 下实测 **51px**，`LV_LABEL_LONG_CLIP` 会把它裁成 `MON`，单声道时更像「被格子切掉」 |

`信号强度` 64px + `MONO` 51px = 115px，而卡片内容区只有 90px —— **同一行放不下**，所以必须取舍。

**修复后的布局**（卡片收回 `202..304`，内容区统一 `208..296`，左右各留 6/8px）：

| 行 | 坐标（面板内） | 宽度 | 说明 |
|---|---|---|---|
| 标题 | `208, 4` | **32** | 四字 `信号强度` → 两字 **`强度`**（32px），给右侧腾出空间 |
| `ST / MONO` | `242, 4` | **54** | **右对齐** `LV_TEXT_ALIGN_RIGHT`，右端钉在 296；`ST` 19px、`MONO` 51px 都完整，右端距卡片边界 8px |
| `58 dBμV` | `208, 30` | **88** | 实测 64.6px，宽裕；★§8.30 按实机要求下移 1.5 mm = 8 px（原 y=22）★ |
| 信号条 | `208, 54` | **88** | 与数值同宽右边界 |

右对齐是关键：不管显示 2 字符还是 4 字符，右端位置固定，不会随文案长度左右跳，也不会压到左边标题。颜色联动（`lv_obj_set_style_text_color(stLbl, ac)`）、`set_text()` 差异更新、`show()` 切换都保持不变，不影响之前治好的屏幕抖动。

> **后续变更（§8.30）**：`58 dBμV` 一行按实机要求下移 **1.5 mm**，即 `22 → 30`（`MM_TO_PX(15) = 8`）。标签底 52、信号条 `y=54`，仍留 2px；标题、立体声/单声道、信号条、颜色联动全部未动。

> **若想保留「信号强度」四字**：`ST` / `MONO` 是纯 ASCII，可把 `stLbl` 的字体单独换成 `lv_font_montserrat_12`（`MONO` ≈30px），标签设 `(266, 6, 30, 16)` 右对齐即可，不需要中文字库。代价是 ST 比标题小一号。当前版选了「统一 16px + 缩短标题」。

字库说明：本轮屏上文案 `强度` 是原 `信号强度` 的子集，`ST/MONO` 在 ASCII 覆盖区，**不换 `misans_16.c` 也能正常显示**；但新写的注释里出现了几个此前没收录的汉字，为保持「字库 = 源码扫描结果」一致，仍重生成了 891 字形一起交付。离线预览第 ① / ② 屏标题同步改为 `强度`。（891 字形是当时的版本；后来在 §8.22 扩充到 4010 字形。）

> **后续变更**：§8.25 把主字库降为 4bpp 解决编译超限；§8.26 按实机要求把屏上 `ST/MONO` 换成中文「立体声 / 单声道」。两态中文都是 3 字 48px，比旧 `MONO` 的 51px 还窄，本节的 54px 右对齐标签与全部坐标**一字未改**就能完整放下——这也是当时选 54px 而非贴着 51px 留余量的好处。

### 8.22 扩充中文字库（891 → 4010 字形）

按实机要求「增加更多字」。**只改字集与生成脚本，UI 布局、字号、颜色、基线、lv_conf.h 一律不动**——屏上看到的效果和之前完全一样，只是能显示的汉字多了 4 倍多。

**从「只扫源码」改成「常用字集」**

| | 旧（source） | 新（common，默认） |
|---|---|---|
| 字形总数 | 891（后为 879） | **4010** |
| 汉字数 | ~751 | **3759** |
| 位图 | 201 KB | **970,413 B（0.93 MB）** |
| `misans_16.c` | 1.04 MB | **5.03 MB 文本** |
| 编译后常量 | ~130 KB | **~1.0 MB** |

> **以上表格是 8bpp 时代的数值**。§8.25 起因 3MB APP 分区编译超限，位深度降为 **4bpp**：字形仍是 4010（汉字 3759），位图 970,413 → **485,617 B**，`misans_16.c` 5.03 → **2.62 MB 文本**，编译后常量 ~0.5 MB。字集覆盖范围一点没变，下面的「为什么停在 3755」推导是按 8bpp 算的，4bpp 下余量更宽裕。

新字集 = `ASCII(95) + GB2312 一级汉字(3755) + 常用标点/希腊/圈号/罗马数字(~90) + 工程源码扫描字符`。GB2312 一级 3755 字是国家《现代汉语常用字表》3500 字的**超集**，覆盖日常简体中文的 99.9% 以上，所以 CSV 导入的任意常见中文台名、SSID、备注、节目名都不会再出豆腐块。

**为什么恰好停在 3755 字，不一次收全 6763**

`lv_conf.h` 里 `LV_FONT_FMT_TXT_LARGE 0` 时，LVGL 8.4 的 `lv_font_fmt_txt_glyph_dsc_t.bitmap_index` 是 **`uint32_t : 20`** 位字段，位图最大 `0xFFFFF`（1,048,575 B）。实测：

```
ASCII+一级3755     945,585 B   OK
+常用标点+源码      970,413 B   OK（余量 78 KB）
GB2312 全 6763   1,720,477 B   溢出，索引会被静默截断 → 后面字形全部错位
```

生成脚本现在会**先算完位图再检查**，超限直接给出中文报错和修复步骤，不会产出坏字库。`misans_16.c` 头部也带 `#if LV_FONT_FMT_TXT_LARGE != 0 #error` 双保险。

**三种字集 + 按需补字**（都在 `tools/gen_misans_font.py`）

```bash
# 默认：常用 3755 字（当前交付版，LARGE=0，无需改 lv_conf.h）
MISANS_TTF=tools/fonts/MiSans-Regular.ttf python3 tools/gen_misans_font.py

# 只扫源码，回退成 879 字形的小字库（对比 / 省 Flash）
MISANS_CHARSET=source python3 tools/gen_misans_font.py

# 追加自己要的繁体 / 生僻字 / 日文假名（★最实用★）
MISANS_EXTRA="曦鑫淼馨龍灣臺體育廣東電臺" python3 tools/gen_misans_font.py

# GB2312 全 6763 字：必须同时开 LARGE 并改配置
MISANS_CHARSET=full MISANS_LARGE=1 python3 tools/gen_misans_font.py
#   → 再把 lv_conf.h 的 LV_FONT_FMT_TXT_LARGE 改成 1
#   → 常量 ~1.7 MB，标准 3MB app0 大概率不够，需自定义分区表把 app0 调到 4MB
#   → misans_16.c 会变成 ~9 MB 文本，首次编译更慢
```

> 字库是**编译期静态**的，改完脚本必须重新生成并重新烧录；WEB 里运行时导入的台名不会因为脚本改了就自动变出来。

**顺带修掉的两个真问题**

1. **自累积**：旧版 `collect_chars()` 会扫描所有 `.c`，包括 `misans_16.c` 自己；字库注释里那几千个汉字又被扫回来源码字符集，导致 `MISANS_CHARSET=source` 永远退不回小字库（实测曾错误地生成 3960 字形）。现在源码扫描排除 `misans_*.c`，`glyph_dsc` 注释也改成纯 ASCII 的 `U+XXXX`，`source` 正确回到 879 字形。
2. **自检图第四行被吞**：自检渲染的画布高度从 120 改到 200，但绘制边界还硬编码 `Y < 120`，新增的「扩字抽样」行一个像素都没画出来。现在改用画布常量，并换成确定在库内的一级常用字（春夏秋冬 / 风雨雷电 / 江河湖海…）。

**校验**（`_check/test_font_coverage.py`，19 项全过）：`unicode_list` 严格升序且无重复、`rcp` 全在 `uint16_t`、`bitmap_index` 单调且最大 970,285 < 2²⁰、GB2312 一级 3755 字零缺、4 类常用台名/设置词零缺字、源码全部 BMP 非 ASCII 字符零缺字、ASCII 0x20–0x7E 全覆盖。全工程 12 个编译单元语法预检通过（`gcc -fsyntax-only` 编译 5 MB 字库约 1 分钟）。

**不覆盖的部分**：GB2312 二级生僻字（3008 个，本版只命中源码里用到的 4 个）、繁体字、日文假名、韩文、emoji（`> U+FFFF`，SPARSE_TINY 的 16-bit rcp 装不下）。这些用 `MISANS_EXTRA` 或 `full` 模式补。屏上显示不受影响，只是极少数冷门字会留空。

### 8.23 网络电台台名：只有超宽才滚动

实拍圈出右卡片「正在播放」下方那行紫色台名（如 `中央 音乐之声`）。原来它和所有 label 一样是 `LV_LABEL_LONG_CLIP`：CSV 导入的长台名会被**直接裁掉后半截**，看不到全名。改成 `LV_LABEL_LONG_SCROLL` 后，按实机要求进一步明确为：**短台名完全静止，只有宽度真的超过标签时才滚动**。

**判据是像素宽度，不是字符数**：LVGL 用当前字体（MiSans 16px）实测文本宽度，与固定标签宽 138px 比较。MiSans 实测：

| 台名 | 实测宽 | 与 138px 比 | 行为 |
|---|---|---|---|
| `中央 音乐之声` | 100.6 px | 未超 | **静止**，完整显示 |
| `交通广播` / `列表为空` | 64.0 px | 未超 | **静止** |
| CSV 长台名（`netPs[96]` ≈ 30 汉字） | ≈ 480 px | 超宽 | 水平往返滚动，两端停顿，完整可读 |

**改法**（`ui.cpp`，宏集中在配色区）：

| 宏 | 默认 | 说明 |
|---|---|---|
| `NET_PS_SCROLL_MODE` | `LV_LABEL_LONG_SCROLL` | 台名往返滚动；★曲目行另有 `NET_TITLE_SCROLL_MODE = LV_LABEL_LONG_SCROLL_CIRCULAR`（单向向左循环，§8.32）★ |
| `NET_PS_ALWAYS_SCROLL` | **`0`** | ★「仅超宽才滚、短名静止」★ 设 `1` 才回到上一版：尾部补 `NET_PS_SCROLL_GAP` 个空格，让短名也形成跑马灯 |
| `NET_PS_SCROLL_GAP` | `24` | **仅 `ALWAYS=1` 时生效**。空格 4.6px × 24 ≈ 110px；最短台名 64px + 110px = 174px > 138px，必然启动滚动 |
| `UI_SCROLL_BUF`（`ui_scroll.h`） | `192` | 显示串缓冲，容纳 `netPs[96]` / `netTitle[64]` + 间隔；§8.30 起按标签各存一份 |
| `NET_PS_LABEL_W/H` | `138 / 22` | 固定宽高，创建处与切台重置处共用，避免两处硬编码漂移 |

创建时在 `mk_label()` 之后单独覆盖 `lv_label_set_long_mode(netPlayingLbl, NET_PS_SCROLL_MODE)` 并**重钉一次 `lv_obj_set_size`**——LVGL 的滚动动画只在「对象宽度固定且小于文本宽度」时启动，自适应宽度（LV_SIZE_CONTENT）会永远不滚；反过来短文本就不会创建动画。滚动是水平平移，不换行、不撑高对象，下面的 ICY 标题 / 缓冲条 / 码率 / 播放计时 / IP 行绝对坐标全部不受影响。

**两个必须避开的坑**：

1. **不能用通用 `set_text()` 做差异比较**：滚动/DOT 类长模式下 LVGL 可能就地改写内部文本缓冲区，`lv_label_get_text()` 返回值与传入串不相等 → `ui_update()` 每 200 ms 都会重写文本 → **动画被反复重启，看起来卡在原地**。这个标签专用滚动写入函数（§8.30 起为 `ui_scroll.h` 的 `ui_scroll_set()`），只比较自己构造的显示串缓存，台名不变就完全不碰 LVGL。
2. **从超宽台名切回短台名要显式归零**：`ui_scroll_set()`（原 `set_scroll_text()`）在文本变化时先切 `LV_LABEL_LONG_CLIP`（LVGL 内部会 `lv_anim_del()` 并把 `offset_x/y` 归零）、写入新文本、再切回 SCROLL 并重钉宽高。这样既清掉旧动画与残留偏移，又强制 LVGL 按新文本重新判定「是否超宽」。只在切台 / 导入 CSV 改名时执行一次，静止时零开销。

**顺带修的容量瓶颈**：`app.netPs` 原来只有 `32` 字节，中文 UTF-8 一个字 3 字节，约 10 个汉字就被截断——CSV 长台名根本进不到显示层，超宽了也没内容可滚。已扩到 `96`（约 30 汉字），`web.cpp` 状态 JSON 的 `freqText` 同步扩到 96。所有写入处都用 `sizeof(app.netPs)`。

**开销与配置**：滚动动画由 LVGL 内置 anim 驱动（依赖 `LV_USE_ANIM`，8.4 内部默认 1，随包 `lv_conf.h` 未关闭它），只 invalidate 这 138×22 的小区域，不是整屏重绘，不会让之前修好的屏幕抖动回来；速度由 `LV_LABEL_DEF_SCROLL_SPEED`（默认 30）控制。切到 FM/AM 时该面板被 `show()` 隐藏，动画不绘制，开销可忽略。短台名静止时连动画对象都不创建，比上一版更省。

> ★ **后续变更（§8.30 → §8.32）** ★：上面「只改台名这一行」已不成立。灰色 ICY / StreamTitle 曲目行（`netTitleLbl`）现在也改成「仅超宽才滚」：长曲目不再被 CLIP 裁掉后半截，短曲目与 `等待曲目…` 占位静止。实现抽到 `ui_scroll.h`，**两行各持一份缓存 / 宽高 / 滚动模式**（旧版单一全局缓存直接复用会互相打断动画）。台名仍往返；★§8.32 起曲目改为单向向左循环★。详见 §8.30 / §8.32。

离线预览第 ③ 屏与该要求同步：用 JS 量 `scrollWidth > clientWidth` 等价判定，短名静止、长文本才挂 CSS 动画；§8.30 起动画位移改为按实际超出宽度 `--mq-shift` 计算，保证能滚到全文末尾。★§8.32 起两行动画分开★：台名仍 `mq` 往返，曲目改 `mqcirc` 单向向左循环（两份文本 + 24 px 间隔无缝接回）。页面底部另附「短台名静止 / CSV 长台名滚动 / StreamTitle 向左循环 / 向左滚到中段」对照演示。

### 8.24 WEB 导入后重启不丢（持久化介质从 NVS 改为文件系统）

按实机要求「WEB 网络电台改为导入后重启不丢」。上一版其实**已经做了持久化**，但用错了介质，大列表导入后重启会丢——这不是漏写，是写不进去。

**真因：默认 NVS 分区只有 20 KB，装不下 32 KB 分块**

| 事实 | 依据 |
|---|---|
| arduino-esp32 默认分区表 `nvs, data, nvs, 0x9000, 0x5000` = **20480 B** | 官方 `default.csv` / `default_16MB.csv` |
| NVS 单个 string 上限 **4000 B**；官方明确「大字符串、频繁重写的数据应改用文件系统」 | 乐鑫 NVS / Preferences 文档 |
| NVS 每次写都保留旧副本直到页压缩，实际可用比 20 KB 更小 | NVS 空间占用说明 |

旧实现把规范 CSV 分成 `16 × 2000 B = 32000 B` 写进 `tristations` 命名空间。写到第 7~8 块 `putString()` 返回 0（空间不足），`nvs_save()` 在失败点提前 `return false`——**但 `csvlen` / `csvn` 是函数最后才写的**，于是 NVS 留下「旧块数 + 部分新块」的不一致状态。重启 `nvs_load()` 读出新旧混合内容，解析失败 → `s_initialized=false` → **回退默认清单**。列表小的时候侥幸能存下，所以这个 bug 只在导入较多台时暴露。

**修复：整份 CSV 写成一个带校验的文件**

| 环节 | 做法 |
|---|---|
| 介质探测 | `LittleFS.begin(true)` 优先（对应 `Huge APP` 方案的 `spiffs` 分区）；失败再 `FFat.begin(true)`（对应 `16M Flash (3MB APP/9.9MB FATFS)` 方案的 `ffat` 分区）。两种标准 16MB 方案都覆盖，无需改分区表。两个头文件用 `__has_include` 条件包含，精简版 core 若缺其中一个也能编译，最差降级 NVS |
| 文件格式 | 16 B 头 `TRS1 + len + FNV-1a hash + rsv` + CSV 原文，写在 `/triradio-stations.csv` |
| 原子写 | 先写 `.tmp` 并回读校验 → 删旧文件 → `rename` → 正式文件再回读一次，逐字节比对 |
| 掉电恢复 | 若正式文件缺失但 `.tmp` 完整，开机自动 rename 回来 |
| 损坏兜底 | 头或哈希对不上就忽略该文件，安全回退默认清单，绝不载入乱码 |
| 旧数据迁移 | 开机若文件不存在但 NVS 里有旧列表，解析后写进文件；**只有写成功才 `clear()` 掉 NVS**，两头不会都空。你之前导入过的台不会因换介质丢失 |
| 降级 | 自定义分区表完全没有文件系统分区时，仍用 NVS，但容量限 **12 KB** 并在报告里提示换带 SPIFFS/FATFS 的分区方案 |

`stations_init()` 顺序变成：**文件 → .tmp 恢复 → 旧 NVS 迁移 → 默认清单**。顺手修了一个真 bug：`s_initialized` 是 static，重复载入时没清零会让「损坏回退默认」失效；现在每次载入先释放旧视图、重置状态。

**WEB 当场给你凭据，不用等重启才知道**

- 卡片新增「持久化介质」行：`LittleFS /triradio-stations.csv · 已落盘校验 · 重启保留`；写入失败变红 `★未落盘·重启会丢★`
- 导入结果全文：`成功：1432 台 · 文件 30720/30720 字节 · 已存 LittleFS/... · 回读校验通过 · 重启保留`
- `/api/stations/info` 与操作返回新增 `storage` / `path` / `verified` / `received` 字段
- **防 POST 静默截断**：`web_begin()` 收集 `Content-Length`，导入时与 `arg("plain")` 实际长度比对，不一致直接拒绝并写明「声明 N 字节，实际只收到 M 字节」，不写入半份列表；前端也用 `received` 与发送字节数做二次提示

**一个顺带修掉的边界 bug**：`stations_add/remove/clear` 的输入是「当前列表 + 一行」，恰好 30K 导入后规范 CSV 是 30744 B，旧版 `commit()` 又套一次 30K 输入硬限 → **导入完就无法再加台**。现在 `commit(..., external)` 区分：只有 WEB 导入的文件卡 30K，内部增删改按介质容量（64K）判断。

**验证（PC 端真实编译运行 `stations.cpp` + 内存文件系统桩，45 项断言全过）**

```
ok : 30K 导入已落盘（不是只在内存里）
ok : 写后回读逐字节校验通过
ok : ★重启后 30K 列表台数不变（旧 NVS 方案在这里会丢）★   ← 1432 台
ok : ★清除后重启仍是 0 台（空文件被正确识别）★
ok : ★小列表导入后重启完整保留★
ok : 校验头损坏时安全回退默认清单，不载入乱码
ok : ★.tmp 未完成的写入在下次开机被恢复★
```

桩把文件存在进程内 `std::map`，跨 `stations_init()` 调用保留，等价于「写进 flash 后重启」。

**上机验证顺序**：导出 CSV 备份 → 导入自己的列表（看「已存 LittleFS · 回读校验通过 · 重启保留」）→ **拔电/按复位重启** → 看串口 `[NET] 存储介质 …` 和节目表台数 → WEB 刷新，`/api/stations/info` 的 `verified:true`。若串口显示 `NVS(降级)`，说明当前分区方案没有文件系统分区，请换 `Huge APP (3MB No OTA/1MB SPIFFS)` 或 `16M Flash (3MB APP/9.9MB FATFS)` 后重新烧录（分区表变化会清空 NVS，先导出备份）。

> 本轮（§8.24 当时）**没有新增任何汉字或符号**，注释里用到的字都在上一轮 4010 字形（GB2312 一级 3755）里，已用 `tools/check_font.py` 复验「源码全部 BMP 非 ASCII 字符零缺字」→ 那一版 `misans_16.c` 不需要替换。**下一轮 §8.25 因编译超限改为 4bpp，字库文件需要替换**（字集不变，只是位深度变了）。`lv_conf.h`、`ui.cpp`、`display.cpp` 一直都不用动。

### 8.25 编译超限：`Sketch uses 3415206 bytes (108%)` / `text section exceeds available space`

```
Sketch uses 3415206 bytes (108%) of program storage space. Maximum is 3145728 bytes.
Global variables use 120484 bytes (36%) of dynamic memory, leaving 207196 bytes ...
text section exceeds available space in board
```

**先读这两个数字**：超的是 **Flash / program storage（108%）**，不是内存。`Global variables` 才 36%，RAM 非常宽裕。所以你贴的 Arduino 官方优化文档里「少用 String 拼接、用 `F()` 宏、缩小变量类型、减少数组尺寸」主要是省 **RAM** 的思路，对这条报错帮助有限；真正对得上的是文档里的「避免引入大库」「把常量数据紧凑化 / 放到存储里」——本工程占地方的就是一个 **970 KB 的字体常量数组**，它编译进 `.rodata`，直接算进 Flash。

**根因**：上一轮把中文字库从 891 扩到 **4010 字形**（GB2312 一级 3755 常用字），`glyph_bitmap[]` 从 201 KB 涨到 **970,413 B**，加上 `glyph_dsc` / `unicode_list` 约 1.0 MB 常量。加上 LVGL 8.4、ESP32-audioI2S、WebServer、LittleFS/FFat、TEF6686 补丁表等，整包 3,415,206 B，把 Arduino 默认 **3MB app0（3,145,728 B）** 撑爆 **269,478 B**。N16R8 是 16MB Flash，这个 3MB 上限只是分区表划的，不是硬件限制。

#### 方案 A（本补丁默认，推荐）：字库 8bpp → 4bpp

**字形一个不少，还是 4010 个 / 汉字 3759 个**，只把每个像素的灰度从 256 级降到 16 级。LVGL 8.4 官方支持 `bpp=4`，`lv_font_get_bitmap_fmt_txt()` 会在取字形时自动展开成 A8，调用方（我们的 `ui.cpp`）完全无感，`lv_conf.h` 一个字都不用改。

| | 8bpp（旧） | **4bpp（本版）** |
|---|---|---|
| 字形数 | 4010 | **4010（不变）** |
| 汉字数 | 3759 | **3759（不变）** |
| `glyph_bitmap[]` | 970,413 B | **485,617 B** |
| `misans_16.c` 文本 | 5.03 MB | **2.62 MB** |
| 编译后常量 | ~1.0 MB | **~0.5 MB** |
| 整包预估 | 3,415,206 B（108%） | **约 2,930,410 B（93%）** |

省 **484,796 B**，超出量只有 269,478 B，留约 215 KB 余量。`preview/字体bpp对比.png` 是同一段中文的两倍放大对照，16px 下只有抗锯齿边缘差 1 级灰度，笔画和可读性一致。

**4bpp PLAIN 打包规则**（`tools/gen_misans_font.py` 的 `pack_4bpp()`）：位图按行存放，每行 `ceil(box_w × 4 / 8)` 字节，行内像素 **MSB first**（第 x 个像素占字节 `x//2` 的高 4 位 / 低 4 位）。为避免不同 LVGL 版本用 `floor` 还是 `ceil` 算每行字节数的差异，**所有 `box_w` 一律补成偶数**（右侧补一列全透明像素），这样每行永远是精确的 `box_w/2` 字节；`adv_w` / `ofs_x` 不变，绘制结果一致。

> 自检不是只查数组长度：把生成的 `.c` 按 LVGL 的解压规则逐像素还原，再按 LVGL 绘制公式画一遍中文（`preview/字体自检图.png`），打包规则错了立刻会变花屏。`tools/check_font.py` 还逐字形核对「位图段长 == `(box_w/2)*box_h`」、抽样 31 个汉字与 PIL 原始 A8 渲染比对（最大误差 15/255，即 4bit 量化的理论值）。`lv_font_get_bitmap_fmt_txt()` 的 `bitmap_out` 契约是「存放输出 A8 位图的数组」，本字库最大字形 22×18 = **272 B**，远小于 LVGL 为 48px 内置字体准备的缓冲，不会溢出。

**切回 8bpp**（若以后换了 4MB 分区、想要 256 级灰度）：

```bash
MISANS_BPP=8 MISANS_TTF=tools/fonts/MiSans-Regular.ttf python3 tools/gen_misans_font.py
```

`MISANS_CHARSET=full`（GB2312 全 6763 字）在 4bpp 下位图约 0.86 MB，仍在 20-bit `bitmap_index` 的 1MB 限内，不用改 `LV_FONT_FMT_TXT_LARGE`；8bpp 下约 1.72 MB 才需要 `MISANS_LARGE=1` + 改配置。

#### 方案 B（可选，不动固件）：把 app0 改成 4MB

只在你想保留 8bpp 画质、或以后继续加功能时用。随包给了 `tools/partitions_4mb_app.csv`：

```csv
# Name,   Type, SubType, Offset,   Size,     Flags
nvs,      data, nvs,     0x9000,   0x5000,
otadata,  data, ota,     0xe000,   0x2000,
app0,     app,  ota_0,   0x10000,  0x400000,   # 4 MB = 4194304 B
spiffs,   data, spiffs,  0x410000, 0xBF0000,   # 剩余约 12 MB
```

用法二选一：
1. 复制到 **`TriRadio-S3/` 根目录并改名为 `partitions.csv`**（与 `.ino` 同级）。arduino-esp32 会优先使用 sketch 目录里的 `partitions.csv`；**编译输出里的 `Maximum is …` 必须变成 4194304**，若仍是 3145728 说明没生效，改走第 2 种。
2. 把 csv 放进 `Arduino15/packages/esp32/hardware/esp32/<版本>/tools/partitions/`，再在 `boards.txt` 里照现有条目加一项（`build.partitions=` 指向文件名、`upload.maximum_size=4194304`），重启 IDE 后在「Partition Scheme」下拉里选新项。

> ⚠️ **改分区表会清空 NVS 和文件系统分区**：刚导入的电台列表、WiFi 密码、音量/亮度等设置都会没。操作前先在 WEB「导出 CSV」备份，并记下 WiFi 密码；烧录后重新配网、重新导入。这也是把方案 A 作为默认的原因——它只需要换两个字库文件，**现有数据、设置、电台列表全保留**。

#### 还能再省一点（可选，本补丁未改）

- `lv_conf.h` 里 `LV_FONT_MONTSERRAT_20` / `_32` 本工程**没有引用**（实际只用了 14 / 16 / 48），改成 `0` 可省约 20–30 KB。改完记得把 `lv_conf.h` 重新整份覆盖到 `libraries` 根目录。
- 若确定只用 `Huge APP`（spiffs 分区），可把 `stations.cpp` 里的 `TRS_HAS_FFAT` 固定为 0，不链接 FFat/FATFS 库。
- Arduino IDE 默认已按 `-Os` 编译，不用再折腾优化选项。

#### 验证状态

字库 **19 项校验全过**（新增：bpp=4、所有 box_w 偶数、每字形段长精确等于 `(box_w/2)*box_h`、位图 <1MB、4bpp 解压与 8bpp 原始渲染像素级比对），全工程 **12 个编译单元语法预检通过**，stations 模块 **45 项断言全过**，离线预览与自检图重建目检正常。

> **重要**：沙盒没有 ESP32 工具链，**无法在 Arduino IDE 真机编译**。上表的 2,930,410 B 是按「3,415,206 - 484,796」的字库体积差推算；实际链接期还受对齐、其他常量变化影响，请以你 IDE 里那行 `Sketch uses …` 为准。换完两个字库文件直接「验证」一次即可，若还差几 KB，按上面的可选瘦身项再关两个 Montserrat 字体。

### 8.26 屏上「立体声 / 单声道」+ 模式标签页居中加粗

按实机要求处理屏幕侧两处文案与排版，**WEB 后台不动**。

#### ① 强度卡右上角：`ST` → `立体声`，`MONO` → `单声道`

| | 旧（ASCII 缩写） | 新（中文全称） |
|---|---|---|
| 立体声态 | `ST` 19 px | **立体声 48 px** |
| 单声道态 | `MONO` 51 px | **单声道 48 px** |

MiSans 16px 实测：三个汉字各 16 px，`立体声` 与 `单声道` 都是 **48 px**，比旧 `MONO` 的 51 px 还窄。§8.21 修超格时把 `stLbl` 设成 `(242,4,54,18)` 右对齐、右端钉在 x=296，54 px 标签留了 3 px 余量——正好完整放下中文，**坐标、右对齐方式、颜色联动、差异更新全部一字未改**。标题「强度」占 208..240，中文状态文本左端 248，中间留 8 px，不重叠、不出格。两态字数相同，切换时右端位置完全不跳。

> 只改屏上：`ui.cpp` 的 `set_text(stLbl, app.stereo ? "立体声" : "单声道")` 与创建处初始值。WEB 后台 `/api/status` 的 `stereo` 字段与页面上那行 `ST/MONO` 保持英文，需要同步中文说一声即可。AM 模式下 `stLbl` 本来就不隐藏，现在显示「单声道」，语义也正好对。

#### ② 状态栏模式标签页：文字居中 + 适当加粗

状态栏左上角那个随模式切换的 chip（`FM 调频` / `AM 调幅` / `网络电台`），旧值是 `(14,4,76,16)` **左对齐**、Regular 字重，文字偏在 chip 左侧，三种文案长度不同时显得左右不齐。

**居中**：把 label 改成与 `chipBg` 同 x 同宽 —— `mk_label(scrMain, 8, 4, 84, 16, ...)` + `lv_obj_set_style_text_align(chipLbl, LV_TEXT_ALIGN_CENTER, 0)`。三种文案（59.9 / 61.3 / 64.0 px）都按 chip 中心 x=50 自动居中，不随字数左右跳；`LV_LABEL_LONG_CLIP` 保持单行，不撑高、不影响时钟与 WiFi 两栏。

**加粗**：主字库 `misans_16` 只有 MiSans-Regular 一个字重。整包换成 Medium 要重新生成 4010 字形、把刚压到 93% 的 Flash 又撑回去，完全不划算。所以单独生成一个**只含 118 字形的小加粗字体** `misans_16m.c`：

| | 主字库 `misans_16` | 加粗小字库 `misans_16m` |
|---|---|---|
| 用途 | 全界面中文 | **仅状态栏 `chipLbl`** |
| 字重 | MiSans-Regular | MiSans-**Medium** |
| 字形数 | 4010 | **118**（ASCII 全集 + 三个模式名 + 状态中文） |
| bpp | 4 | 4（同格式、同 20-bit 索引约定） |
| 位图 | 485,617 B | **8,294 B（8.1 KB）** |
| `line_height / base_line` | 18 / 4 | **18 / 4（完全一致，chip 行不跳动）** |

`ui.cpp` 加一行 `LV_FONT_DECLARE(misans_16m);`，只把 `chipLbl` 的字体从 `&misans_16` 换成 `&misans_16m`，**其余所有 label 仍是 Regular**。`misans_16.c` 一个字节都不用换，Flash 只多约 **9 KB**（编译体积从预估 2,930,410 B → 约 2,939,704 B，仍是 93%）。

**字重来源**（`tools/gen_misans_medium.py` 自动按优先级选，生成的 `.c` 头部会注明用了哪种）：

1. `MISANS_MEDIUM_TTF` 环境变量
2. `tools/fonts/MiSans-Medium.ttf`
3. 常见系统路径 `/usr/share/fonts/truetype/misans/MiSans-Medium.ttf`
4. 都没有 → 回退 `MiSans-Regular + Pillow stroke_width=1` 描边模拟（视觉接近 Medium，仍明显比 Regular 粗）

交付包里的 `misans_16m.c` 是**已经生成好的 Medium 版**，直接编译即可，不需要额外字体源；只有以后想重新生成、且想保证完全一致的真 Medium 字重时，才把 `MiSans-Medium.ttf` 放到 `tools/fonts/`。

> **编译注意**：`misans_16m.c` 放在 sketch 根目录（与 `.ino` 同级），Arduino IDE 会自动编译同目录的 `.c` 文件，不需要改 Makefile、`#include` 或 `lv_conf.h`。文件里 `glyph_bitmap` / `glyph_dsc` / `cmaps` / `font_dsc` 都是 `static`，与 `misans_16.c` 的同名 static 变量分属不同编译单元，不会冲突；只有导出的 `lv_font_t misans_16m` 是全局且名字不同。

`preview/字体加粗对比.png` 是 Regular 主字库 vs `misans_16m` 三个模式名的逐像素对照；离线屏上预览第 ① ② ③ 屏的 chip 与强度卡文案已同步，页面底部附本轮改动说明。

#### 验证状态

- `tools/check_font.py` 扩展到 **28 项全过**：除原有主字库 19 项外，新增小字库 9 项（bpp=4、`LV_FONT_FMT_TXT_LARGE` 校验、unicode_list 升序、ASCII 全覆盖、**三个模式名所有字符零缺字**、每字形段长精确等于 `(box_w/2)*box_h`、位图/索引在 20-bit 限内、位图仅 8.1 KB、导出名 `misans_16m`、`line_height=18` 一致）。
- **13 个编译单元** C++/C 语法预检全过（比 §8.25 多一个 `misans_16m.c`）。
- 主字库源码扫描「全部 BMP 非 ASCII 字符在库」仍通过 → 本轮新增的中文注释都在 4010 字库内，**`misans_16.c` 不需要替换**。
- stations 模块 45 项断言回归全过；离线预览重建目检：FM 屏「立体声」、AM 屏「单声道」、三个 chip 居中加粗。
- MiSans 16px 实测 8 组宽度（立体声/单声道 48 px、三个模式名 59.9/61.3/64.0 px），均落在 54 px / 84 px 容器内。

> 沙盒无 ESP32 工具链与实屏，未替你烧录实测。烧录后重点看：状态栏三种模式切换时文字始终居中不左右跳、字重明显比正文更实、FM 屏强度卡右上「立体声」完整不贴边、切到单声道时右端位置不动。

### 8.27 StreamTitle 取不到 / 设置页品牌名

#### ① 屏上网络电台那行「StreamTitle 获取不到信息」——真因是取错字段

ESP32-audioI2S **3.x** 的 `Audio::msg_t` 有两个字符串字段，官方 wiki 的回调示例就是：

```cpp
void my_audio_info(Audio::msg_t m){ Serial.printf("%s: %s\n", m.s, m.msg); }
```

| 字段 | 含义 |
|---|---|
| `m.s` | **事件来源标签**（`"StreamTitle"` / `"icy"` / `"id3"` …） |
| `m.msg` | **事件正文**，曲目名在这里 |

旧版 `on_audio_info()` 写的是 `snprintf(app.netTitle, ..., "%s", m.s)` —— 把**标签词**当成曲目显示，于是屏上那行一直停在占位或空白，看起来就是「StreamTitle 获取不到信息」。[citation:10][citation:13]

**现在改成取 `m.msg`**，并用与 `set_left_justified()` 同款的 SFINAE 兼容旧版只有 `.s`（内容）的 `msg_t`：

```cpp
template <typename T>
static auto info_text(const T& m, int) -> decltype(m.msg, (const char*)nullptr) { return m.msg; }  /* 3.x */
template <typename T>
static const char* info_text(const T& m, long) { return m.s; }                                    /* 旧版 */
```

#### 同时修掉的 4 个叠加问题

| # | 问题 | 修复 |
|---|---|---|
| 1 | `evt_name` / `evt_icydescription` / `evt_id3data` 和 `evt_streamtitle` 无优先级，先到的曲目会被后到的电台名/描述**覆盖** | 分级 `ICY(3) > ID3(2) > 电台名/描述(1) > 占位(0)`；低优先级只在还没有曲目时兜底，`net_audio_play()` 换台时清零，新台的低优先级信息才进得来 |
| 2 | 部分库版本给的是 ICY 原始块 `StreamTitle='Artist - Song';StreamUrl='';` | 新增 `extract_stream_title()`：单/双引号、裸值、`\'` `\"` `\;` `\\` 转义、键名大小写不敏感、去 `Title: ` 前缀；`StreamTitle='';` 空块与「只有 StreamUrl」返回 false，不覆盖已有曲目 |
| 3 | `netTitle[64]` 用 `snprintf` 硬截断会**切出半个 UTF-8 汉字**，尾部变豆腐块 | `trim_copy()` 按字符边界回退（`0x80..0xBF` 续字节判定），并把控制字符换成空格 |
| 4 | `quietLog` 默认开，串口完全没有 ICY 线索，无法判断是「库没发事件」还是「代码没接住」 | 新增运行时诊断 `NetIcyDiag`；**首次成功拿到曲目只打一行** `[ICY] 首次收到 icy：xxx`（开机一次性，不构成周期性 USB CDC 噪声，不破坏 §8.16 低噪声治理） |

另外：同一首歌每个 `metaint` 重复推送时用 `strcmp` 跳过，不增加 `titles`、不触发屏上重绘；`evt_bitrate` 明确排除，不再污染标题。占位文案统一为 `NET_TITLE_PLACEHOLDER = "等待曲目…"`（6 字 80 px，138 px 标签完整放得下）。

#### 怎么自己判断到底是哪一环

WEB 后台新增「**★ StreamTitle 曲目信息诊断**」卡片，实时显示当前曲目、本次连接收到的元数据次数、成功写入次数、来源、最后事件、原始串；两个按钮：

| 命令 | 作用 |
|---|---|
| `icytest` | 注入一条假 `StreamTitle='Fndsz Radio · 测试曲目';`，走**与真实回调完全相同**的解析链路 |
| `icydiag` | 把计数打到串口 + 回显，手动命令不受 `quietLog` 约束 |

`/api/status` 同步新增 `icyRx / icyTitles / icyEvent / icyRaw / icySource / icyPriority / icyAgeMs`。

**判读表**：

| 现象 | 结论 | 下一步 |
|---|---|---|
| 收到 **0 次**，屏上一直「等待曲目…」 | **该流本身不发 ICY/ID3 元数据** —— HLS(.m3u8)、普通 MP3 文件流、部分 HTTPS 流本来就只有音频没有曲目块 | 换 Shoutcast / Icecast 直链（带 `icy-metaint` 的）验证；不是固件 bug |
| 收到 **>0 次**但写入 **0 次** | 事件正文为空，或只有 `StreamTitle='';` 空块 | 看卡片「原始串」，确认服务器发的到底是什么 |
| 写入 **>0 次** | 链路已通 | 屏上没变就点 `icytest`；能显示 = 流的问题，不显示 = 屏显链路问题 |
| 旧固件烧回对照 | 会显示 `"StreamTitle"` 之类的标签词 | 正好反证本轮修复 |

> `icytest` 是这个修复里最有用的一键：**它把「库/流有没有给」和「屏上会不会刷」彻底分开**，不用再猜。

#### ② 设置页 `V12` → `Fndsz Radio`

`ui.cpp` 的 `setVerLbl` 改成 `setBrandLbl`。MiSans 16px 实测 `Fndsz Radio` = **88.9 px**（Medium 90.5 px），旧标签只有 76 px 会被 `LV_LABEL_LONG_CLIP` 裁成 `Fndsz Radi`。现在：

- 宽度 **96 px**、`x=216`（右端钉在 312，与 320 px 屏宽留 8 px）、`LV_TEXT_ALIGN_RIGHT`
- 字体复用 §8.26 的 **`misans_16m`**（Medium 等效小字库，ASCII 0x20–0x7E 全覆盖，`Fndsz Radio` 不需要任何新字形）→ **字库一个字节不改，Flash 零增长**，比正文更实，像个品牌标识
- 静音徽章从 84 px 收到 60 px（「已静音」48 px 够），右端 210 不与品牌重叠
- 左上角「**设置**」两字保留；WEB 后台 h1、`/api/status` 的 `fw`、串口开机横幅仍用 `TRIRADIO_VERSION = "V12"`，本轮只按「屏幕侧设置页」改这一处

> 方位说明：工程里这个 `V12` 标签实际在**标题行右侧 x=236**（左上角是「设置」两字）。本轮按点名的「V12 改成 Fndsz Radio」原位置替换并加宽；如果你要的是把品牌**挪到左上角**替换/并列「设置」，说一声即可，只动两行坐标。

#### 范围与验证

**没改**：`misans_16.c` / `misans_16m.c` / `lv_conf.h`（本轮新增中文注释全在 4010 字库内，复验零缺字）、颜色参数、强度卡中文状态、台名「超宽才滚」、音量 0–100、静音徽章、IP 行、CSV 30K 管理、导入重启不丢、V102 补丁、低噪声开关、`TRIRADIO_VERSION`。**编译体积仍是 §8.25 的 4bpp 瘦身版，约 93% / 3MB app0**，不需要重新处理 108% 超限。

> 屏上那行仍是 `LV_LABEL_LONG_CLIP`（138 px 约 8~9 个汉字），长曲目名会裁掉后半截；WEB 诊断卡能看到完整 `netTitle`（63 字节 UTF-8 安全截断）。要让它像台名一样「超宽才滚」，说一声复用 `set_scroll_text()` 即可。

校验：`_check/test_streamtitle.cpp` **真实编译并运行 `net_audio.cpp`（不是复制逻辑），42 项断言全过** —— 含「3.x 回调取 m.msg 而非 m.s」核心回归、单/双引号/裸值/转义/大小写、空块不覆盖、优先级互不覆盖、重复推送不重绘、UTF-8 边界合法、reset 清零、`icytest` 注入、bitrate 不污染、SFINAE 旧版回退。全工程 13 个编译单元语法预检通过，字库 28 项校验通过，stations 45 项断言回归通过，离线屏上/WEB 预览重建目检（设置页品牌完整不裁字、诊断卡数据齐全）。

> 沙盒无 ESP32 工具链与实屏，未替你烧录实测。烧录后重点看：切到网络电台几秒后屏上那行出现真实曲目、串口 `[ICY] 首次收到 icy：…`、WEB 诊断卡 `写入 >0`、设置页 `Fndsz Radio` 完整不裁字。


### 8.28 双链路响度对齐 / 取消 B 长按进设置页 / 100% 显示 MAX

按实机三项要求一起处理，其中**响度不一致是真 bug，且根因不在解码器或功放**。

#### ① FM/AM 切到网络电台声音偏小 —— 两条链路的物理含义不同

| | TEF6686 `AUDIO_Set_Volume` | ESP32-audioI2S `setVolume()` |
|---|---|---|
| 性质 | **有正增益**的模拟/数字音量 | **纯衰减系数** `v/100` |
| 范围 | `-60 .. +24 dB`（0.1 dB 单位） | `0 .. 1.0`，**最大 1.0 = 0 dB，不能放大** |
| 旧版映射 | `57% → 0 dB`、`100% → +24 dB` | `57% → 0.57 ≈ -4.9 dB`、`100% → 0 dB` |

同一个 `0..100` 被直接喂给两条链路，于是：

| 刻度 | FM/AM | 网络电台 | 差 |
|---|---|---|---|
| 57%（默认） | `0 dB` | `-4.9 dB` | 网络小 ~5 dB |
| 100% | **`+24 dB`** | `0 dB` | **差 24 dB** |

这就是「FM 调频 / AM 调幅切到网络电台时声音偏小」的全部原因。旧版 `+24 dB` 本身也接近削波，属于既不一致又不干净的设置。

**修复：把 TEF 的目标 dB 定义成网络侧衰减的等效 dB**

```text
db(v) = 20 · log10(v / 100)        v = 0 特例 -60 dB
```

因为 `10^(db/20) == v/100`，正好就是 `setVolumeSteps(100) + setVolume(v)` 的幅度因子。于是：

- **TEF** 写 `db(v)` 到 `AUDIO_Set_Volume`（单位 0.1 dB，落在 `-600..0` 完全合法）
- **网络** 保持 `setVolumeSteps(VOLUME_MAX)` + `setVolume(v)`，**一个字不改**

两条链路在任何 `v` 下声压严格一致（查表舍入误差 ≤ 0.5 dB）。`config.h` 用 **101 项 `int8_t` 查表** `VOL_DB_LUT[]` 实现，避免浮点与 libm 链接，编译期常量、零运行期开销：

```
v=0   → -60 dB（近似静音）      v=57  → -5 dB
v=25  → -12 dB                 v=75  → -2 dB
v=100 →  0 dB = MAX（两边共同满幅）
```

> **一个诚实的限定**：网络侧解码器只能衰减、不能放大，所以「让网络变响」软件做不到，拉平的唯一方向是**把 FM/AM 的 `+24 dB` 峰值收回到 `0 dB`**。代价是默认 57% 从原来的 `0 dB` 变成 `-5 dB`（轻约 5 dB），往上转旋钮即可——`100% = MAX` 时两边都是 `0 dB`，比旧版更不容易削波。这不是「音量被调小了」，而是两条链路终于用了同一把尺子。

**硬件电平差的可调校准**：TEF 模拟输出电平与 CS4345 输出幅度本来就可能不同，纯软件无法精确消除。`Settings` 新增 `fmAttenDb`（0..12 dB，默认 0，NVS 键 `fmtrim`），WEB 命令 `voltrim 0..12` / 「响度对齐」卡片按钮可现场微调：

```text
TEF 实际写 = volume_to_tef_db(v, fmAttenDb) = clamp(db(v) - fmAttenDb, -60, 0)
```

**只降不升**，保证 FM/AM 永远不会比网络更响。`volume_to_tef_db()` 在 `apply_volume()` / `settings_apply()` / `tef6686.cpp` 运行时配置 / `tefdiag` / 开机日志全部统一；`volget` 回显目标 dB、TEF dB、网络 steps、FM 衰减四项，一眼可查。旧固件没有 `fmtrim` 键 → `getUChar` 返回默认 0，老用户无需重新配置。

> 若 `voltrim` 调到 12 dB 仍觉得网络偏小，说明是**硬件电平差**：量 CS4345 模拟输出幅度、检查功放前混音网络增益；软件侧网络电台已到 `0 dB` 上限，没有余量了。

#### ② 取消所有页面下「B 长按 → 进入设置页」

`encoder.cpp` 的 `onLong(false)` 原来做三件事：`app_set_mute()` 同步 → `ui_open_settings()` → 弹通知。现在按实机要求**完全移除打开设置页的动作**：

| 页面 | B 长按新行为 |
|---|---|
| 主界面（FM / AM / 网络电台） | 不再静音同步、不再切页，只弹一条轻提示 `设置页：A+B 同时短按`，避免误触一下子跳到设置页 |
| 设置页内 | `ui_settings_back()` **返回主界面**（与 B 短按一致；A 长按本来也是退出，两边对称），保证不会卡在设置页里 |

**设置页唯一入口是 `A+B` 同时短按**（`encoders_poll()` 的 `s_combo` 状态机，未改动）。同时长按 A+B 时 `longFired` 会挡住组合判定，不会误开设置页。WEB 后台「屏上设置页」说明、屏上预览手势表、§4 手势表全部同步。

#### ③ 音量 100% 显示 `MAX`

`config.h` 新增 `volume_label(v, buf, cap)`，`v == VOLUME_MAX` 时写 `"MAX"`，否则写 `"%u%%"`。三处统一调用，不再出现「屏上 MAX 但后台写 100%」两套口径：

| 位置 | 100% 时 |
|---|---|
| 屏上底栏 `volLbl`（38px，MAX 约 32px 不裁字） | **`MAX`** |
| WEB 后台状态行 / `/api/status` 的 `volumeText` | **`MAX`** |
| `volget` 命令回显 | `音量 MAX (100/100)` |

0–99 仍显示百分比；静音徽章、数字变灰、音量条、差异更新全部保持不变。

#### 没改什么 / 编译体积

`misans_16.c`、`misans_16m.c`、`lv_conf.h` 都不用换（本轮新增中文注释全在 4010 字库内，已复验零缺字；`MAX` 是纯 ASCII，也无需新字形）。查表只增加 **101 字节 rodata**，`Settings` 多一个 `uint8_t`，**编译体积仍是 §8.25 的 4bpp 瘦身版，约 93% / 3MB app0**，不会回到 108% 超限。颜色、中文字体基线、ST 超格修复、立体声/单声道、台名滚动、StreamTitle、IP 行、CSV 30K、导入重启不丢、V102 补丁、低噪声开关全部保持原样。

#### 验证

`_check/test_volume.cpp` **真实编译 `config.h` 与 `encoder.cpp`（不是复制逻辑），51 项断言全过**：

- 每档 dB 与 `20log10(v/100)` 误差 ≤ 0.5 dB、查表单调、两端 `-60 / 0` 精确、越界输入钳到 100
- **两条链路在同一刻度下声压一致（最大偏差 0.499 dB）**，旧版对照 100% 处差 24 dB
- `voltrim` 换算精确、衰减上限钳到 12 dB、结果钳到 `[-60,0]`、**只降不升**
- `volume_label` 的 `100 → MAX`、`99 → 99%`、`0 → 0%`、越界仍 MAX
- **主界面 B 长按不调用 `ui_open_settings()`、不改动静音**；设置页内 B 长按只调用 `ui_settings_back()`；~~A 长按行为未变~~（**§8.33 起 A 长按改为 FM 全局搜台；§8.37 起只有 FM 页保留，AM / 网络页长按无动作**）；`A+B` 组合键分支与 `s_combo` 状态机仍保留

全工程 13 个编译单元语法预检通过，字库 28 项、stations 45 项、StreamTitle 42 项回归全通过；离线屏上 / WEB 预览重建目检（手势表、响度对齐卡片、`MAX` 演示块、`Fndsz Radio` 品牌名均正常）。

> 沙盒无 ESP32 工具链与实屏，未替你烧录实测。烧录后重点听：FM → 网络电台切换时响度不再跳；`volget` 里目标 dB 与网络 steps 对应；旋钮转到顶显示 `MAX`；长按 B 不再跳到设置页，改按 `A+B` 同时短按。


### 8.29 配网热点改名 / 免密码 / 本机域名切换

按实机三项要求，只动 `config.h` 三个宏 + 两处消费点：

| 项 | 旧 | 新 |
|---|---|---|
| AP 热点名 `AP_SSID` | `TriRadio-S3` | **`SZ_Radio`** |
| AP 密码 `AP_PASS` | `12345678`（WPA2） | **`""` → 开放网络，免密码直连** |
| mDNS / 主机名 `MDNS_HOST` | `triradio-s3` | **`sziradio-s3`** |
| 浏览器地址 | `http://triradio-s3.local/` | **`http://sziradio-s3.local/`** |

#### ① 免密码是怎么实现的，为什么不用改调用点

`config.h` 把 `AP_PASS` 定义成空串：

```c
#define AP_SSID  "SZ_Radio"
#define AP_PASS  ""
#define MDNS_HOST "sziradio-s3"
```

arduino-esp32 的 `WiFiAPClass::softAP(ssid, passphrase, …)` 只在 **passphrase 非空且长度 8..63 字节**时才把 `ap.authmode` 设成 `WIFI_AUTH_WPA2_PSK`；传 `NULL` 或空串则以 **`WIFI_AUTH_OPEN`** 启动，客户端搜到 `SZ_Radio` 直接点一下就连上，不弹密码框。[citation:6][citation:7][citation:8] 所以 `wifi_mgr.cpp` 里那行 `WiFi.softAP(AP_SSID, AP_PASS)` **原样保留**——把宏留作唯一配置点，以后想恢复密码只改 `config.h` 一行，调用处和串口日志都不用动。

串口日志同步改成一眼能看懂的认证描述，避免打印一个空 `密码=` 让人以为日志丢了：

```
[WEB] 热点 SSID=SZ_Radio 免密码(开放) → 浏览器打开 http://192.168.4.1/ （或 http://sziradio-s3.local/）
[WEB] http://sziradio-s3.local/ 就绪
```

以后把 `AP_PASS` 填回密码，日志会自动变回 `密码=xxxx`。

> **一句安全提醒**：开放热点意味着同一 WiFi 覆盖范围内任何人都能连进这台设备的配网页面（WEB 后台本身没有鉴权）。配完网建议切回「收音」策略，FM/AM 对时成功后 WiFi 会自动关闭。

#### ② 域名改了哪些地方

`MDNS_HOST` 同时被三处消费，改一个宏即全部生效：

| 消费点 | 作用 |
|---|---|
| `WiFi.setHostname(MDNS_HOST)` | DHCP 主机名（`wifi_mgr.cpp: start_wifi`） |
| `MDNS.begin(MDNS_HOST)` | mDNS 解析名，AP 与 STA 两条路径共用 |
| `Serial.printf("http://%s.local/")` | `web.cpp` 开机日志（动态取宏，无需改代码） |

静态文案同步：`web.h` 头注释、`web_page.h` 头注释与页面顶部 URL 条、`tools/gen_preview.py` 屏上预览的地址栏、WEB 后台「WiFi 配网」卡片新增「本机配网热点 `SZ_Radio` · 免密码」「本机地址 `http://sziradio-s3.local/`」「旧地址已失效」三行。**旧域名 `triradio-s3.local` 不再注册**，浏览器收藏夹里的旧地址需要改。

#### ③ 两条链接都报「资源解析服务请求失败」——是预期行为，不是改名没生效

这一轮同时贴来了 `http://sziradio-s3.local/` 和 `http://triradio-s3.local/`，两条都返回「资源解析服务请求失败」。**这恰好说明 `.local` 是设备本机地址**：只有和设备处在同一局域网的终端（连上 `SZ_Radio` 热点，或连同一个家里 WiFi）才能通过 mDNS 解析，外部解析服务既不在该局域网、也不参与 mDNS 组播，无论域名改成什么都会失败。

所以：

- 不需要在外部解析服务里打开这两个链接，也不能据此判断改名是否生效；
- **验证改名的正确姿势**：手机/电脑连 `SZ_Radio`（应无需密码）→ 浏览器开 **`http://192.168.4.1`**（不依赖 mDNS，最稳）→ 页面顶部 URL 条应显示 `http://sziradio-s3.local/`；支持 mDNS 的终端再试 `http://sziradio-s3.local/`；
- 串口 `[WEB]` 两行日志是固件侧的直接凭据（见上）。

§8.10 已按新域名重写，并保留了这条判读。

#### 没改什么

`TRIRADIO_FW`（产品名 `TriRadio-S3`）、`TRIRADIO_VERSION`（`V12`）、设置页 `Fndsz Radio` 品牌、`WEB` 页面 h1、屏上 UI 坐标/字库、`lv_conf.h`、音量双链路响度对齐、StreamTitle 诊断、B 长按键、MAX 显示、CSV 30K 节目表、V102 补丁、低噪声策略 —— **全部保持原样**。本轮只改热点标识与本机域名，不涉及任何音频/UI/持久化逻辑；编译体积仍是 4bpp 瘦身版约 93% / 3MB app0。

#### 验证

`_check/test_ap.cpp` 真实编译 `config.h` 与 `wifi_mgr.cpp`，断言：

- `AP_SSID == "SZ_Radio"`、`AP_PASS` 为空串、`MDNS_HOST == "sziradio-s3"`、`AP_SSID` 长度 ≤ 32 字节
- `softAP()` 收到的 passphrase 为空 → 走 `WIFI_AUTH_OPEN` 分支；`setHostname` / `MDNS.begin` 都拿到同一个新主机名
- 全工程 **零残留** 旧 `TriRadio-S3` 热点名 / `12345678` 密码 / `triradio-s3.local` 域名（历史日志示例与「旧地址已失效」说明除外）
- WEB 页面、屏上预览、README 都含新域名与 `SZ_Radio`

全工程 13 个编译单元语法预检通过，字库 28 项、volume 51 项、stations 45 项、StreamTitle 42 项回归全通过；离线屏上 / WEB 预览重建目检（地址栏、配网卡片热点信息均正常）。

> 沙盒无 ESP32 工具链、无实机无线环境，未替你烧录实测。烧录后重点看：手机搜到 `SZ_Radio` 且**不弹密码框**、连上后 `http://192.168.4.1` 能打开、串口打印 `http://sziradio-s3.local/ 就绪`、旧 `TriRadio-S3` 不再出现。


### 8.30 StreamTitle 超边滚动 / FM·AM 页 dBμV 下移 1.5 mm

> ★ **后续变更（§8.32）** ★：本节当时把曲目行设成 `LV_LABEL_LONG_SCROLL`（**左右往返**）。按实机反馈「要向左滚动」，当前版本曲目行已改为 `LV_LABEL_LONG_SCROLL_CIRCULAR`（**单向向左、连续循环**），台名仍往返。下面涉及曲目方向的描述请以 §8.32 为准；「仅超宽才滚、短文本静止、两行独立缓存、归零流程、坐标」全部不变。

按实机两项屏幕侧要求处理。**只动屏上布局与显示逻辑**，音频链路、WEB API、持久化、字库、编译体积都不变。

#### ① StreamTitle 曲目超边时改为滚动显示

**现状**：右卡片 `y=48` 那行灰色曲目（`netTitleLbl`）一直沿用 `mk_label()` 统一的 `LV_LABEL_LONG_CLIP`。`app.netTitle[64]` 装的是 ICY `StreamTitle` / ID3 曲目，中文 UTF-8 一个字 3 字节，约 20 字 ≈ 320 px，而标签只有 138 px —— **长曲目后半截被直接裁掉**，看起来就是「信息不全 / 超边」。§8.23 当时只改了紫色台名那行，还留了一句「如果也想让它滚，说一声」，这轮补上。

**不能直接复用旧函数**：旧 `set_scroll_text()` 只有一个**全局**缓存 `s_lastNetPsScroll`。台名和曲目是两行不同的 label，共用一份缓存会互相覆盖比较基准：台名一变，曲目行以为自己没变（或反过来），动画被反复重启甚至不动。所以先把滚动逻辑抽成 `ui_scroll.h` 的 `UiScrollLabel`：

| 字段 | 作用 |
|---|---|
| `obj` | 绑定的 label |
| `last[192]` | ★**每个标签一份**显示串缓存★，互不干扰 |
| `w / h` | 固定宽高，台名 `138×22`、曲目 `138×18`（保持原控件高度） |
| `mode` | 按标签配置：台名 `NET_PS_SCROLL_MODE`（往返）；★曲目 `NET_TITLE_SCROLL_MODE`（CIRCULAR 单向向左，§8.32）★ |
| `always / gap` | `always=0` 仅超宽才滚（当前）；`=1` 补 ASCII 空格让短文本也跑马灯 |

三条硬规则（与 LVGL 8.4 行为对齐，台名行为完全不变）：

1. **固定宽度 + 滚动长模式**：LVGL 按 MiSans 16px 实测像素宽度判定，文本宽 > 对象宽才创建动画；自适应宽度永远不会滚。短曲目与 `等待曲目…` 占位静止。§8.32 起曲目用 CIRCULAR，同样只在超宽时才 `anim_start`。
2. **差异比较只认自己的缓存**，绝不用 `lv_label_get_text()`：SCROLL/DOT 长模式下 LVGL 可能就地改写内部缓冲，通用 `set_text()` 会让 `ui_update()` 每 200 ms 重写一次文本 → 动画反复重启、看着卡在原地。文本不变时 `ui_scroll_set()` **零 LVGL 调用**。
3. **文本变化时先切 CLIP 再写文本再切回自己的 mode**：`lv_label_set_long_mode()` 内部会 `lv_anim_del(obj, set_ofs_x_anim)` 并归零 `offset_x/y`（对 CIRCULAR 同样有效），清掉上一首歌的残留偏移；再重钉固定宽高，强制按新文本重新判定是否超宽。换台时 `net_audio_icy_reset()` 把曲目重置为占位，正好走这条归零路径，短占位真正静止。

**坐标一个没动**：曲目行仍是 `y=48, 138×18`，下方缓冲行 `y=68`、进度条 `y=88`、码率 `y=104`、播放计时 `y=126`、IP 行 `y=146` 全部不变。滚动是水平平移，不换行、不撑高对象。切到 FM/AM 时 `netPanel` 被 `show()` 隐藏，动画不绘制。

#### ② FM / AM 页 dBμV 往下移 1.5 mm

**mm 怎么换成 px**（`config.h` 新增纯整数换算，两个口径都落在同一个结果）：

| 口径 | 像素密度 | 1.5 mm |
|---|---|---|
| 常见 2.8" TFT 点距 0.18 mm | 5.556 px/mm | 8.33 px |
| 对角 2.8" = 71.12 mm、4:3 有效区 56.896 × 42.672 mm | 320/56.896 = 5.624 px/mm | 8.44 px |

```c
#define UI_PX_PER_MM_X100  556
#define MM_TO_PX(mm_x10)   ((int)((long)(mm_x10) * UI_PX_PER_MM_X100 / 1000))
/* MM_TO_PX(15) = 15×556/1000 = 8  →  1.5 mm = 8 px */
```

取 **8 px**（就近且向下）。向下取整还有布局上的理由：强度卡内 `58 dBμV` 标签 `y=22, h=22`，下移后 `y=30`、底边 **52**，下方信号条 `y=54`，仍留 **2 px**；若取 9 px 只剩 1 px，视觉上容易贴边。卡片自身 `0..72`，数值完整落在里面不越界。

| 行 | 旧 | 新 |
|---|---|---|
| `sigLbl`（`58 dBμV`） | `208, 22` | **`208, 30`** |
| `sigBar`（进度条） | `208, 54` | `208, 54`（不动） |
| 标题「强度」/ 立体声·单声道 | `208, 4` / `242, 4` | 不动 |

只改了 `sigLbl` 创建时的 y（用 `SIG_DBUV_Y` 常量），`ui_update()` 里的 `set_text(sigLbl, ...)`、颜色联动、右对齐、`show()` 切换全部一字未动。**网络电台页没有 dBμV 行**，不受影响。

#### 没改什么

`misans_16.c` / `misans_16m.c` / `lv_conf.h` 一个字节不用换：本轮新增中文注释全在 4010 字库内（`check_font.py` 复验零缺字），没有新增屏上文案，`LV_USE_ANIM` 仍开着。滚动组件只多一个 `UiScrollLabel` 结构体实例（两份 192 字节静态缓存），**编译体积仍是 4bpp 瘦身版约 93% / 3MB app0**。

产品名 `TriRadio-S3`、版本 `V12`、设置页 `Fndsz Radio`、配网热点 `SZ_Radio` / 免密码、`sziradio-s3.local`、双链路响度对齐、`voltrim`、MAX 显示、取消 B 长按进设置页、StreamTitle 解析与诊断卡、网络电台 IP 行、CSV 30K 节目表、V102 补丁、低噪声策略 —— 全部保持原样。WEB 后台页面本轮不改（要求明确是屏幕侧）。

#### 验证

`_check/test_ui_scroll.cpp` **真实编译 `config.h` 与 `ui_scroll.h`（不是复制逻辑）**，用带记录的 LVGL 桩 + 静态源码核对，**50 项断言全过**（§8.32 扩充到 **74 项**，含两行 mode 独立与 CIRCULAR 方向模型）：

- `MM_TO_PX` 换算：`0/1.0/1.5/2.0/3.0 mm → 0/5/8/11/16 px`，对角口径复核 1.5 mm 也是 8
- `dBμV` 新 `y=30`、标签底 52 < 信号条 54、卡片内不越界、与标题行不重叠
- **两行各自宽高（22 / 18）、各自对象、各自缓存**；init 各设自己的 mode + 钉死固定宽高
- 写入 4 步顺序 `CLIP → 文本 → 自身 mode → 固定宽高`；连续 10 次文本不变 → **0 次 LVGL 调用**
- ★台名变长只触发台名 4 步，曲目行文本没变 → 0 次调用，动画不被打断★
- ★长 StreamTitle 写入触发曲目行滚动、重钉 138×18 不撑高；超长切回短占位先归零★
- `always=1` 补空格、空输入安全；静态核对 `ui.cpp` 已移除旧的 `set_text(netTitleLbl, ...)`、信号条仍在 54

全工程 13 个编译单元 C++/C 语法预检通过；字库 28 项（源码非 ASCII 零缺字）、AP 37 项、volume 51 项、stations 45 项、StreamTitle 42 项回归全通过。离线屏上 / WEB 预览重建并目检：FM/AM 强度卡数值下移且信号条位置不变、屏③ StreamTitle 超边裁剪起点与滚动中段演示、`Fndsz Radio` 品牌名均正常。

> 沙盒无 ESP32 工具链与实屏，未替你烧录实测。烧录后重点看：放一首长曲名的网络流，灰色曲目行应 ★单向向左循环滚动★（§8.32 后不再往返）、能读到全文；短曲目与 `等待曲目…` 完全静止；切台后不会残留上一首歌的偏移；FM/AM 页 `dBμV` 数字比原来低约 1.5 mm，与信号条仍分开不贴边。


### 8.31 WiFi 连接稳定性：常掉线 / 反复重连

> ★ **后续变更（§8.58）** ★：本节 ④「AP+STA / STA-first 同信道起热点」描述的是**当时的热点策略实现**。当前固件热点模式已改为**纯 AP 配网**（STA 接口关闭、固定 `AP_CHANNEL`、不再跟随 STA 信道），见 §8.58。本节其余内容（TX 保底、去抖、底层自动重连 + 25s 看门狗退避、扫描节流）仍完整适用于「保持 / 收音」策略的 STA 链路。

实机反馈「WiFi 常掉，经常重连」。这不是单一 bug，而是**射频功率、状态判定、重连策略、双模顺序**四处叠加；旧版还把「掉线」和「一次瞬时抖动」混为一谈，于是日志里看起来一直在重连。[citation:16][citation:14]

#### ① 根因一：TX 功率被低噪声策略压得太低

`WIFI_TX_DEFAULT_LEVEL` 旧值 `1` = **8.5 dBm**（约 7 mW），FM/AM 下 `apply_low_noise_inner()` 再降一档到 **2 dBm**。ESP32 的 TX 范围是 2–20 dBm，8.5 dBm 隔一堵墙 RSSI 就掉到 -75 dBm 以下，典型断开原因是 `201 BEACON_TIMEOUT`（信标丢失）/ `205 NO_AP_FOUND`。[citation:9][citation:10][citation:13]

修法（`effective_tx_level()`）：

| 场景 | 旧 | 新 |
|---|---|---|
| 关低噪声 | 19.5 dBm | 19.5 dBm（不变） |
| **网络电台 / 对时中 / 保持·热点策略**（STA 必须在线） | 8.5 dBm（配置 0 时 2 dBm） | **不低于 13 dBm** |
| FM/AM 模拟直出、WiFi 马上要关 | **2 dBm** | **8.5 dBm**，绝不再出现 2 dBm |
| 默认 `WIFI_TX_DEFAULT_LEVEL` | `1` | **`2`（13 dBm）** |

老设备 NVS 里存着 `1` 也不用擦：运行时保底会把它抬到 13 dBm。`wifi_mgr_tx_level_name()` 现在显示**当前生效档**而不是配置档，日志/WEB 不会再把 13 dBm 说成 8.5 dBm 误导排查。

想回到旧版「低噪声优先、允许 2 dBm」，把 `config.h` 的 `WIFI_TX_STABLE_FLOOR` 与 `WIFI_TX_MIN_ONLINE` 都改成 `0` 即可，一行都不用动状态机。

> `esp_wifi_set_ps(WIFI_PS_NONE)` 关 modem sleep 本来就是官方排查周期性掉线的首要动作，低噪声与稳定在这一条上是一致的，保持不变。[citation:11][citation:13]

#### ② 根因二：单次 `WiFi.status()` 抖动被当成掉线

旧版 `wifi_mgr_loop()` 只要一次采样不是 `WL_CONNECTED` 就立刻 `s_connected = false`，随后重跑 `sync_tz()`、打日志、进入 15s 重连计时。而**扫描逐信道跳频、回写 AP beacon 配置、AP+STA 换信道**都会让 status 瞬时抖动几十到几百毫秒——这些根本不是掉线。[citation:12][citation:17]

修法：

- `WIFI_DROP_CONFIRM_MS = 1500`：连续 1.5 s 未连上才确认掉线；`WIFI_UP_CONFIRM_MS = 300`：连续 300 ms 连上才确认上线
- 确认窗口内 `s_connected` 保持原值 → **WEB 状态行、屏上 WiFi 图标、IP 行都不闪**
- 用显式 `s_upCandidate / s_downCandidate` 布尔而不是「`s_xxxSince == 0`」判断候选是否开始，避免 `millis()` 早期为 0 时把一轮误判成「还没开始」
- `WIFI_SCAN_GRACE_MS = 1500`：扫描期间与扫描后一段宽限期不做掉线确认，也不触发兜底

#### ③ 根因三：`WiFi.reconnect()` 每 15 s 硬重试，且没有超时/退避

旧版 `persistent(false)` 下调用 `WiFi.reconnect()`，它依赖内部缓存的 STA 配置，某些 arduino-esp32 版本直接失效；没有连接超时、没有失败上限、没有退避，AP 真不在时就是一台 15 s 一次的重连风暴机。更糟的是「底层自动重连 + 应用层轮询」若同时存在会互相抢，表现正是**连上又掉、反复重连**。[citation:16][citation:7]

修法（单一状态机，**两套重连不并发**）：

| 层 | 职责 |
|---|---|
| 底层 `WiFi.setAutoReconnect(true)` | **主通道**：断开事件里由协议栈立刻重连，秒级恢复 |
| 应用层看门狗 | **兜底**：连续断开超过 `WIFI_WATCHDOG_MS = 25 s` 才做一次显式 `WiFi.begin(ssid, pass)` |
| 指数退避 | 25 s → 50 s → **60 s 封顶**，加最多 500 ms 抖动；连上后归零 |
| 首次连接超时 | `WIFI_CONNECT_TIMEOUT_MS = 15 s`，不无限空等 |

`WiFi.begin(ssid, pass)` 带**显式凭据**，比 `reconnect()` 可靠；且它只操作 STA 接口，**不重建 softAP、不停 mDNS、不丢 WEB 连接**。全工程 `WiFi.reconnect()` 调用已彻底移除。

#### ④ 根因四：AP+STA 下先起热点、后连 STA

`WIFI_AP_STA` 两个接口共用一个射频、**必须同信道**。旧版 `start_wifi()` 先 `softAP()`（默认信道 1）再 `WiFi.begin()`，STA 连到别的信道（如 6）时 AP 被强制跟着切信道 → 连在 `SZ_Radio` 上的手机/浏览器掉线，双向吞吐也明显下降。[citation:17][citation:16]

修法 **STA-first**：

- 配过网 → 先 `begin()` STA；**等 STA 连上后**才按 `WiFi.channel()` 同信道起 softAP
- 没配过网 → 立刻在信道 1 放热点，否则配网页面都打不开
- 配过网但 8 s 内连不上 → `WIFI_AP_FALLBACK_MS` 到点也放热点，不把用户锁在外面
- AP 延后起来后补写一次低噪声 beacon 参数（`start_wifi()` 末尾那次执行时 `s_ap` 还是 false）

顺带把 AP beacon 从 **300 / 500 TU 收到 150 / 200 TU**：客户端按 100 TU 的期望做 beacon timeout，拉到 500 会让手机主动判定 AP 消失。低噪声收益还在，热点不再自己把客户端踢掉。

#### ⑤ 配套：扫描节流、局部重建、诊断

| 项 | 旧 | 新 |
|---|---|---|
| `/api/wifi/scan` | 每次都同步扫 13 信道、打断 STA、阻塞 loop | **5 s 节流返回缓存** + 扫描宽限期 |
| `wifi_mgr_set_mode()` | 任何策略切换都 `stop_wifi()` → `start_wifi()` | `need_on()` 前后都为 true 时**只调整 softAP**，STA / mDNS / WEB 不动 |
| `wifi_mgr_save()` | 整栈重建，配网页面上的手机被踢下线 | **只 `begin()` STA**，保留热点 / mDNS / WEB |
| 可观测性 | 只有 `wifiConnected` / `rssi` | 见下 |

`/api/status` 新增（**不改任何既有字段**）：`wifiDrops`、`wifiReconnects`、`wifiLastDropStatus`、`wifiLastDropAgeMs`、`wifiUpMs`、`wifiBackoffMs`、`wifiFailStreak`、`wifiScanThrottles`、`wifiApDeferred`。WEB 控制台新增「★ WiFi 连接稳定性（§8.31）」卡片与 **`wifiretry`**（`cmd('wifiretry')` / `/api/cmd?cmd=wifiretry`）按钮，手动触发一次显式重连并重置退避。

**判读**：

- `wifiDrops` 一直涨 → 射频 / 供电 / 路由器问题。看 `rssi` 与 `wifiLastDropStatus`；`201` 多为 beacon 丢失（信号弱 / 干扰），`205` 是扫不到 AP
- `wifiReconnects` 一直涨 → 底层自动重连也接不回，查密码、AP 是否在线、路由器客户端数上限 / DHCP 租期
- 两者都不涨但感觉卡 → 只是瞬时抖动，已被 1.5 s 去抖滤掉
- `wifiScanThrottles` 涨得快 → 有人在狂点「搜索附近网络」，节流正在保护连接

#### 没改什么

三种 WiFi 策略语义、`need_on()` 自动关 WiFi、SNTP 对时、配网热点 `SZ_Radio` / 免密码 / `sziradio-s3.local`、`wifiln` / `wifitx` / `quiet` 命令与 NVS 持久化、`misans_16.c` / `misans_16m.c` / `lv_conf.h`（本轮无新增屏上文案，中文注释全在 4010 字库内，复验零缺字）、屏上 UI 坐标与字库、音量双链路响度对齐、MAX 显示、StreamTitle 超边滚动、dBμV 下移 1.5 mm、CSV 30K 节目表、V102 补丁 —— 全部保持原样。**编译体积仍是 4bpp 瘦身版约 93% / 3MB app0**：新状态机只是十几个 `uint32_t` 静态变量 + 一份扫描结果缓存。

WEB 页面本轮只增卡片与字段，屏上 UI 一字未改。

#### 现场仍掉线时怎么查（软件已尽力，根子常在外面）

1. **电源**：WiFi TX 瞬间电流可达 400 mA，3.3 V 跌落 > 200 mV 会直接让 PHY 静默断开，且常常没有 reason 码。示波器看 VDD33，必要时 10 μF + 100 nF 低 ESR 电容紧邻芯片。[citation:11][citation:15]
2. **信号**：RSSI 持续 ≤ -75 dBm 就属于 marginal；固定 2.4 GHz SSID、20 MHz 带宽、固定信道复测。[citation:13][citation:16]
3. **一键排除法**：WEB 点 `wifitx 3`（19.5 dBm）或 `wifiln 0`（关低噪声 = 满功率 + 恢复默认省电），如果掉线立刻消失，就是功率/覆盖问题。
4. **路由器侧**：客户端数上限、DHCP 租期、MAC 过滤、AP 主动去关联（`WIFI_REASON_ASSOC_LEAVE`）。[citation:16]
5. 串口关键事件（掉线确认、兜底重连）**不受 `quietLog` 抑制**，因为它们是低频关键事件，不是周期性 USB CDC 噪声。

#### 验证

`_check/test_wifi_stability.cpp` **真实 `#include` 编译 `wifi_mgr.cpp`**（不是复制逻辑），用可控时钟 / 可控 `WiFi.status()` / 带记录的 WiFi 与 esp_wifi 桩驱动完整状态机，**73 项断言全过**：

- TX 保底：配置 0/1（2 / 8.5 dBm）在网络电台下都抬到 13 dBm；FM/AM 最低 8.5 dBm；关低噪声 19.5 dBm；AP 延后启动仍补写 150 TU
- 去抖：100 ms / 900 ms 抖动 `drops` 保持 0、不触发重连；连续 1500 ms 才 `drops=1`、记录 `lastDropStatus`
- 看门狗：25 s 内零 `begin()`，到点只做一次显式 `begin(显式凭据)`；退避 25 → 50 → 60 s 封顶；重新连上后计数与待触发兜底全部归零；`WiFi.reconnect()` 调用数为 0
- 扫描：两次请求只扫一次、返回同一缓存；宽限期内 status 抖动不计入去抖；宽限后真断仍能判掉线
- STA-first：配过网先 `begin()` 不先起 AP，STA 连上后按 `WiFi.channel()=6` 同信道起；8 s 连不上仍放热点；未配网立即在信道 1 起；`SZ_Radio` 免密码不回归
- 保持→热点切换、保存配网都不再 `disconnect` / 重启 mDNS；手动 `wifiretry` 重置退避；`need_on()` 变 false 仍能正常关 WiFi

全工程 15 个编译单元 C++/C 语法预检通过；字库 28 项、AP 41 项、屏幕侧滚动 74 项、★FM 搜台/预置 75 项★、volume 51 项、stations 45 项、StreamTitle 42 项回归全通过。WEB 后台预览重建并目检（新增卡片排版正常）。

> 沙盒无 ESP32 工具链与真实无线环境，未替你烧录实测。烧录后重点看：连续放 1 小时网络电台，WEB 卡片里 `确认掉线` 与 `兜底重连` 是否不再增长；开关路由器一次，应在几秒内自动接回且 `wifiReconnects` 不涨；点「搜索附近网络」五次，`wifiScanThrottles` 应涨到 4 且连接不断；热点模式下手机连 `SZ_Radio` 不再频繁掉线。


### 8.32 StreamTitle 超边时改为「向左滚动」

按实机要求：**屏幕侧修正 StreamTitle 超边情况下向左滚动显示**。

§8.30 已经把右卡片 `y=48` 的灰色曲目行从 `LV_LABEL_LONG_CLIP` 改成了「仅超宽才滚」，但当时用的是 `LV_LABEL_LONG_SCROLL` —— 它是**左右往返**：文字向左滚到末尾后带一个 playback 回程荡回来，两端还有停顿。长曲名读起来像在「荡秋千」，观感不对。这轮只改方向，其它一律不动。

#### 两种长模式的区别

| | `LV_LABEL_LONG_SCROLL`（旧 / 台名保留） | `LV_LABEL_LONG_SCROLL_CIRCULAR`（本轮曲目） |
|---|---|---|
| 方向 | 左右**往返**，带 `playback_time`，会荡回来 | ★**单向向左**，连续循环，永不反向★ |
| 超宽判定 | `size.x > 标签宽` 才 `anim_start` | **完全相同**，`size.x > 标签宽` 才 `anim_start` |
| 短文本 | 不创建动画，完全静止 | **完全相同**，走 `lv_anim_del()` + `offset.x = 0` |
| 末尾衔接 | 回程播放 | `draw_main()` 重复绘制，第二份文本无缝接回 |
| 间隔 | 两端停顿 | `LV_LABEL_WAIT_CHAR_COUNT` 个空格宽的间隔 |

LVGL 官方文档对 CIRCULAR 的定义就是「**如果文本宽于标签，则水平连续滚动**」，短文本不滚；中文文档也明确「文字内容宽度比标签对象本身宽度小时不会进行滚动」。[citation:13][citation:15][citation:9] 所以「仅超宽才滚、短曲目与 `等待曲目…` 占位静止」这条**一点没变**。

#### 方向为什么确定是向左

LVGL 8.x 的 `lv_label_refr_text()` 在 CIRCULAR 超宽分支里执行：[citation:8]

```c
lv_anim_set_values(&a, 0, -size.x - lv_font_get_glyph_width(font, ' ', ' ') * LV_LABEL_WAIT_CHAR_COUNT);
/* 只 set_time，不设 playback_time */
```

`offset_x` 从 `0` **单调递减到负值** → 文字一路向左移动；循环重播时又从 0 开始，不会反向。若开了 BIDI 且检测到 RTL 文本，源码会交换 start/end 变成向右；本工程 `lv_conf.h` 里 **`LV_USE_BIDI = 0`**，没有这个反转分支，方向确定无疑。往返模式之所以会「荡回来」，正是因为它多了一句 `lv_anim_set_playback_time(&a, a.time)`。[citation:7]

#### 改法：两行 mode 各自独立

`ui_scroll.h` 的 `UiScrollLabel` 本来就按标签保存 `mode`（§8.30 为了「两行互不打断」加的字段），所以**组件一行逻辑都不用改**，只改接线：

| 位置 | 旧 | 新 |
|---|---|---|
| `NET_PS_SCROLL_MODE` | `LV_LABEL_LONG_SCROLL` | **不变**（台名仍往返） |
| `NET_TITLE_SCROLL_MODE` | 无（曲目借用台名宏） | **新增** `LV_LABEL_LONG_SCROLL_CIRCULAR` |
| `s_titleScroll` 实例 | `NET_PS_SCROLL_MODE` | `NET_TITLE_SCROLL_MODE` |
| `ui_scroll_init(&s_titleScroll, …)` | `NET_PS_SCROLL_MODE` | `NET_TITLE_SCROLL_MODE` |
| `ui_scroll_set()` 第 3 步 | 切回 `s->mode` | **不变**（本来就是各自的 mode） |

`ui_scroll_set()` 的归零流程 `CLIP → lv_label_set_text → 切回 s->mode → 重钉固定宽高` 对 CIRCULAR 同样有效：`lv_label_set_long_mode()` 内部会 `lv_anim_del(obj, set_ofs_x_anim)` 并把 `offset.x/y` 归零，换台时 `net_audio_icy_reset()` 把曲目重置为占位，短占位真正静止、不会残留上一首歌的偏移。[citation:8]

**顺带说明**：CIRCULAR 由 `draw_main()` 重复绘制接回，LVGL 可能就地改写内部文本缓冲 —— 这正是 §8.30 起坚持「差异比较只认自己构造的显示串、绝不用 `lv_label_get_text()`」的原因，本轮继续沿用，`ui_update()` 每 200 ms 不会打断动画。

#### 没改什么

- **台名**：仍 `LV_LABEL_LONG_SCROLL` 往返，短台名静止、长台名往返，一字未动
- **超宽判据**：仍是 LVGL 按 MiSans 16px 实测像素宽 > 138 px，不是按字符数猜
- **坐标**：曲目行仍 `y=48, 138×18`，下方缓冲 `y=68` / 进度条 `y=88` / 码率 `y=104` / 播放计时 `y=126` / IP `y=146` 全部不变；水平平移不换行、不撑高
- **缓存**：两行各持一份 `last[192]`，互不打断；`NET_PS_ALWAYS_SCROLL` 仍为 `0`
- **字库 / 配置**：`misans_16.c`、`misans_16m.c`、`lv_conf.h` 一个字节不用换（本轮无新增屏上文案，中文注释全在 4010 字库内，复验零缺字；`LV_USE_ANIM` 仍开着）
- **体积**：只多一个宏与一处初始化参数，**编译体积仍是 4bpp 瘦身版约 93% / 3MB app0**
- FM/AM 页 dBμV 下移 1.5 mm（§8.30）、WiFi 连接稳定性（§8.31）、音量双链路响度对齐、MAX 显示、StreamTitle 解析与诊断卡、CSV 30K 节目表、V102 补丁 —— 全部保持原样

**想回退**：把 `ui.cpp` 的 `NET_TITLE_SCROLL_MODE` 改回 `LV_LABEL_LONG_SCROLL` 即可，其余一行不用动。

> **后续变更（§8.33）**：本节说「屏幕侧其余一字未动」指的是 §8.32 当时。§8.33 又按实机要求重排了 A 键手势、在 RDS 徽章后加了频率显示、并新增 FM 自动搜台；StreamTitle 单向左滚本身、坐标与缓存逻辑均未再改动。

#### 离线预览同步

`tools/gen_preview.py` 给曲目行单独加了 `.marquee.circ`：两份相同文本并排、第二份前留 24 px（≈ `LV_LABEL_WAIT_CHAR_COUNT` 空格间隔），`@keyframes mqcirc` 让整行 `translateX` 从 `0` 单调走到 `-(文本宽 + 24px)`，**末尾不回 0**，由第二份无缝接回；台名仍用 `mq` 往返。JS 仍以 `scrollWidth > clientWidth` 判定超宽才挂动画，短曲目与占位静止。页面底部新增 §8.32 说明块与「向左滚到中段」静态演示。

#### 验证

`_check/test_ui_scroll.cpp` **真实编译 `config.h` 与 `ui_scroll.h`**（不是复制逻辑），用带记录的 LVGL 桩 + 静态源码核对，**74 项断言全过**（§8.30 时 50 项，本轮 +24 项）：

- 枚举值 `SCROLL=2 / SCROLL_CIRCULAR=3`；**两行 mode 独立**，init 分别写 2 / 3
- 每次写入的第 3 步切回的是**各自**的 mode：台名 `SCROLL`、曲目 `CIRCULAR`；长曲目写入、超长切回短占位都切回 CIRCULAR
- CIRCULAR 超宽判据：长曲目 `anim_start`，「等待曲目…」与短台名走 else 分支静止
- **方向模型**：按 LVGL 8.4 `offset_x = 0 → -(文本宽+间隔) = -344` 采样 256 帧，单调递减、全程 ≤ 0、永不回升；对比 SCROLL 的三角波末尾回到 0，两者不同
- 静态核对 `ui.cpp` 两个宏与两处 init、`ui_scroll.h` 的 `s->mode`、`lv_conf.h` 的 `LV_USE_BIDI 0`、预览 CSS/JS/HTML、README §8.32
- §8.30 原 50 项（1.5 mm → 8 px、独立缓存、零 LVGL 调用、138×18 不撑高）全部继续通过

全工程 13 个编译单元 C++/C 语法预检通过；字库 28 项、WiFi 稳定性 73 项、AP 41 项、volume 51 项、stations 45 项、StreamTitle 42 项回归全通过。屏上 / WEB 预览重建并目检：屏③ 曲目行单向左滚、台名静止，强度卡与 WEB 卡片排版正常。

> 沙盒无 ESP32 工具链与实屏，未替你烧录实测。烧录后重点看：放一首长曲名的网络流，灰色曲目行应**一路向左循环滚、不再荡回来**，能读到全文；紫色台名仍是原来的往返（或短名静止）；短曲目与 `等待曲目…` 完全静止；切台后不残留上一首歌的偏移。


### 8.33 FM 自动搜台 / 自动保存 · WEB 可编辑台名 · CSV 导入导出 · A 键手势重排

按实机要求一次交付：

> **加入 FM 调频自动搜台、自动保存功能；后台 WEB 可编辑频率名称，可以导出导入 CSV；屏幕侧：长按 A 进入全局搜索，短按 A 循环切换保存的频率，频率显示在 RDS 徽章后边，双击 A 切换调频 / 调幅 / 网络电台。**

#### 旧实现为什么不算「自动搜台」

上一版 `tef_seek()` 只是往串口打一行 `自动搜台 UP/DOWN（预留：当前按步进调谐）`，**连调谐都没做**；`encoder.cpp` 里 FM / 网络电台下长按 A 弹的是「自动搜台（预留）」提示，AM 下长按 A 被借去切长波/中波/短波。屏上 A 短按是「切模式」，没有存台概念，也没有可编辑的频率表。

本轮把「搜台 → 存台 → 切台 → 编辑」做成一条完整链路，**FM 预置台与网络电台节目表是两张完全独立的表**：网络台是 `name,url`（30 KiB 文件 + 文件系统校验，§8.24），FM 台是 `freq,name`（最多 64 台，整份规范 CSV 存进 NVS 单条字符串并回读校验）。

#### 新增模块

| 文件 | 职责 |
|---|---|
| `fm_presets.h/.cpp` | 预置台表：CSV 解析 / 导出、改名、改频率、单台增删清空、排序去重、**§8.34 起覆盖搜台清空旧记忆、只记新频率**、NVS 持久化 + 写后回读校验 |
| `fm_scan.h/.cpp` | **非阻塞全频段状态机**：逐点 `TUNE → SETTLE → READ`，局部峰值判定，结束一次性自动保存 |
| `tef6686.cpp` | 新增 `tef_read_quality(float& dbuv)`：只读 `Get_Quality_Data` 的 level(dBμV)，不碰 RDS / 立体声；`tef_read_status()` 也复用它，少一次重复 I2C 逻辑 |
| `config.h` | `ENC_DOUBLE_MS=300`、`FM_PRESET_MAX=64`、`FM_SCAN_STEP_KHZ=100`、`FM_SCAN_SETTLE_MS=60`、`FM_SCAN_THRESHOLD_DBUV=28` 等常量；`Settings.fmPresetIndex` / `AppState` 的预置与搜台镜像 |
| `TriRadio-S3.ino` | 主循环加一行 `app_fm_scan_loop()`，不阻塞 LVGL / WEB / 解码 |

#### 搜台怎么判定「这是一个台」

```
75.000 → 108.000 MHz，每 100 kHz 一个频点，共 331 点
  tef_tune(f)                 内部已有 40ms 稳定
  delay(FM_SCAN_SETTLE_MS)    再等 60ms（状态机 SETTLE 相位，期间直接返回，不卡主循环）
  tef_read_quality(dbuv)      Get_Quality_Data 的 int16/10 = dBμV
  dbuv >= 28 dBμV ? 有效 : 噪声
  局部峰值：前一点有效且场强 ≥ 当前点 → 存「前一点」
  最小间距 200 kHz：相邻峰值只留一个
```

> ★ §8.33 当时是 87.5→108.0 MHz / 206 点；**§8.39 起下限改为 75.0 MHz / 331 点**，上面代码块与本节数字已按当前口径同步。状态机判据（局部峰 + 200 kHz 最小间距 + 限值 10~60 dBμV）一字未动。

NXP 生态的 TEF6686 成品固件（Megatron Mod17）自动搜台同样是「FM sampling times / sampling hold / scan sensitivity / Search & save = Overwrite|Append / 起止频率 / 采样后自动保存」这套思路。[citation:8] 场强取自 `Get_Quality_Data` 的 level，社区里也明确用这个字段判断接收质量。[citation:7] 本工程不依赖未公开的 `Search Tune` 命令与状态位，用**纯软件逐点采样**，可控、可 PC 回归、换任何 TEF6686 板子行为一致；同类 ESP32 + TEF6686 方案也普遍用逐点扫描 + 场强阈值。[citation:9]

- **非阻塞**：`fm_scan_loop()` 每轮只做一个动作；331 个点 × 3 相位，期间 `ui_update()`、`web_loop()`、`net_audio` 全部照常跑，屏幕不会黑、WEB 不会超时。
- **不停在 108.0**：状态机是直接 `tef_tune()` 逐点走的、不改 `app.fmFreqKhz`；搜完回调显式调谐回存台，一个台都没搜到就回到搜台前的频率，再弹「自动保存完成 · 本次 N 台 · 列表共 M 台 · 重启保留」。★§8.34 起：覆盖后固定停在第 1 个新频率，追加后停在当前台。★
- **阈值可调**：`fmthr 10..60` 或 WEB「信号限值」，弱信号地区调低多收台，城市调高只留强台。
- **★本节这两条已按 §8.34 修订★**：`commit_scan(append=false)` 曾按频率回查旧表、保留同频旧名；「空结果不清表」曾是实机保护。**§8.34 起二者都改为「整张旧表作废」**，详见 §8.34。
- **中止不提交**：`fmscan stop` / WEB「中止」只清状态机，预置表一个字节不动（§8.34 未改）。

#### A 键手势重排（本节重点）

| 手势 | 旧 | ★新（§8.33）★ |
|---|---|---|
| **短按 A** | 切 FM→AM→网络 | **循环切换已保存频率**（`app_cycle_fm_preset(1)`；无存台时提示长按 A）<br>★§8.37 起仅 FM 页；AM 改波段循环、网络页无动作★ |
| **双击 A** | 无 | **FM → AM → 网络电台 循环**（`app_cycle_mode()`）<br>★§8.37 起 AM→网络、网络→FM、FM→AM★ |
| **长按 A** | AM 换波段 / FM·网络弹「预留」 | **全频段搜台并自动保存**（任何模式下先切 FM）<br>★§8.37 起仅 FM 页；AM / 网络页留空无动作★ |
| A 旋转 | 调谐一个步进 / 换台 | 不变 |
| B 全部手势 / A+B 组合 | §8.28 | 不变 |

**难点是双击不能被短按抢走**：如果第一下短按立刻切一次存台、第二下再切一次，双击切模式就完全不可用。`encoder.cpp` 给 A 单击加了 `ENC_DOUBLE_MS = 300ms` 挂起窗口——第一下短按先记 `s_aPending`，窗口内出现第二下 → 双击；超时没有第二下 → 才把挂起的单击派发。§8.37 又给这个 pending 加了 `s_aPendingMode`，**锁定第一下所在页面**：FM 派发切存台、AM 派发波段循环、网络页无动作；双击则 AM→网络、网络→FM、FM→AM。长按触发、A+B 组合键开始、进入设置页都会清掉 pending；**设置页内不启用延迟**，A 短按改值仍是即时手感。AM 波段切换的 WEB / 设置页入口保留，§8.37 起屏上主入口改为 AM 页 A 单击，长按不再占用。

#### 屏上：频率紧跟在 RDS 徽章后边

`fmInfo` 第一行原本是 `[RDS 6..48] + [PS 54..298]`，现在切成四段、互不重叠：

```
[RDS 6..48] [101.10 54..130] [MHz 130..166] [台名 / RDS PS 166..298]
第二行：存台 04/05 中央 音乐之声     ← 有预置时
       无存台 · 长按A搜台 · 连按A换模式  ← 空表时
       搜台 98.70 · 已收 3 台 · 46%   ← 搜台进行中（显示正在采样的频点）
       调谐 101.10 MHz · 长按A搜台    ← 手动调到不在表里的频率
```

- 第一行右段 **始终留给 RDS PS**，保住「RDS」徽章语义；WEB 可编辑的台名最长 10 个汉字 ≈ 160px，放在只有 132px 的右段会被裁，所以★台名放第二行（292px，完整可读）★。驱动未锁台时 ~~PS 显示「等待电台信息」~~；**§8.36 起屏上改为留空**，WEB 诊断字段仍保留占位。
- 第二行原来显示的是 `tef_read_status()` 写死的占位「— 正在接收 RDS 广播文本 —」，**没有任何实际信息**，换成对用户有用的存台状态 / 搜台进度。
- 当时底栏提示同步为 `A切台·连按换模式·B音量`；**§8.37 起改为按页面分派**：FM `A切台·连按换页·B音量` / AM `A波段·连按网络·B音量` / 网络 `连按回FM·B音量/静音`。
- **坐标一个没动**：信息卡仍 `y=116, 304×58`，下方缓冲 / 进度条 / IP 行、强度卡 dBμV `y=30`、信号条 `y=54` 全部照旧；StreamTitle 单向左滚（§8.32）及其两行独立缓存一字未改。

#### 后台 WEB：可编辑频率名称 + CSV 导入导出

新增「★ FM 自动搜台 / 预置台 · 名称可编辑」卡片：

- 每行 = 序号 + 频率（点频率即切台）+ **台名输入框 + 改名** + **频率输入框 + 改频率** + 删除
- **全局搜台并保存 / 追加搜台 / 中止** 三个按钮；信号限值 10~60 dBμV 即时设置
- CSV 文件导入 / 导出 / 粘贴导入 / 单台增加 / 清空全部；显示台数、字节数、落盘与回读校验状态
- `/api/status` 新增 `fmPresetCount / fmPresetIndex / fmPresetName / fmPresetFreqKhz / fmScanActive / fmScanPct / fmScanFound / fmScanFreqKhz / fmScanThreshold / fmCsvBytes / fmSaved / fmVerified / fmStorage`，原有字段一个不动

CSV 格式（导出自带表头，CRLF）：

```csv
freq,name
90.10,中央 音乐之声
98.00,"交通, 音乐台"
105.80,轻音乐·爵士
```

频率写 **MHz 十进制**（`101.10`）或 **kHz 整数**（`101100`）都认；支持表头 `freq,name` / `频率,名称`、`#` 注释行、空行、标准双引号与 `""` 转义、只有一列时自动生成「FM 101.10」台名；导入后按频率升序排序去重，越界频率（<75.0 / >108.0）整行忽略。

| API | 作用 |
|---|---|
| `GET /api/fm/presets` | 预置台 JSON `[{i,freqKhz,freq,name}]` |
| `GET /api/fm/export` | 下载 `triradio-fm-presets.csv` |
| `POST /api/fm/import` | 导入 CSV（text/plain body 或 `?csv=`） |
| `POST /api/fm/rename?idx=N&name=…` | ★编辑频率名称★ |
| `POST /api/fm/setfreq?idx=N&freq=101.10` | 改频率 |
| `POST /api/fm/add?freq=&name=` / `remove?idx=N` / `clear` | 单台增 / 删 / 清空 |
| `POST /api/fm/scan?mode=overwrite\|append\|stop` | 启动 / 追加 / 中止搜台 |
| `GET /api/fm/info` | 持久化凭据 + 搜台进度 |

命令速查同步加 `fmscan overwrite` / `fmpreset next` / `fmthr 28`；旧命令 `seek up` 也从「预留提示」改成真正启动搜台（与 A 长按同一入口）。

#### 持久化

FM 预置表整份规范 CSV 写进 `Preferences` 命名空间 `trifm` 的单键 `csv`（64 台约 2.7 KB < 4 KiB 上限），每次写后**回读逐字比对**，`saved / verified` 两个标志在 WEB 上直接可见；写入失败会**回滚内存表**，不会出现「界面变了但重启丢」。当前选中的预置下标另存 `triradio/fmpidx`，开机 `app_state_load()` 依次 `fm_presets_init() → fm_scan_init() → 注册完成回调 → app_fm_sync_presets()`，重启后仍停在上次那台。`-1` 是合法状态（手动调谐到不在表里的频率，屏显「调谐 …」），不会被强行归零。

#### 没改什么 —— 重点

- **网络电台节目表**（30K CSV / LittleFS / 导入重启不丢，§8.24）完全独立，FM 搜台不会覆盖任何一条网络流
- **StreamTitle 解析与诊断卡**（§8.27）、**单向向左循环滚动**（§8.32）、两行独立缓存与归零流程
- **FM/AM 页 dBμV 下移 1.5 mm**（§8.30）、**WiFi 连接稳定性**（§8.31）、音量双链路响度对齐（§8.28）、MAX 显示、V102 补丁与 init 表
- **B 键全部手势**、A+B 同时短按进设置页、设置页内 A/B 语义、`enca/encb` 正反转
- **字库**：`misans_16.c` / `misans_16m.c` 一个字节不用换，本轮新增屏上中文全在 4010 字库内（零缺字复验）；`lv_conf.h` 不动
- **编译体积**：多两个小模块（预置表 64×37B 静态数组 + 状态机），仍是 4bpp 瘦身版约 93% / 3MB app0 量级，没有引入新库
- **配网**：`SZ_Radio` 免密码、`sziradio-s3.local`、AP+STA 策略全部原样。`http://sziradio-s3.local/` 是**设备同网段的 mDNS 本机地址**，外部解析服务一律失败（本轮对话里两个 `.local` 链接解析失败就是这个原因，不是改名没生效）；热点模式下用 `http://192.168.4.1` 最稳。

**想回退**：`config.h` 的 `ENC_DOUBLE_MS` 改 0 并把 `encoder.cpp` 的 `onShort(A)` 换回 `app_cycle_mode()`、`onLong(A)` 换回旧的 AM 波段切换即可；FM 预置模块与 WEB 卡片可以单独保留，不影响其它链路。

#### 离线预览同步

`tools/gen_preview.py` 屏① FM 信息卡改成 `[RDS] 101.10 MHz 中央 音乐之声` + `存台 04/05 …`，底栏提示同步；第 ⑥ 屏手势表当时补上「短按切存台 / 双击切模式 / 长按搜台」（**§8.37 起改成按页面三行**）；页面底部新增 §8.33 说明块。WEB 预览的 mock 补了 `FMPRESETS / FMINFO / FMRESULT` 与 `/api/fm/*` 拦截，卡片里的输入框、改名按钮、CSV 按钮都能离线目检。

#### 验证

`_check/test_fm.cpp` **真实编译 `fm_presets.cpp` 与 `fm_scan.cpp`**（不是复制逻辑），用内存存储注入模拟「掉电重启」、用可控时钟 + TEF 场强桩驱动状态机，**§8.34 后扩充到 92 项断言全过**：

- CSV：表头 / 注释 / 空行 / 引号内逗号 / `""` 转义 / 单列 / MHz 与 kHz 两种写法 / 波段上下限 / 越界忽略 / 升序去重 / UTF-8 安全截断 / 往返一致
- 编辑：改名、改频率、同频拒绝、单台删、清空、**64 台上限**、**模拟重启后台数与自定义台名不丢**
- 自动保存：§8.34 起覆盖清空旧记忆（含台名）、追加只补新频点、空结果也清空并落盘、写盘 + 回读校验
- 状态机：331 点逐点调谐、非阻塞立即返回、重复启动拒绝、**局部峰合并（90.00/90.20 旁瓣不重复存）**、最小间距、阈值 60 只留最强台、**中止不提交**、完成回调一次、进度单调不回退、★全链路覆盖后旧频率与旧台名均清空、新频率重启不丢★
- 静态核对：双击窗口 / 三处手势接线 / 主循环 / RDS 后频率坐标 / ★标尺存台标记 y=76 / 搜台游标跟随★ / 底栏文案 / 9 个 WEB 路由 / status 字段 / WEB 卡片 / README §8.33 + §8.34

全工程 15 个编译单元 C++/C 语法预检通过；字库 28 项、WiFi 稳定性 73 项、AP 41 项、屏幕侧滚动 74 项、volume 51 项、stations 45 项、StreamTitle 42 项回归全通过。屏上 / WEB 预览重建并目检：屏① 频率紧贴 RDS 徽章、手势表 9 行不越界、WEB 卡片每行输入框与按钮排版正常。

> 沙盒无 ESP32 工具链 / TEF6686 实板 / 真实射频环境，**未替你烧录实测**。烧录后按顺序看：① 长按 A → 屏上第二行出现「搜台 xx.xx · 已收 N 台 · xx%」，走完弹「自动保存完成」；② 短按 A → 频率在 RDS 徽章后逐个跳、第二行 `存台 01/0N` 跟着变；③ 双击 A → 调频→调幅→网络电台循环（单击不抢跑）；④ WEB 打开「FM 自动搜台 / 预置台」改一个台名 → 导 CSV → ★§8.34 起覆盖搜台会清空旧记忆与台名，标尺只留新频率的小钉★；⑤ 断电重启仍停在上次那台、标尺小钉位置不变；⑥ 网络电台列表、StreamTitle 左滚、dBμV 位置、WiFi 稳定性全部照旧。城里若一台都搜不到，先把信号限值从 28 调到 20 再试。


### 8.34 标尺标出已存频率 · 覆盖搜台清空旧记忆 · 重启不丢

按实机追加要求：

> **屏幕侧搜索到、保存下来的频率在标尺上标明；下次执行自动全局搜索后，将上次记忆的频率清空，并记录新搜索到的频率，并且重启不丢失。**

§8.33 已经实现了「搜台 → 自动保存 → NVS 回读校验」，本轮补上**屏上标尺可视化**，并**按实机要求改掉两条覆盖语义**（§8.33 的「覆盖保留同频旧名」「空结果不清表」不再适用）。

#### ① 已保存频率标在标尺上

在 `fmamPanel` 内部 `y=76..82` 增加一排 `FM_PRESET_MAX` 颗 **3×6 px 小竖条**，正好落在频率卡（0..72）与当前频率游标（82..100）之间，紧贴游标顶部、不重叠，视觉上像刻度尺上插了一排小钉：

```
屏幕 y（fmamPanel 内部 / 绝对）      内容
    0..72   /   28..100    频率卡 + 强度卡
    76..82  /  104..110    ★本轮新增：存台小钉★
    82..100 /  110..128    当前频率游标（§8.30 位置不动）
    85..93  /  113..121    7 个灰色刻度
    90..92  /  118..120    标尺底线
   100..116 /  128..144    ★75.0 / 91.5 / 108.0 标签（§8.39）★
   116..174 /  144..202    信息卡
```

- **位置算法与游标同源**：`x = 2 + (f-lo)×296/span`，`lo/hi` 用 `band_min/band_max`，`clamp 2..298`。所以小钉和大频率数字、游标、RDS 后的频率三者永远对齐，不会偏一个像素。
- **三种颜色 / 状态**：

| 状态 | 小钉 | 含义 |
|---|---|---|
| 搜台进行中 | 橙色 `0xFFA500` | 本次逐个命中的频点，**屏上能看着小钉一颗颗亮起来** |
| 平时 · 非当前台 | 暗青 `0x2E8F98` | 已保存的预置 |
| 平时 · 当前选中台 | 模式强调色（FM 青） | 短按 A 切到哪台，哪颗就亮 |
| AM / 网络电台 | 整排隐藏 | FM 频率与 AM 标尺量程不同，不混画 |

- **搜台中游标跟着采样点走**：上一版状态机是直接 `tef_tune()` 逐点走的、不改 `app.fmFreqKhz`，所以游标一直停在搜台前的频率。本轮 `ui_update()` 在 `app.fmScanActive` 时把 `app.fmScanFreqKhz` 传给 `update_scale()`，游标从 75.0 一路扫到 108.0（§8.39），配合橙色小钉点亮，屏幕侧「正在搜索」有了完整反馈。
- **不闪**：用 FNV-1a 对「台数 + 各频率 + 模式 + 当前下标 + 搜台命中数/频点 + 强调色」算签名，签名不变时 `update_preset_marks()` 一个 LVGL 调用都不发；`set_pos_x` / `set_bg` / `show` 也都走 §8.30 的差异更新缓存，不会每 200ms 全量 invalidate。
- **开机就有**：小钉直接读 `fm_presets_list()`，而这张表由 `fm_presets_init()` 从 NVS 恢复（§8.33），所以**重启后小钉位置与当前高亮台一并恢复**，不需要额外持久化。

#### ② 下次全局搜台 → 清空上次记忆，只记新频率

`fm_presets_commit_scan(freqs, n, append)` 的覆盖分支改为：

```
append=false（长按 A / fmscan overwrite / WEB「全局搜台并保存」）
    out ← 空表                      // ★整张旧表作废：频率、台名、顺序全部丢弃★
    for f in freqs:                 // 只写本次搜到的
        越界/重复 → 跳过
        台名 = "FM xx.xx"（默认名，不再回查旧表、不沿用 WEB 改名）
    replace_list(out) → 写 NVS → 回读校验
append=true（追加搜台）
    out ← 旧表全部保留（含用户编辑过的台名）
    只补本次新频点，同频跳过
```

| 行为 | §8.33 | ★§8.34★ |
|---|---|---|
| 覆盖时的旧频率 | 与新结果合并 | **全部清空**，只留本次搜到的 |
| 覆盖时同频的 WEB 自定义台名 | 原样保留 | **随旧记录一起清空**，重置为 `FM 101.10` |
| 一个台都没搜到（`n==0`） | 保留原列表、提示重试 | **照常清空并落盘**，列表 0 台，提示调低限值 |
| 报告文案 | `覆盖（同名频率保留自定义台名）` | `已清空上次 N 台记忆 · 本次记录 M 台 · 列表共 M 台` |
| 追加搜台 | 保留旧表只补新点 | **不变** |
| 中止 / 落盘失败 | 不提交 / 回滚内存表 | **不变** |

- `app_state.cpp` 加 `s_scanAppend`：覆盖完成后把 `app.fmPresetIndex` **重置到第 1 个新频率**（旧下标可能指向新表里完全不同的台），再显式调谐回去；追加完成仍停在当前台。一个台都没搜到时回到搜台前的频率，标尺无小钉。
- **想保留自定义台名**：用 WEB「追加搜台」，或在覆盖搜台**之后**再改名。这是「清空上次记忆」的必然结果，行为明确可预期。
- 写入 NVS 失败会回滚内存表，不会出现「屏上清空了但重启又回来」。

#### ③ 重启不丢失

沿用 §8.33 的持久化链路，本轮未削弱：整份规范 CSV 写 `Preferences(trifm)/csv`，写后**回读逐字比对**，`saved / verified` 在 WEB 上可见；当前选中下标写 `triradio/fmpidx`。新增验证覆盖「搜台结果 → 模拟掉电重启 → 频率与台数完整恢复」「空结果清空 → 重启后仍是空表、旧记忆不复活」，标尺小钉因为直接读这张表，重启后自然全部复原。

#### 没改什么

- **A 键三手势**（短按切存台 / 双击切模式 / 长按搜台）、300ms 双击窗口、设置页与 B 键语义
- **TEF 搜台状态机**判据（331 点 / 局部峰 / 200 kHz 最小间距 / 阈值 10~60 dBμV）与 `tef_read_quality()` 一字未动；只新增 `fm_scan_found_freqs()` 给屏上读本次命中
- **WEB 可编辑台名、CSV 导入导出、9 个 `/api/fm/*` 路由**、`/api/status` 字段
- **网络电台节目表**（30K CSV / LittleFS）、StreamTitle 单向左滚、dBμV 下移 1.5 mm、WiFi 稳定性、V102 补丁、字库（`misans_16.c` / `misans_16m.c` 仍零改动零缺字）、`SZ_Radio` 配网
- 屏上布局：频率卡、强度卡、7 刻度、3 标签、游标、信息卡坐标全不动；小钉只用了原本空白的 `y=76..82`

#### 离线预览同步

屏① 标尺 `y=104..110` 画出 5 颗小钉（90.10 / 94.50 / 98.70 / 101.10 / 105.80），当前第 4 台亮青、其余暗青；底部新增 §8.34 说明块。WEB 卡片补一句「覆盖搜台会清空上次记忆（含台名），要保留请用追加搜台」。

#### 验证

`_check/test_fm.cpp` **92 项断言全过**（§8.33 是 75 项），本轮新增/改写：

- 覆盖清空：`105.80` 不再残留、报告含「已清空上次 4 台记忆」、同频旧台名 `我的最爱 FM` 重置为 `FM 101.10`、新频点默认名
- 空结果：`nullptr,0,false` 后列表 0 台、导出只剩表头、`saved && verified`、**模拟重启后仍是空表**
- 重启不丢：状态机搜完 → `fm_presets_init()` → 台数与频率恢复；全链路覆盖后新频率重启仍在
- 搜台中标尺：`fm_scan_found_freqs()` 首个命中 = 90.10，屏上可逐个点亮
- 静态核对：`update_preset_marks` / `presetMark[FM_PRESET_MAX]` / `PRESET_MARK_Y 76` / x 换算公式 / 搜台游标跟随 / AM·NET 隐藏 / `s_scanAppend` / 覆盖文案 / §8.34 章节

全工程 15 个编译单元 C++/C 语法预检通过；字库 28 项、WiFi 稳定性 73 项、AP 41 项、屏幕侧滚动 74 项、volume 51 项、stations 45 项、StreamTitle 42 项回归全通过。屏上 / WEB 预览重建并目检：屏① 小钉紧贴游标顶部不重叠、未压住 75.0/91.5/108.0 标签。

> 沙盒无 ESP32 工具链 / TEF6686 实板 / 真实射频环境，**未替你烧录实测**。烧录后按顺序看：① 长按 A → 游标从 75.0 扫到 108.0，橙色小钉逐个亮起；② 结束弹「已清空上次 N 台记忆 · 本次记录 M 台」，小钉变成青色且只剩这 M 颗；③ 再长按一次 A → 旧小钉先清掉、只标本次新搜到的；④ 短按 A → 亮青小钉跟着循环；⑤ 断电重启 → 小钉位置、台数、当前台全部复原；⑥ 网络电台列表、StreamTitle 左滚、dBμV 位置、WiFi 稳定性照旧。


### 8.35 实机崩溃修复：启动栈溢出（LoadProhibited 0xffffffff）

烧录 §8.34 版后实板连续重启，串口日志如下（重复 7 次，backtrace 完全一致）：

```
===== TriRadio-S3 V12  (LVGL 8.4 / esp_lcd / audioI2S) =====
[NET] 存储介质 FFat · /triradio-stations.csv
[NET] 节目表 48 台 · 3317/30720 字节 · 介质 FFat（30K 上限，台数不限）
[FM] 预置台：无历史记录，等待长按 A 全局搜台
Guru Meditation Error: Core  1 panic'ed (LoadProhibited). Exception was unhandled.
PC      : 0x403845d3   A2 : 0xffffffff   A11 : 0xffffffff
EXCCAUSE: 0x0000001c   EXCVADDR: 0xffffffff
Backtrace: 0x403845d0 ... 0x420037ad ... 0x4200228e ... 0x4037f82d
Rebooting...
```

#### 诊断：不是逻辑 bug，是 8 KB 任务栈被踩穿

崩溃点非常固定——**每次都停在 `[FM] 预置台：无历史记录` 打印完、函数返回那一刻**，有时日志甚至只输出到「等」字（串口 FIFO 还没发完就复位了）。三个寄存器特征互相印证：

| 特征 | 含义 |
|---|---|
| `EXCVADDR = 0xffffffff` | 去读地址 `0xffffffff` |
| `A2 = A11 = 0xffffffff` | Xtensa 参数寄存器被写成 -1 |
| 7 次 backtrace 完全一致 | 确定性越界，不是随机堆踩踏 |
| `LoadProhibited`（EXCCAUSE 0x1c） | 读非法地址，不是写 / 不是除零 |

根因在 `fm_presets.cpp`：**大数组全放在函数栈上**，而 arduino-esp32 3.x 的 `loopTask` 默认栈只有 **8192 字节**。

| 函数 | 原局部数组 | 单帧栈占用 |
|---|---|---|
| `fm_presets_init()` | `char buf[4096]` + `FmPreset tmp[64]` + `note[96]` | **≈ 6.6 KB** ← 启动致命点 |
| `fm_presets_import_csv()` | `tmp` + `sorted` + `backup` 三份 64 台 | ≈ 7.2 KB |
| `fm_presets_commit_scan()` | `out` + `backup` | ≈ 4.8 KB |
| `persist()` | `char back[4096]` | ≈ 4.0 KB |

启动调用链是 `setup() → app_state_load() → fm_presets_init() → nvs_load()`，链上还有 `Preferences` / `String` 等栈对象；6.6 KB 加上各层帧直接越过 8 KB 栈顶。函数返回时恢复的返回地址、A2/A11 已被踩成 `0xffffffff`，于是 CPU 跳去读 `0xffffffff` → `LoadProhibited`，日志来不及 flush 就复位。**`[NET]` 两条能完整打印，是因为 `stations_init()` 在它之前、且用的是堆 / PSRAM，栈帧很小。**

> 这条日志也是为什么之前的 PC 测试全过却仍然崩：PC 是 64 位进程、默认栈 8 MB，`char buf[4096]` 完全无害；语法预检与功能回归都照不到嵌入式任务栈水位。

#### 修复：三处，都是「把资源从栈/启动期挪走」

**① `fm_presets.cpp`：5 份工作区提到模块级 `static`（BSS）**

```
s_workCsv[4096]      NVS 载入 / 写后回读
s_workTmp[64]        parse_into 输出
s_workSorted[64]     import 排序副本
s_workBackup[64]     各操作回滚备份
s_workOut[64]        commit_scan 新表
s_workNote[96] / s_workName[33]
```

函数里只剩指针 + 几个标量，**栈帧从 6.6 KB 降到几十字节**。本模块所有入口都在同一个 `loopTask` 串行调用（`setup` / 主循环搜台 / `web_loop` 的 API），不存在重入；每个函数入口显式 `memset`，保证 PC 测试里反复 `fm_presets_init()` 模拟重启也干净。静态区合计约 16 KB，ESP32-S3 内部 SRAM 完全放得下，比 `heap` 更稳、无碎片。

**指针化后 `sizeof` 必须跟着换**：原来 `sizeof(backup)` 是数组大小，变成 `FmPreset*` 后会退化成 4 字节，回滚 / 排序 `memcpy` 会被悄悄截断。全文统一改成 `sizeof(s_workBackup)` 等数组本体，并用 PC 回归断言专门盯住这一点。

**② `ui.cpp`：64 个 LVGL 小钉改「按需懒创建」**

§8.34 在 `ui_init()` 里一次性预建了 `FM_PRESET_MAX=64` 个 `lv_obj`，而 `lv_conf.h` 的 `LV_MEM_SIZE` 只有 **48 KB**，每个对象还要为 local style 单独分配；开机明明 0 台存台却先吃掉一大块内存池，是第二个隐患。现在：

- `ui_init()` 不再创建任何小钉对象，`presetMark[]` 保持空
- `update_preset_marks()` 里 `if (on && !presetMark[i]) presetMark[i] = mk_mark(2)`，真正要显示才建，之后复用、只切 `show()`
- 新增精简工厂 `mk_mark()`：只设 `bg_color / bg_opa / border_width / radius` 4 个 style，比 `mk_box()` 少两次 local-style 分配

**视觉与坐标一字未改**：`y=76..82`、三态颜色、`2+(f-lo)×296/span`、FNV-1a 差异更新、搜台游标跟随全部照旧。

**③ `TriRadio-S3.ino`：分段启动日志 + 栈水位**

```c
[BOOT] 状态载入完成 · 任务栈余量 N 字节
[BOOT] 显示初始化前 · 任务栈余量 N 字节
[BOOT] LVGL 就绪 · 任务栈余量 N 字节
[BOOT] UI 构建完成 · 任务栈余量 N 字节
```

`uxTaskGetStackHighWaterMark(NULL)` 直接报 `loopTask` 剩余栈，实板一眼就能确认修复是否生效；万一还崩，看最后打印到哪一段即可定位。用 `#if defined(ARDUINO) && defined(ESP32)` 包裹，PC 语法预检展开成 0、不依赖 FreeRTOS 头文件。

#### 没改什么

- 覆盖搜台清空旧记忆、标尺小钉、重启不丢（§8.34）全部行为不变
- A 键三手势、TEF 状态机判据、WEB 9 个 API、网络电台节目表、StreamTitle 单向左滚、dBμV 位移、WiFi 稳定性、V102 补丁、字库、`SZ_Radio` 配网
- `stations.cpp` / `web.cpp` 复查过，最大局部数组只有 256 字节，无需改动

#### 验证

`_check/test_fm.cpp` **103 项断言全过**（§8.34 是 92 项，本轮 +11）：

- 功能：静态工作区在同一进程里反复 `init` 不残留（含 `load` 失败分支）、CSV / 改名 / 回滚 / 覆盖清空 / 模拟重启 / 状态机 331 点全部照旧
- 静态：`fm_presets.cpp` 无残留局部大数组、5 份 static 工作区就位、指针化后 `sizeof` 全部指向数组本体、每个入口显式清零
- 静态：`ui.cpp` 不再预建 64 个对象、有 `mk_mark()` 懒创建；`.ino` 有三段日志与栈水位

全工程 15 个编译单元 C++/C 语法预检通过；字库 28 项、WiFi 稳定性 73 项、AP 41 项、屏幕侧滚动 74 项、volume 51 项、stations 45 项、StreamTitle 42 项回归全通过。

> 沙盒无 ESP32 工具链 / TEF6686 实板，**未替你烧录复测**。修复依据是「栈用量计算 + 崩溃寄存器特征 + PC 回归」三者互相印证。

#### 烧录后怎么确认

1. 串口应顺序出现 4 条 `[BOOT]` 日志，且**不再重启**；记下栈余量（修复前该值应只有几百字节甚至看不到，修复后应有数 KB）
2. 长按 A 搜台 → 橙色小钉逐个亮 → 结束只剩本次频率的青色小钉
3. 断电重启 → 小钉位置、台数、当前台复原
4. WEB 改名 / 导 CSV / 覆盖搜台 / 中止 / 阈值调整全部照旧

**万一仍崩**：把最后一条 `[BOOT]` 日志和新的 backtrace 发回来，就能直接定位是哪一段；若能提供编译产出的 `.elf`，用 `xtensa-esp32s3-elf-addr2line -e firmware.elf 0x403845d3 0x420037ad ...` 可把地址精确到源码行。另外也请确认 Arduino IDE 的 **Tools → Partition Scheme / PSRAM** 与 README 一致（`16M Flash (3MB APP / 9.9MB FATFS)` 或 `Huge APP`、PSRAM `OPI`），分区表不匹配是另一类常见的启动期 `LoadProhibited`。


### 8.36 删除 FM 页 RDS 徽章后边的「等待电台信息」

按实机要求：**屏幕侧，把 FM 调频页面 RDS 后边的「等待电台信息」删除。**

#### 改法：只在屏上过滤，不动状态与诊断

`app_state_load()` 开机把 `app.rdsPs` 初始化为 `等待电台信息`，`tef_read_status()` 在未解调 / 未拿到 `Get_RDS_Data` 有效 B/C/D block 时也写同一个串。这个占位对 WEB `/api/status` 的 `rds` 字段和排查「是不是还没锁台」有用，所以**保留数据本体**，只让 FM 页面不显示它。

`ui.cpp` 新增：

```c
#define RDS_PS_WAIT_TEXT   "等待电台信息"
#define RDS_PS_WAIT_MORE   RDS_PS_WAIT_TEXT "…"   /* 旧 mk_label 初始文本 */

static const char* fm_rds_ps_for_screen(const char* ps) {
  if (!ps || ps[0] == '\0') return "";
  if (strcmp(ps, RDS_PS_WAIT_TEXT) == 0 ||
      strcmp(ps, RDS_PS_WAIT_MORE) == 0) return "";
  return ps;
}
```

两处接线：

| 位置 | 旧 | ★新★ |
|---|---|---|
| `ui_init()` 创建 `rdsPsLbl` | `mk_label(..., "等待电台信息…", ...)` | `mk_label(..., "", ...)`，首帧不再闪占位 |
| `ui_update()` 刷第一行右段 | `set_text(rdsPsLbl, app.rdsPs)` | `set_text(rdsPsLbl, fm_rds_ps_for_screen(app.rdsPs))` |

- **真实 RDS PS 不受影响**：锁台拿到 `CITY FM` / 任意 4 字符 PS 时照常显示在 `x=166..298`；只有占位串被映射成空串。
- **WEB 后台 / `/api/status` / 串口诊断不变**：仍能看到 `等待电台信息`，便于区分「没 RDS」与「屏显链路异常」。
- **坐标与样式一字未动**：`[RDS 6..48] [101.10 54..130] [MHz 130..166] [RDS PS 166..298]`、`y=116, 304×58` 信息卡、第二行存台状态、标尺小钉、A 键手势、StreamTitle 左滚全部照旧。
- 差异更新 `set_text()` 仍然有效：占位→空串、空串→真实 PS、真实 PS→空串都走内容比较，不会每 200ms 触发重绘。

#### 离线预览同步

屏① 改成未锁台状态：RDS 徽章后仍是 `101.10 MHz`，右段**留空**；说明块新增「未锁台右段 / 真实 PS / WEB 诊断」三行对照。WEB 后台预览不变。

#### 验证

`_check/test_fm.cpp` 扩到 **106 项断言全过**（§8.35 是 103 项，本轮 +3 项静态核对）：

- `ui.cpp` 有 `fm_rds_ps_for_screen()` 与两处占位常量，且不再把 `app.rdsPs` 直接喂给 `rdsPsLbl`
- `rdsPsLbl` 创建初值为空串，不再出现 `"等待电台信息…"` 初始文本
- `app_state.cpp` / `web.cpp` 仍保留占位与 `rds` 字段，确认「只删屏上、不动诊断」
- README §8.36 与 `修复说明.txt` 就位

全工程 15 个编译单元 C++/C 语法预检通过；字库 28 项（新增中文零缺字）、WiFi 稳定性 73 项、AP 41 项、屏幕侧滚动 74 项、volume 51 项、stations 45 项、StreamTitle 42 项回归全通过。屏上 / WEB 预览重建并目检：屏① 第一行右段为空白，第二行与标尺小钉不受影响。

> 沙盒无 ESP32 工具链 / TEF6686 实板，**未替你烧录实测**。烧完看两点：未锁台时 RDS 后不再出现「等待电台信息」；调到有 RDS 的强台时右段会自动出现真实 PS（例如 `CITY FM`），WEB 状态行仍如常。


### 8.37 A 键手势按页面分派（AM / 网络电台重排）

按实机要求：

> **屏幕侧，AM 调幅页面：A 键单击循环切换 短波、中波、长波；双击 A 切换到网络电台页面；长按 A 留空无动作。网络电台：单击 A 留空无动作；双击 A 切换到 FM 调频页面；长按 A 留空无动作。**

FM 页**完全不变**：单击 A 循环切换已保存频率、双击 A 切到 AM、长按 A 全频段搜台并自动保存。

#### 当前手势总表

| 页面 | A 单击 | A 双击 | A 长按 |
|---|---|---|---|
| **FM 调频** | 循环切换已保存频率（`app_cycle_fm_preset(1)`） | 切到 AM（`app_cycle_mode()`） | 全局搜台并自动保存（`app_fm_scan_start(false)`） |
| **AM 调幅** | **短波 → 中波 → 长波 → 短波** | **切到网络电台**（`app_set_mode(MODE_NET,true)`） | **留空无动作**（★§8.38 起改为弹出 17 段频率菜单★） |
| **网络电台** | **留空无动作** | **切回 FM 调频**（`app_set_mode(MODE_FM,true)`） | **留空无动作** |

#### 关键实现

`encoder.cpp` 把原来的全局「单击切存台 / 双击三模式循环 / 长按任何页面都搜台」改成**按第一下所在页面分派**：

1. **300ms 双击窗口锁定页面**：新增 `s_aPendingMode`。第一下 A 短按记下 `app.mode`，窗口内第二下调用的 `onDouble(true, at)`、超时派发的 `onShort(true, at)` 都用这个 `at`，不再读「当前」模式。WEB / 串口命令恰在这 300ms 里改了模式，手势也不会飘到另一个页面。
2. **AM 单击用显式顺序表**：`kAmClickOrder[3] = { AM_SW, AM_MW, AM_LW }`，第一下必为短波、随后中波、长波、再回短波。没有复用 `app_cycle_am_band()`——它按 `AM_LW/MW/SW` 枚举顺序，默认中波时第一下会落到长波，和要求的顺序不一致。`am_click_track_mode()` 在离开 AM 时复位，重新进入 AM 仍从短波开始；WEB / 设置页手动改波段不影响这个循环起点。
3. **AM / 网络页长按直接 `return`**：不弹提示、不切页、不搜台、不改静音。只有 `app.mode == MODE_FM` 才调用 `app_fm_scan_start(false)`。
4. **FM 双击仍是 `app_cycle_mode()`**：当前枚举 `FM=0 / AM=1 / NET=2`，所以 FM→AM；AM / 网络页双击改用显式 `app_set_mode()`，保证「AM→网络、网络→FM」不被通用循环误伤。
5. **B 键与组合键没动**：B 旋转音量、B 短按静音、B 长按不进设置页、A+B 同时短按进设置页、`longFired` 屏蔽组合键，全部保持 §8.28 状态。

#### 屏上 / WEB 同步

- 底栏提示按页面切换（都 ≤192px，单行 CLIP 不裁字）：

| 页面 | 非静音底栏 |
|---|---|
| FM | `A切台·连按换页·B音量` |
| AM | `A波段·连按网络·B音量` |
| 网络电台 | `连按回FM·B音量/静音` |
| 静音（三页统一） | `已静音 · B 短按解除` |

- 第 ⑥ 屏离线预览手势表改成「FM 页 A / AM 页 A / 网络页 A」三行；WEB 播放控制卡片、FM 卡片说明、空列表提示也同步为「FM 页长按 A」口径。
- AM 信息卡仍只保留标题 `AM / 短波 SW · 7200 kHz` + `步进 9 kHz · 模拟直出`，没有加回波段 chip；切波段靠通知浮层反馈，A 单击现在就是屏上主入口。

#### 没改什么

- FM 预置表 / 覆盖搜台清空旧记忆 / 标尺小钉 / 重启不丢（§8.33~§8.34）
- StreamTitle 单向左滚、dBμV 下移、WiFi 稳定性、V102 补丁、启动栈溢出修复（§8.35）
- RDS 屏上占位删除（§8.36）、音量 0–100 / MAX / 静音徽章、响度对齐
- `SZ_Radio` 免密码、`sziradio-s3.local`、WEB 9 个 `/api/fm/*` 路由、网络电台 CSV
- `misans_16.c` / `misans_16m.c` / `lv_conf.h` 零改动，编译体积不变

#### 验证

`_check/test_volume.cpp` 真实编译 `encoder.cpp`，§8.37 时扩到 39 项；**§8.38 后为 51 项全过**（新增 12 项菜单手势断言）：

- FM 单击仍切存台；网络电台单击零调用、零提示
- AM 单击顺序 `AM_SW → AM_MW → AM_LW → AM_SW`；离开 AM 再回来第一下仍是短波
- AM 双击 → 网络电台、网络双击 → FM、FM 双击 → AM
- AM / 网络页长按零调用、零提示、零切页；FM 长按仍调用 `app_fm_scan_start`
- `s_aPendingMode = app.mode` / `onDouble(true, at)` / `onShort(true, at)` 静态核对
- 原有 B 长按、A+B 组合键、音量查表、响度对齐、MAX 断言全部照旧

`_check/test_fm.cpp` 的 106 项断言同步改为检查 §8.37 分派与三页底栏文案，仍全过。全工程 15 个编译单元 C++/C 语法预检通过；字库 28 项、WiFi 稳定性 73 项、AP 41 项、屏幕侧滚动 74 项、stations 45 项、StreamTitle 42 项回归全通过。屏上 / WEB 预览重建并目检：第 ⑥ 屏按页面三行、屏① / 屏③ 底栏文案、§8.37 说明块正常。

> 沙盒无 ESP32 工具链 / TEF6686 实板，**未替你烧录实测**。烧完按顺序看：① FM 页三手势照旧；② 双击进 AM，A 单击依次出「短波 / 中波 / 长波」通知与标题变化；③ AM 长按屏上完全无反应；④ AM 双击进网络电台，单击 / 长按都无反应；⑤ 网络电台双击回 FM；⑥ 设置页仍只能 A+B 同时短按进入。


### 8.38 AM 频率菜单（17 段）· 长按 A 弹出 / A 旋转选择 / A 单击确认

按实机要求：

> **屏幕侧 AM 调幅页面将生成一个频率菜单：LW 144-288 / AM 531-1701 / 160M 2300-3500 / 80M 3500-4000 / SW1 4000-5500 / SW2 5500-6500 / 40M 6500-7300 / SW3 7200-8000 / SW4 9000-11000 / SW5 11000-13000 / SW6 13000-14000 / 20M 14000-15000 / SW7 15000-17000 / SW8 17000-18000 / 15M 20000-21400 / SW9 21400-22800 / CB 26000-27000，长按 A 弹出，A 旋转选择，A 单击确认。**

#### ① 17 段表（单位 kHz，★§8.40 修订第 02 段★）

> ★ 上面「按实机要求」的引用是 §8.38 当时的原文，**第 2 段 `AM 531-1701` 自 §8.40 起按新要求改为 `AM 525-1605`**。下表与 `am_menu.cpp` 数据表已是当前口径；其余 16 段数字一字未动。

新增 `am_menu.h` / `am_menu.cpp`，段名全部是纯 ASCII，不需要补字库。

| # | 段 | 范围 | # | 段 | 范围 | # | 段 | 范围 |
|---|---|---|---|---|---|---|---|---|
| 1 | LW | 144–288 | 7 | 40M | 6500–7300 | 13 | SW8 | 17000–18000 |
| 2 | AM | **525–1605**（§8.40） | 8 | SW3 | 7200–8000 | 14 | 15M | 20000–21400 |
| 3 | 160M | 2300–3500 | 9 | SW4 | 9000–11000 | 15 | SW9 | 21400–22800 |
| 4 | 80M | 3500–4000 | 10 | SW5 | 11000–13000 | 16 | CB | 26000–27000 |
| 5 | SW1 | 4000–5500 | 11 | SW6 | 13000–14000 | | | |
| 6 | SW2 | 5500–6500 | 12 | 20M | 14000–15000 | | | |

**两处「看起来不合理」是用户原始清单的一部分，故意保留**：① `40M(6500–7300)` 与 `SW3(7200–8000)` 重叠 7200–7300；② `SW8` 截止 18000、下一段 `15M` 从 20000 起，中间 18000–20000 无段。另外 `LW` 下限 **144** 低于旧 `LW_MIN_KHZ=153`，`CB` 上限 **27000** 高于旧 `SW_MAX_KHZ=26100`——旧的三段常量已经装不下这张表。

每段还带一个 `phys` 字段，映射回 TEF6686 的**三个物理模块**：`LW→AM_LW`、`AM→AM_MW`、其余 15 段全部 `→AM_SW`。菜单段是逻辑分组，不等于物理波段；`tef_tune()` 仍按物理模块调谐。

#### ② 手势（AM 页）

| 状态 | A 旋转 | A 单击 | A 双击 | A 长按 | B |
|---|---|---|---|---|---|
| **菜单关闭** | 段内调谐 | 短波→中波→长波 循环（§8.37） | 切到网络电台 | ★**弹出菜单**★ | 短按静音 / 长按轻提示 |
| **菜单打开** | ★**上下选段**★ | ★**确认并调谐**★ | 禁用 | 取消 | 短按 / 长按 = 取消 |

- **菜单内 A 单击必须立即生效**：§8.37 给 A 单击加了 300ms 双击挂起窗口，如果照搬，第一下会被挂起、第二下被判成双击切到网络电台，「确认」根本不可用。所以 `pollOne()` 里菜单态走独立分支，直接 `ui_am_menu_confirm()`、`s_aPending=false`，**不进双击窗口**；`onDouble()` 也在菜单态直接返回。
- **再长按 A / B 短按 / B 长按 = 取消**，不改变频率、不改静音、不弹「A+B」提示；**A+B 组合键在菜单态被屏蔽**，不会误开设置页。
- 菜单外 AM 单击仍保留 §8.37 的短/中/长波快切。`encoder.cpp` 顶部有 `AM_MENU_CLICK_OUTSIDE_CYCLE`，设 `0` 即可让菜单外单击也变无动作，只留「长按→旋转→单击」一条路径。
- WEB / 串口等价命令：`ammenu SW9`、`ammenu 16`、`ammenu CB`（名称大小写不敏感，也接受 `1..17`）。

#### ③ 范围钳位：band_min / band_max 改成读当前菜单段

这是本轮能成立的关键。`config.h` 里原来按 `AmBand` 三选一的 `band_min()/band_max()` **移到 `app_state.h`**（调用点 `app_state.cpp` / `ui.cpp` 都已 include 它，签名不变）：

```c
static inline uint32_t band_min(RadioMode m, AmBand b) {
  if (m == MODE_FM) return FM_MIN_KHZ;
  if (m == MODE_NET) return 0;
  if (app.amRangeHi > app.amRangeLo) return app.amRangeLo;   /* ★菜单段★ */
  return b == AM_LW ? LW_MIN_KHZ : (b == AM_MW ? MW_MIN_KHZ : SW_MIN_KHZ);
}
```

`AppState` 新增 `amMenuIndex / amRangeLo / amRangeHi / amMenuName[8]`。于是**一处改动同时生效**：

- `app_set_freq()` / `app_tune()` 的钳位与到顶回绕都落在选中段内
- `ui_update()` 的标尺 3 个刻度标签本来就用 `band_min/max` 动态算，选中 `CB` 后自动变成 `26000 / 26500 / 27000`，不用改标尺代码
- AM 信息卡标题变成 `AM / CB 26000-27000 · 26000 kHz`，一眼确认选中结果

`am_menu_init()` 在 `app_state_load()` 里、`setup()` 首次 `tef_tune()` 之前调用：从 NVS `triam/seg` 读回上次选中的段（默认 `AM 525-1605`），写范围与物理波段；**若旧频率不在这段内就落到段首**，避免开机频率与标尺量程打架。

#### ④ 选中后的频率与持久化

`app_set_am_menu_band(idx)` → `am_menu_apply(idx)` 先记下「切换物理波段之前」用户看到的频率，再写范围 / 段名 / `app.amBand` / `cfg.lastAmBand`，然后：

- 当前频率**落在新段内 → 保留**（例如 7250 kHz 在 `40M` 与 `SW3` 重叠区，来回切都不跳）
- 否则**取该段下限**（例如从 990 kHz 选 `CB` → 26000 kHz）
- 最后 `app_set_freq()` 调谐、`putUChar("seg", idx)` 落盘、弹通知

`Preferences` 命名空间是 `triam`，与 FM 预置 `trifm`、网络电台 FFat 文件完全隔离。重启后段、频率、标尺量程一起复原。

#### ⑤ 屏上浮层：按需创建，不挤 LVGL 内存池

`ui.cpp` 新增 `am_menu_build()` —— **第一次弹出时才创建** 7 行可见窗口（序号+段名 / 范围 kHz 右对齐 / 选中行深橙高亮 / `01/17` 计数 / 底部操作提示），之后只 `show/hide` 复用，不反复 `create/del` 产生碎片。开机一个对象都不占。§8.35 刚把 64 个标尺小钉改成懒创建，这里沿用同一原则（`LV_MEM_SIZE` 只有 48 KB）。

浮层 `x=16..304, y=26..212`，17 段用 7 行滚动窗口（选中项自动保持可见），不遮挡状态栏与底栏。菜单弹出期间**不弹通知浮层**挡住列表，底栏提示换成 `A旋转·A单击确认·B取消`；确认后菜单收起，通知正常显示。WEB / 命令把模式切走时菜单静默收起。

#### ⑥ 没改什么

- FM 页三手势、FM 预置表 / 覆盖搜台清空 / 标尺小钉 / 重启不丢（§8.33~§8.34）
- 网络电台页单击 / 长按无动作、双击回 FM（§8.37）；A+B 组合键仍是设置页唯一入口
- StreamTitle 单向左滚、dBμV 下移、WiFi 稳定性、V102 补丁、启动栈溢出修复（§8.35）、RDS 屏上占位删除（§8.36）
- 音量 0–100 / MAX / 静音徽章 / 响度对齐、`SZ_Radio` 免密码、`sziradio-s3.local`
- 网络电台 CSV / FFat、WEB 9 个 `/api/fm/*` 路由
- `misans_16.c` / `misans_16m.c` / `lv_conf.h` **零改动**（菜单段名与范围全是 ASCII，屏上中文用字库已有字形）

#### ⑦ 验证

新增 `_check/test_am_menu.cpp` **真实编译 `am_menu.cpp`，§8.38 当时 35 项；§8.40 起 39 项断言全过**：

- 17 段名称 / 上下限 / 物理波段与实机清单逐项一致；LW 144 低于旧下限、CB 27000 高于旧上限、40M 与 SW3 重叠、18000–20000 空档全部原样保留
- 段名查找（大小写不敏感）、`1..17` / `0..16` 序号、越界返回 `0xFF`
- 索引循环（第 1 段往回一格 → CB、连转 17 格回原段）
- 开机默认段、选中后范围 / 物理波段 / cfg 同步、段内频率保留、段外落到段首
- **内存版 Preferences 真实往返**：选中 SW9 → 模拟重启 → 仍是 SW9；再切 CB → 重启仍是 CB
- `band_min/max` 在 AM 读菜单范围、FM / NET 分支不变、未初始化时回退旧常量
- 静态核对：`encoder.cpp`（长按弹菜单 / 旋转选段 / 单击确认 / 屏蔽组合）、`ui.cpp`（按需浮层 / 不弹通知）、`app_state.cpp`（开机恢复 / `ammenu` 命令）、`am_menu.cpp` 数据表

`_check/test_volume.cpp` 真实编译 `encoder.cpp`，**51 项断言全过**（§8.38 +12）：AM 长按弹菜单、菜单内 A 旋转只选段不调谐、再长按 A / B 短按 / B 长按取消、菜单内双击禁用、`onShort` 兜底返回、FM / 网络页长按仍按 §8.37。

`_check/test_fm.cpp` 106 项同步改为检查 §8.38 底栏文案，仍全过。全工程 **17 个编译单元** C++/C 语法预检通过；字库 28 项（零缺字）、WiFi 稳定性 73 项、AP 41 项、屏幕侧滚动 74 项、stations 45 项、StreamTitle 42 项回归全通过。屏上 / WEB 预览重建并目检：新增第 ⑦ 屏菜单浮层、17 段完整对照表、屏② 信息卡与底栏、屏⑥ 手势表正常。

> 沙盒无 ESP32 工具链 / TEF6686 实板 / 真实射频环境，**未替你烧录实测**。烧完按顺序看：① AM 页长按 A → 弹出 7 行菜单；② A 旋转 → 高亮与 `NN/17` 跟着走；③ A 单击 → 菜单收起、通知显示段名、信息卡标题与标尺 3 个刻度同步变成该段范围；④ 再长按 A → 菜单弹出但改 B 短按取消，频率不变；⑤ `ammenu CB` → 标尺变 26000/26500/27000；⑥ 断电重启仍停在 CB 段；⑦ FM 页三手势、网络页手势、A+B 进设置页全部照旧。


### 8.39 FM 调频量程改为 75–108 MHz（屏幕侧）

按实机要求：

> **屏幕侧 FM调频 从75-108MHz**

#### 改动核心：一个宏

`config.h`：

```c
#define FM_MIN_KHZ   75000UL   /* ★§8.39：原 87500UL（87.5 MHz）★ */
#define FM_MAX_KHZ  108000UL   /* 108.0 MHz，不变 */
```

`FM_MIN_KHZ` 本来就是全工程 FM 量程的唯一来源，所以**一处改动同时联动**：

| 位置 | 旧（87.5–108.0） | ★新（75.0–108.0）★ |
|---|---|---|
| 屏上标尺 3 个刻度（`update_scale()` 动态算） | `87.5 / 98.0 / 108.0` | **`75.0 / 91.5 / 108.0`** |
| 游标与存台小钉 `x=2+(f-lo)×296/span` | span=20500，`101.10` → x=196 | **span=33000，`101.10` → x=236** |
| `app_tune()` / `app_set_freq()` 钳位与到顶回绕 | 下限 87500 | **下限 75000** |
| `fm_presets.cpp` `freq_valid()` → CSV 导入 / WEB 加台 / 改频 | `87.50` 是下限、`88.00` 之前算越界示例 | **`75.00` 是下限、`87.50` 变合法、`74.90` 仍拒绝** |
| `fm_scan.cpp` `total_steps()` | `(108000-87500)/100+1` = **206 点** | **`(108000-75000)/100+1` = 331 点** |
| `tef_tune()` 的 10 kHz 单位换算 | 87500 → raw 8750 | **75000 → raw 7500**（`Tune_To` 直接吃频率值，没有额外 87.5 下限寄存器） |

`ui.cpp` 的三个静态初始标签也改成 `"75.0" / "91.5" / "108.0"`，与 `update_scale()` 首帧结果一致，**不会闪一下旧标签**。

#### 所有用户可见文案统一

- 屏上通知：`全局搜台 75.0→108.0 MHz`
- 串口：`[FM] 全局搜台启动 75.00~108.00 MHz · 331 点 · 限值 28 dBμV`
- WEB `/api/fm/scan` 报告与 `fmscan` 命令报告：`FM 全局搜台 … · 75.0→108.0 MHz`
- WEB 信号限值说明：`★75.0→108.0 MHz（§8.39）★ 逐点扫描 331 点`
- CSV / WEB 频率校验失败提示：`失败：频率须在 75.00~108.00 MHz`
- `fm_scan.h` / `config.h` / `app_state.h` / `fm_presets.h` 注释同步
- 屏上预览屏① 的游标、五颗小钉、三个刻度标签按新公式重排；WEB 预览 mock 的扫台起点 `fmScanFreqKhz` 改 75000

#### 没改什么

- FM 页 A 键三手势（单击切存台 / 双击进 AM / 长按全局搜台）、FM 预置表 / 覆盖搜台清空 / 标尺小钉 / 重启不丢
- AM 频率菜单 17 段（§8.38）、AM 页手势、网络电台页手势、A+B 进设置页、B 键全部语义
- RDS 屏上占位删除（§8.36）、StreamTitle 单向左滚、dBμV 下移、WiFi 稳定性、V102 补丁与 init 表、启动栈溢出修复（§8.35）
- 音量 0–100 / MAX / 静音徽章、`SZ_Radio` 免密码、`sziradio-s3.local`、WEB 9 个 `/api/fm/*` 路由
- **`misans_16.c` / `misans_16m.c` / `lv_conf.h` 零改动**：`75.0` / `91.5` / `75.00` 全是 ASCII，字库零缺字、编译体积不变
- **TEF6686 补丁表 / 初始化表 / `tef_set_band()` 一字未动**：本轮只改软件量程与屏上显示

> ⚠️ **射频覆盖提示**：75.0–87.5 MHz 属于标准 FM 广播频段之下（部分地区为 OIRT / 校园 / 其他业务）。`Tune_To` 寄存器能发这个频率，但**能否真正锁台、读出场强取决于 TEF6686 实板、补丁版本与天线**。沙盒无实板与真实射频环境，未替你实测；若实板在该段读回 0 dBμV，把 `FM_MIN_KHZ` 改回 `87500UL` 即可完整回退，其余代码不用动。

#### 验证

`_check/test_fm.cpp` 真实编译 `fm_presets.cpp` + `fm_scan.cpp`，**112 项断言全过**（§8.38 是 106 项，本轮 +6）：

- 功能：CSV 下限改为 `75.00`、上下限 `75000~108000`、`74.90` 被拒绝、**`87.50` 现在可以正常存台**、`108.00` 上限包含
- 功能：331 点状态机跑完（`TUNE→SETTLE→READ` 约 994 次循环）、`g_tuneCalls >= 331`、进度 100、完成回调一次、局部峰 / 最小间距 / 阈值 / 中止 / 覆盖清空 / 重启不丢全部照旧
- 屏上小钉中途命中的采样循环从 400 放宽到 700 次（90.10 在新量程里是第 151 个采样点，400 次只能走到约 88 MHz）
- 静态：`FM_MIN_KHZ 75000UL` / `FM_MAX_KHZ 108000UL`、串口与 WEB 与 CSV 文案统一 `75.0→108.0`、标尺初始标签 `75.0 / 91.5`、README §8.39 / 修复说明就位

全工程 **17 个编译单元** C++/C 语法预检通过；字库 28 项（零缺字）、AM 菜单 39 项、volume 51 项、WiFi 稳定性 73 项、AP 41 项、屏幕侧滚动 74 项、stations 45 项、StreamTitle 42 项回归全通过。屏上 / WEB 预览重建并目检：屏① 标尺 `75.0 / 91.5 / 108.0`、游标 x=236、五颗小钉同公式右移、§8.39 说明块正常。

> 沙盒无 ESP32 工具链 / TEF6686 实板 / 真实射频环境，**未替你烧录实测**。烧完按顺序看：① FM 屏标尺左端显示 `75.0`；② 旋钮 A 往下调到 `75.00` 停住、再往下回绕到 `108.00`；③ 长按 A → 通知 `75.0→108.0`、串口打印 331 点、游标从 75.0 扫到 108.0；④ WEB「单台增加」填 `75.00` 成功、填 `74.90` 提示 `75.00~108.00 MHz`；⑤ CSV 导入 `75.00` 一行被保留；⑥ AM 17 段菜单、网络电台、A+B 设置页、音量 MAX 全部照旧。


### 8.40 AM 频率菜单第 02 段：531-1701 → 525-1605 kHz（屏幕侧）

按实机要求：

> **屏幕侧 AM调幅页面 频率菜单：02 AM 频率 531-1701 改为525-1605**

#### 改动：只动数据表的一行

`am_menu.cpp` 的 17 段表：

```c
/*  1 */ { "AM",    525,  1605, AM_MW },   /* ★§8.40：原 531-1701★ */
```

其余 **16 段名称 / 上下限 / 物理波段全部一字未动**（LW、160M、80M、SW1~SW9、40M、20M、15M、CB）。`AM_MENU_DEFAULT = 1` 仍指向这一段，注释同步成「默认 AM 525-1605」。

#### 为什么屏上会跟着变

§8.38 已经把 `band_min() / band_max()` 改成读「当前菜单段」的 `app.amRangeLo / amRangeHi`，而 `am_menu_init()` 开机把选中段写进这两个字段。所以**不需要改 `ui.cpp` 一行**，下面三处屏上显示自动联动：

| 屏上位置 | 旧（531–1701） | ★新（525–1605）★ |
|---|---|---|
| AM 页标尺 3 个刻度 | `531 / 1116 / 1701` | **`525 / 1065 / 1605`** |
| 标尺游标（990 kHz）`x=2+(f-lo)×296/span` | span=1070 → x≈129 | **span=1080 → x≈129**（几乎不变） |
| AM 信息卡标题 | `AM / AM 531-1701 · 990 kHz` | **`AM / AM 525-1605 · 990 kHz`** |
| 频率菜单浮层第 2 行 | `02 AM   531-1701 kHz` | **`02 AM   525-1605 kHz`** |

旋钮调谐钳位与到顶回绕、WEB `ammenu AM` 选中后的目标频率、串口开机日志 `[AM] 频率菜单：AM 525-1605 kHz · 共 17 段` 也一起跟着变。

#### 两个容易混淆、但**故意没改**的地方

1. **`config.h` 的 `MW_MIN_KHZ 531` / `MW_MAX_KHZ 1602`**：这是 §8.38 之前「三大物理波段」的**未初始化兜底常量**，不是菜单段范围。`am_menu_init()` 一旦跑完，`app.amRangeHi > app.amRangeLo` 成立，`band_min/max` 就走菜单段，根本不会读这两个宏。让它们保持原值，老逻辑与 PC 回退测试都不受影响。
2. **TEF6686 的 MW 硬件自动判定范围 522–1710 kHz**（`tef_set_band()` 注释里写明）：525–1605 是它的合法子集，`Tune_To` 直接吃频率值，不需要改驱动 / 补丁表 / 初始化表。

#### 开机与重启

NVS `triam/seg` 存的是**段下标**（0..16），不是范围数值。所以从旧固件升级后：
- 若上次选中的就是第 02 段 → 下标仍是 1，开机自动套用 **525–1605**，旧频率 990 kHz 仍在段内，**不会被顶到段首**；
- 若上次选中的是其他段 → 完全不受影响；
- 选中段、频率、标尺量程、当前下标仍按 §8.38 的 NVS 逻辑重启保留。

#### 没改什么

- 其余 16 个菜单段、`AM_MENU_COUNT 17`、`AM_MENU_VISIBLE 7`、菜单浮层坐标与按需创建
- AM 页长按弹菜单 / A 旋转选择 / A 单击确认 / 取消手势、A+B 组合键屏蔽
- **FM 75–108 MHz 量程（§8.39）**、FM 页三手势、FM 预置表 / 覆盖搜台 / 标尺小钉 / 331 点状态机
- 网络电台手势、StreamTitle 单向左滚、dBμV 下移、WiFi 稳定性、V102 补丁、启动栈溢出修复
- 音量 0–100 / MAX / 静音徽章、`SZ_Radio` 免密码、`sziradio-s3.local`、WEB 全部路由
- **`misans_16.c` / `misans_16m.c` / `lv_conf.h` 零改动**：`525` / `1605` / `1065` 全是 ASCII，字库零缺字、编译体积不变

#### 验证

`_check/test_am_menu.cpp` 真实编译 `am_menu.cpp`，**39 项断言全过**（§8.38 是 35 项，本轮 +4）：

- 17 段 REF 对照表的第 02 段改为 `525 / 1605 / AM_MW`，逐项核对仍全表一致
- 新增：02 段显式范围 + 物理波段、旧 `531 / 1701` 零残留、990 kHz 仍落在新段内
- 开机默认段 `app.amRangeLo=525 / amRangeHi=1605`、`band_min/max` 同步、FM / NET 分支不变
- 静态核对 `am_menu.cpp` 数据表含 `{ "AM", 525, 1605, AM_MW }` 且不含 `531,  1701`
- 段名查找 / 索引循环 / 选中后频率保留与段首回退 / **模拟重启仍是 SW9、再切 CB 仍保留** / §8.38 与 §8.40 文档就位

全工程 **17 个编译单元** C++/C 语法预检通过；字库 28 项（零缺字）、FM 112 项、volume 51 项、WiFi 稳定性 73 项、AP 41 项、屏幕侧滚动 74 项、stations 45 项、StreamTitle 42 项回归全通过。屏上 / WEB 预览重建并目检：屏② 标尺 `525 / 1065 / 1605`、信息卡标题、第 ⑦ 屏菜单第 2 行、`§8.40` 说明块正常。

> 沙盒无 ESP32 工具链 / TEF6686 实板 / 真实射频环境，**未替你烧录实测**。烧完按顺序看：① AM 页长按 A → 菜单第 2 行是 `02 AM 525-1605 kHz`；② A 单击确认 → 信息卡标题 `AM / AM 525-1605 · 990 kHz`、标尺 `525 / 1065 / 1605`；③ 旋钮往下到 525 停住、再往下回绕到 1605；④ 断电重启仍停在 02 段且范围是新值；⑤ 其余 16 段、FM 75–108、网络电台、A+B 设置页全部照旧。


### 8.41 音量听感曲线：修「网络电台要开到 30 才有声音」

按实机要求：

> **网络电台要开到30才有声音**

#### 先排除硬件

能开到 30 出声，说明 **HTTP/ICY 解码 → I2S → CS4345 → 功放 → MUTE 全链路是通的**。不是静音极性、不是解码器、不是 I2S 引脚、不是功放坏了。问题在**音量刻度的映射曲线**。

#### 真因：§8.28 把系统统一到了「线性幅度」

§8.28 为修「FM/AM 切到网络偏小」，把 TEF 的目标 dB 定义成网络侧幅度因子的等效值：

```
gain = v                         （屏显刻度 = 等效幅度）
db   = 20log10(gain/100)
TEF  写 db 到 AUDIO_Set_Volume
网络 写 setVolume(gain)，setVolumeSteps(100)
```

两条链路是严格对齐了，但 `20log10(v/100)` 在**低段衰减极快**：

| 屏显刻度 | 1% | 5% | 10% | 20% | 30% | 57% | 100% |
|---|---|---|---|---|---|---|---|
| 等效 dB | `-40` | `-26` | `-20` | `-14` | `-10` | `-5` | `0` |

叠加 CS4345 模拟输出 / 功放增益本就偏小，30 以下几乎听不见，于是「要开到 30 才有声音」。而 ESP32-audioI2S 的 `setVolume()` 是**纯数字衰减、不能放大**，软件上唯一能做的不是「加补偿增益」（会削波），而是**重塑曲线、把低段抬起来**。

#### 修复：屏显刻度 v 与等效幅度 gain 解耦

`config.h` 新增三张 `uint8_t` 查表（0..100，单调不减，零浮点、零 libm）：

```c
gain = VOL_GAIN_LUT[curve][v];
db   = VOL_DB_LUT[gain];              /* §8.28 的 20log10 表，索引改按 gain */
TEF  写 db 到 AUDIO_Set_Volume
网络 写 setVolume(gain)              /* ★不再是 v★ */
```

**两条链路仍由同一个 `gain` 驱动**，所以 `10^(db/20) == gain/100`，声压继续严格一致（≤0.5 dB 舍入误差），**不会退回 §8.28 之前「网络小 24 dB」的老问题**。`setVolumeSteps(100)` 不变。

| 曲线 | 公式 | 5% | 10% | 30% | 57% | 100% |
|---|---|---|---|---|---|---|
| `0` 线性（§8.28 旧行为，可完整回退） | `gain=v` | `-26 dB` | `-20 dB` | `-10 dB` | `-5 dB` | `0 dB` |
| **`1` 听感（★出厂默认★）** | `gain=10√v` | **`-13 dB`** | **`-10 dB`** | **`-5 dB`** | `-2 dB` | `0 dB` |
| `2` 增强（增益偏低的功放） | `gain=100·(v/100)^0.4` | `-10 dB` | `-8 dB` | `-4 dB` | `-2 dB` | `0 dB` |

> **核心效果：默认曲线下 10% 就等于旧的 30% 响度**，5% 也比原来响 13 dB。三条曲线在 `v=100` 都是 `gain=100 → 0 dB = MAX`（**不放大、不削波**），`v=0` 都是 `gain=0 → -60 dB / setVolume(0)` 静音。

#### 运行时可切 + 重启保留

- WEB「音量曲线 / 响度对齐」卡片三按钮，或 `volcurve 0|1|2` / `volget`
- `cfg.volCurve` 写 NVS 键 `volcurve`；**旧固件没有这个键 → `getUChar` 返回默认「听感」，老设备升级后开机自动生效**，不需要清 NVS 或重新配置
- 切换时 `apply_volume()` 立即重写两条链路，不用重启；**NVS 里的音量值 `vol100` 一个字节不动**，切曲线不会改变你记住的刻度
- `volget` 回显 `音量 30% · 曲线 听感 → 等效增益 55/100 · 目标 -5 dB · TEF -5 dB · audioI2S 55/100`
- `/api/status` 新增 `volCurve` / `volCurveName` / `volumeGain`；`netVolumeSteps` 现在语义是**实际写给库的 gain**（不再是屏显刻度），`levelinfo` 行改为「网络 gain X/100」

#### 屏上 UI 一行未改

底栏仍显示 `0–100` / `MAX`、静音徽章、音量条（线性刻度对应旋钮 100 格），**`ui.cpp` / 字库 / `lv_conf.h` 零改动**。屏显是「刻度位置」，实际响度由曲线决定，两者分开是刻意的。`100% = MAX` 在三条曲线下都成立。

#### 没改什么

- §8.28 `voltrim` FM/AM 衰减校准：仍**只降不升**（0..12 dB）、写 NVS、两条链路由同一 gain 驱动
- §8.39 FM 75–108 MHz / 331 点搜台、§8.40 AM 菜单 02 段 525–1605、§8.38 17 段菜单与手势、§8.37 A 键分派、§8.33 FM 预置表与标尺小钉
- StreamTitle 单向左滚、dBμV 下移、WiFi 稳定性、V102 补丁与 init 表、启动栈溢出修复（§8.35）
- 网络电台 CSV / FFat、`SZ_Radio` 免密码、`sziradio-s3.local`、WEB 全部路由
- **`misans_16.c` / `misans_16m.c` / `lv_conf.h` 零改动**：新曲线名「线性/听感/增强」只用于 WEB 页面与串口回显，不走 LVGL 字库；编译体积不变

> 若想完整回退：`volcurve 0` 一条命令即可，`gain=v` 与 §8.28 逐档完全一致（PC 回归里 51 项旧断言在 LINEAR 曲线下全部照旧通过）。

#### 验证

新增 `_check/test_vol_curve.cpp`：**真实编译 `net_audio.cpp`**，用 Audio 桩记录「真正写给 `setVolume()` 的值」，**28 项断言全过**：

- 三张表单调、两端 0/100、dB 恒 ≤0；默认曲线 = 听感
- `v=1..29` 听感曲线 dB 严格高于线性；5% `-26→-13`、10% `-20→-10`、**10% ≥ 旧 30%**
- 三条曲线下 TEF(dB) 与网络(gain/100) 偏差 ≤0.5 dB；voltrim 仍只降不升
- 真实链路：`net_audio_init()` 在 LINEAR 写 30（旧行为）、PERCEPT 下 30% 写 **gain 55**、10% 写 **gain 32**、5% 写 22、100% 写 100、0% 写 0；BOOST 10% 写 40
- 静态接线：`net_audio.cpp` 两处 `volume_gain`、`volcurve` 命令、NVS `volcurve` 读写、WEB 字段

`_check/test_volume.cpp` **51 项断言全过**（旧断言统一走 `VOL_CURVE_LINEAR`，逐档验证完整回退能力）。全工程 **17 个编译单元** C++/C 语法预检通过、字库 28 项零缺字；FM 112 项、AM 菜单 39 项、WiFi 73 项、AP 41 项、滚动 74 项、stations 45 项、StreamTitle 42 项回归全通过。WEB 预览重建并目检：音量曲线卡片三按钮、`volcurv` 行显示「听感 → 等效增益 75/100」、§8.41 说明块正常。

> 沙盒无 ESP32 工具链 / CS4345 实板 / 真实功放，**未替你烧录实测**。烧完按顺序看：① 网络电台开机默认就是「听感」，**开到 5~10 就应有明显声音**，不用再拧到 30；② `volget` 看「等效增益」大于屏显刻度；③ 切到 FM/AM 再切回网络，响度不跳；④ 点 `volcurve 0` 立刻回到旧行为（低段又变轻），再点 `volcurve 1` 恢复；⑤ 断电重启曲线仍是「听感」；⑥ 100% 仍显示 `MAX`。若默认听感仍偏轻，点「增强」或把功放硬件增益调高一档。


### 8.42 网络电台稳定性：断流自动恢复

按实机要求：

> **优化提高网络电台的稳定性**

链路 `HTTP/ICY/HLS → WiFi → ESP32-audioI2S 解码 → I2S-TX → CS4345 → 模拟 → 功放` 的 **WiFi 层**稳定性已在 §8.31 修过（去抖、底层自动重连、25s 看门狗、STA-first 同信道起 AP、TX 保底 13 dBm）。本轮修的是**流本身**：即使 WiFi 一直在线，流照样会断。

#### 旧版为什么「放着放着就没声了」

`net_audio_loop()` 只有一句 `s_audio.loop()`，没有任何恢复逻辑：

| 场景 | 旧版表现 |
|---|---|
| 服务端主动断开 / `evt_eof` / HTTP 超时 | 库停在那里，**屏上「● 播放」不变，实际再无声** |
| `isRunning()` 仍 true 但缓冲与播放时间凝固 | 解码卡死，同样无声，无任何检测 |
| WiFi 掉线 | 库内阻塞式 HTTP 读可能把**整个主循环**（LVGL / WiFi 重连 / WEB）一起拖住 |
| 连不上就一直试 | 没有退避 → **重连风暴**，反而把 WiFi 打得更差 |
| 切台 `stopSong()` 与 `connecttohost()` 同一帧 | 部分库版本残留上一路 HTTP client → 切台偶发无声 |
| 退避期间 `app.netPlaying` 被 1s 镜像成 false | 用户按「停止」被判成「再播一次」，**永远停不下来** |

#### 修复：用户意图 / 库运行态分离 + 非阻塞看门狗

把 `s_wantPlay`（用户想不想听）与 `s_audio.isRunning()`（库实际在不在跑）**彻底分开**：

- `s_wantPlay` 只在 `net_audio_play()` / `net_audio_retry_now()` 置 true、只在 `net_audio_stop()` 置 false；
- `app.netPlaying` 仍由 `app_tick_1s()` 每 1s 镜像「实际是否出声」，两者故意不同；
- `s_audio.loop()` **仍每轮高频调用**（解码不能节流），所有判定放在 **250ms 节流**的 `watchdog()` 里，不增加高频 API 调用；
- 用户主动停止后 `s_wantPlay=false`，看门狗**绝不自动重播**。

状态机 `idle → connecting → playing → backoff → wifi-pause`：

```
play()/retry  → 本帧 stopSong() + pending
下一帧        → s_audio.loop() 消化旧连接 → begin_connect()
                ├ 重申音量曲线 gain、ICY 诊断归零、预滚静音
                └ connecttohost(url)
watchdog 250ms
  ├ running && (fill>0 || bitrate>0)      → playing（重连成功则清零退避）
  ├ 缓冲/播放时间有变化                  → 刷新 lastProgressMs
  ├ connecting 且 8s 无进展              → connect-timeout
  ├ playing 且 !running 超过宽限          → stream-down / eof
  └ playing 但缓冲与时间连续 12s 凝固     → stall
mark_stall()  → stopSong + 指数退避 → 到期 auto-retry
```

**门限全部留得比正常抖动宽**（直播流分片、ICY metaint 间隔、DNS 解析、低速流），避免 HLS 被误判：`NET_PROBE_MS 250` / `NET_CONNECT_TIMEOUT_MS 8000` / `NET_EOF_GRACE_MS 2000` / `NET_STALL_MS 12000` / `NET_PREROLL_MAX_MS 4000`。

#### 指数退避，不做重连风暴

`1.5 → 3 → 6 → 12 → 20s` 封顶（`NET_RETRY_BACKOFF_MS`），成功后 `failStreak` 归零。死流最多每 20s 试一次，不会把 WiFi 打满；串口日志只在**状态切换**时打一行，且 `failStreak > 3` 后按 10 次节流，不会重新引入 §8.7 治好的「咕咚脉冲音」。

#### `evt_eof` 的处理刻意保守

库在 **HLS 分片边界也会发 `evt_eof`**，所以在回调里立刻重连会把正在播的流反复打断。本版：

- `evt_eof` **只累加诊断 + 记时间戳**，绝不直接 `connecttohost()`；
- 若库随后真的停了（`!isRunning()`），看门狗用 **2s 快速路径**（而非 8s）判 `reason=eof` 并重连；
- 若库继续跑（HLS 正常换片），看门狗完全不触发 → 零影响。

`evt_info` 里的失败关键词（fail / error / unable / timeout / refused / closed）同样**只计诊断**，不改状态机：不同库版本文案差异很大，误判最多多一个计数。

#### 切台 / 重连的四个细节

1. **延迟一拍连接**：`request_connect()` 本帧只 `stopSong()` 并置 pending，下一帧 `s_audio.loop()` 消化完旧连接才 `connecttohost()`；
2. **预滚静音**：新连接瞬间 `s_muted || s_prerollMute`，缓冲一起来或码率 >0 即解除，**最长 4s 无条件解除**，绝不永远静音；两者解耦，解除预滚不会误开用户静音；
3. **重申音量曲线**：`begin_connect()` 重新 `setVolume(volume_gain(v, curve))`，防某些库版本 `connecttohost()` 重置内部增益；
4. **空 URL / 非 http(s) 直接判 `bad-url` 进退避**，不喂给库（`connecttohost("")` 会卡在内部状态机里，看门狗也拉不回来）。

`net_audio_play()` 对 `station_count == 0` 与越界下标都安全返回（§8.29 的 0 台保护继续生效）。

#### WiFi 联动

- `app.wifiConnected` 是 §8.31 去抖后的状态（1s 刷新），对 12s 看门狗足够；
- **曾经连上过、现在断了** → 主动 `stopSong()` 让库内阻塞式 HTTP 读立即退出，标记 `wifi-pause`，**保留 `s_wantPlay`**；
- 暂停期间**零连接尝试**（60s 空跑也不重连）；
- WiFi 恢复 → `wifi-resume`：清零退避、**立即续播**，不用用户再按一次播放；
- 从未连上过（开机 / 纯热点无 STA）不特殊处理，按普通退避尝试，不会因状态误判把用户卡死。

#### 屏上 / WEB 可观测

屏上播放行不再只看 `app.netPlaying`，直接由 `NetStabilityDiag::state` 驱动：

| state | 屏上文案 |
|---|---|
| `idle` | `○ 停止 03:24` |
| `connecting` | **`连接中 03:24`** |
| `playing` | `● 播放 03:24` |
| `backoff` | **`重连中 03:24`** |
| `wifi-pause` | **`等待 WiFi 03:24`** |

WEB 新增「网络电台稳定性（§8.42）」卡片，显示状态/最近原因、连续稳定播放、连接与自动重连次数、卡死/eof/库错误、WiFi 暂停恢复、退避与连续失败，另有三个命令：

| 命令 | 作用 |
|---|---|
| `netretry` | 清零退避、延迟一拍**立即重连**当前台 |
| `netrec 0\|1` | 断流自动重连开关，`cfg.netAutoRec` 写 NVS `netrec`，**重启保留** |
| `netdiag` | 串口打印完整诊断（不受 `quietLog` 约束） |

`/api/status` 新增 `netState / netLastReason / netConnects / netAutoRetries / netStalls / netEof / netInfoErrors / netWifiPauses / netWifiResumes / netPlayMs / netFailStreak / netBackoffMs / netWantPlay / netRecovering / netAutoRec`。

> **判读口诀**：`netStalls` 一直涨 = 流服务端不稳或 URL 失效（换台验证）；`netWifiPauses` 一直涨 = WiFi 侧问题（看 §8.31 的 `wifiDrops` / `rssi`）；自动重连一直涨但 `netPlayMs` 不涨 = 再也接不回，检查 URL 与出网；三者都不涨且 `netPlayMs` 增长 = 链路稳定。

#### 默认与兼容

`settings.cpp` 默认 `cfg.netAutoRec = 1`，NVS 键 `netrec`；**旧固件没有这个键 → `getUChar` 返回默认 1，老设备升级后开机自动具备断流恢复**，不需要清 NVS 或重新配置。`app_play_toggle()` 改用 `net_audio_want_play()` 判断，修掉「退避期停不下来」的老问题。

#### 没改什么

- §8.31 WiFi 连接稳定性（去抖 / 底层自动重连 / 25s 看门狗 / STA-first / TX 保底）全部保留，本轮是**流层**补强，两层互不干扰
- §8.41 音量听感曲线、§8.28 双链路响度对齐、§8.27 StreamTitle（含 `evt_info` 事件名与 ICY 解析）、§8.23 预滚无关的 ICY 诊断
- §8.39 FM 75–108 MHz / 331 点搜台、§8.40 AM 02 段 525–1605、§8.38 17 段菜单、§8.37 A 键分派、§8.33 FM 预置表
- 网络电台 CSV / FFat、`SZ_Radio` 免密码、`sziradio-s3.local`、WEB 全部既有路由
- **`misans_16.c` / `misans_16m.c` / `lv_conf.h` 零改动**：新增屏上文案「连接中 / 重连中 / 等待 WiFi」全在 4010 字库覆盖内（已复验零缺字），编译体积不变
- 不新增任何库 API 硬依赖：`connecttohost()` 返回值、`setI2SCommFMT_LSB()`、`m.msg` 都继续用项目已有的 SFINAE 兼容写法，3.x 与旧版都能编译

> 若流仍频繁断：优先看 WEB 卡片的 `netLastReason`。`bad-url` → 改 CSV；`connect-timeout` / `stall` 连续涨 → 换 Shoutcast/Icecast 直链验证（HLS `.m3u8` 在部分库版本本就不稳）；`wifi-down` 连续涨 → 回 §8.31 查信号与 3.3V 瞬态压降。库侧缓冲若仍不够，可在 ESP32-audioI2S 的 `setBufsize(ram, psram)` 调大 PSRAM 缓冲（本工程不硬调，避免不同版本命名差异导致编译失败）。

#### 验证

新增 `_check/test_net_stability.cpp`：**真实编译 `net_audio.cpp`**，用可控时钟 + 可控 Audio 运行态模拟 12 类场景，**58 项断言全过**：

- 开机 idle / 用户停止后空跑 60s 零重连 / toggle 语义
- 延迟一拍连接、预滚静音生效与解除、重申音量 gain、ICY 与计时清理
- 连接超时 8s、退避 `1.5/3/6/12/20s` 封顶、退避期零风暴、恢复后清零
- `running=true` 但缓冲与时间凝固 12s → `stall` + 主动 stopSong
- `evt_eof` 当下不重连、随后 2s 快速恢复、`evt_info` 失败词仅计诊断
- WiFi 掉线暂停 60s 零尝试、恢复立即续播且清零退避
- 空 URL / 0 台 / 越界 / `netretry` / `netrec 0|1`
- StreamTitle 与音量曲线回归、全部源码接线静态核对

其余九套回归、17 个编译单元 C++/C 语法预检、字库 28 项零缺字全通过；WEB 预览重建并目检：稳定性卡片六行诊断、四个按钮、`§8.42` 说明块正常。

> 沙盒无 ESP32 工具链 / CS4345 实板 / 真实流服务器，**未替你烧录实测**。烧完按顺序看：① 播一会儿拔一下路由器网线（或关 AP 再开）→ 屏上出现「等待 WiFi」，恢复后自动续播；② 把当前台 URL 临时改成坏地址 → 屏上「重连中」、串口 `bad-url`、退避逐级拉长；③ `netdiag` 看计数；④ 退避期间按停止应真能停下；⑤ `netrec 0` 后断流不再自动重连，点「立即重连」才恢复；⑥ 断电重启自动重连仍是开。


### 8.43 屏上字体换成 MiSans-Bold-Wide（横向归一，布局零改动）

本轮收到用户提供的 **`MiSans-Bold-Wide.zip`**（内含 `MiSans-Bold-Wide.ttf`）：

| 项 | 值 |
|---|---|
| 文件 | `MiSans-Bold-Wide.ttf`，7 960 836 B（7.59 MiB） |
| 表 / 字形 | 18 张表（含 DSIG 数字签名）/ 29 601 字形 |
| cmap | 29 414 个码点，覆盖简繁中文、日文、希腊/西里尔等 |
| name | `MiSans` / `Bold` / `MiSans Bold` / PostScript `MiSans-Bold` |
| unitsPerEm | 1000 |
| **汉字 advance** | **1180 = 1.18em** → 16px 字号下 **18.88 px** |
| 数字 `0` advance | 798 = 0.798em → 12.77 px（旧 Regular 0.634em = 10.14 px） |
| `M` / `H` / `z` | 1.126 / 0.943 / 0.627 em |

对比系统里已有的 `MiSans-Regular.ttf`（汉字 1.0em、数字 0.634em）与 `MiSans-Bold.ttf`（汉字 1.0em、数字 0.676em）：**这个字体真正的差异是「宽」，不只是「粗」**。

#### 直接替换会撑爆屏上布局

320×240 屏上所有标签宽度都是按 **1em 汉字 = 16px** 排的：曲目/台名/播放行 138px、标尺刻度 52~56px、静音徽章 34px、模式 chip 84px、`fmChipUnitLbl` 36px……原生 1.18em 宽体下：

| 屏上文案 | 容器 | 旧 Regular | 原生 Bold-Wide | 结果 |
|---|---|---|---|---|
| `等待 WiFi 03:24` | 138 | 115.9 | **147.9** | **越界 9.9 px** |
| `02 AM 525-1605` | 172 | 124.8 | 160.6 | 勉强 |
| `128k · AAC · 44k` | 138 | 127.8 | ~151 | **越界** |
| `存台 04/05 中央 音乐之声` | 292 | 187.7 | 226.5 | 尚可 |
| 8 个汉字台名 | 138 | 128.0 | **151.0** | **越界**（138px 只容 7.31 字） |
| `108.0` | 52 | 40.8 | 53.5 | 越界 1.5 px |
| `MHz` | 36 | 33.2 | 43.1 | 越界 7 px |
| `静音` | 34 | 32.0 | 37.8 | 越界 3.8 px |

全量评估：原生宽体 **4010 字形 4bpp 位图 620 563 B**（仍在 1 MB 索引上限内），但会让 **20+ 处固定文案**需要重排标签宽度/坐标，连带牵动音量条、RDS 右段、底栏等相邻对象。用户在此前多轮里反复确认「坐标一字未动」，直接硬上宽体代价过大。

#### 修复：横向归一到 1em，保留 Bold 字形

两个生成脚本新增 `H_SCALE`：渲染出 A8 位图后，把**位图与 advance 一起按 `1/1.18 = 0.847458` 横向缩放**（LANCZOS），`ofs_x` 同步缩放：

```
A8 位图  w → round(w × H_SCALE)
advance  a → round(a × H_SCALE)
汉字 18.88 px → 16.00 px   （与旧 Regular 逐字相同）
数字 12.77 px → 10.82 px   （旧 10.14，Bold 10.82，仍在容差内）
```

**保留的是 Bold 的字形粗细与轮廓**（这正是用户想要的"更醒目"），被压掉的只是会撑爆屏幕的 1.18em 宽体字距。屏上所有坐标、宽度、滚动判据、LVGL 对象一个字节不用改。

| 版本 | 汉字 | 数字 0 | 位图 | `.c` 文本 |
|---|---|---|---|---|
| 旧 `MiSans-Regular` | 16.00 px | 10.14 px | 485 617 B | 2 747 107 B |
| **新 `Bold-Wide` 归一** | **16.00 px** | 10.82 px | **497 281 B（+11 664 B）** | 2808162 B |
| 原生 `Bold-Wide`（未接） | 18.88 px | 12.77 px | 620 563 B | — |

#### 具体改动

| 文件 | 内容 |
|---|---|
| `tools/fonts/MiSans-Bold-Wide.ttf` | **新增**：收录用户字体，工程内可复现生成 |
| `tools/gen_misans_font.py` | 默认 TTF 指向新字体；新增 `H_SCALE`（Wide 自动 0.847458，`MISANS_H_SCALE` 可覆盖）；`render()` 缩放 A8 + advance + ofs_x；头部注释记录字体源与系数 |
| `tools/gen_misans_medium.py` | 同样归一；`resolve_font()` 无显式指定时优先新字体，保证 84px 模式 chip 与主字库**同一字重**；`misans_16m.c` 118 字形 / 9 259 B（+965 B） |
| `tools/check_font.py` | 像素级比对改为**从 `.c` 头部读回字体源 + H_SCALE** 重新渲染，换字体后断言依然严格；新增 6 项 §8.43 宽度契约断言 |
| `tools/gen_font_compare.py` | **新增**：生成 `preview/字体对比_Bold-Wide.png`，三行字体放进 138px 标签框直观对比 |
| `misans_16.c` / `misans_16m.c` | **重新生成** |
| `ui.cpp` | **唯一布局改动**：`netRateLbl` 宽 138 → 150（`128k · AAC · 44k` 归一后 142.1 px，是唯一超出 138 的固定文案；右卡片 x=160 可用到 310，不挪坐标、不压播放行） |
| `README.md` / `修复说明.txt` / `tools/gen_preview.py` / 预览 | §8.43 说明块 |

#### 没变的东西

- **字集**：仍是 `common` = ASCII 0x20–0x7E + GB2312 一级 3755 字 + 常用标点 + 源码扫描字符 = **4010 字形（汉字 3759）**，GB2312 一级零缺字，源码零缺字
- **格式**：4bpp PLAIN、`box_w` 偶数化、20-bit `bitmap_index`（`LV_FONT_FMT_TXT_LARGE=0`）、`line_height=18` / `base_line=4`、`lv_font_t` 名字 `misans_16` / `misans_16m` —— 全部不变，`lv_conf.h` 零改动
- **滚动判据**：`ui_scroll.h` 用 LVGL 实测文本宽度判断"仅超宽才滚"，归一后汉字宽度不变，长台名/长曲目的滚动触发点逐字相同
- **§8.42** 网络流韧性（看门狗 / 指数退避 / WiFi 联动 / `netretry` / `netrec` / `netdiag`）、**§8.41** 音量听感曲线、§8.39 FM 75–108、§8.40 AM 02 段 525–1605、AM 频率菜单（§8.38）17 段、§8.37 A 键分派、§8.33 FM 预置表与标尺小钉、§8.35 启动栈溢出修复、StreamTitle、WiFi 稳定性 —— **全部一字未动**
- 字库之外的编译体积不变；新 TTF 只放在 `tools/fonts/`，**不参与固件编译**

#### 三个可切换档位

```bash
# ① 默认：Bold-Wide 归一（本轮交付）
python3 tools/gen_misans_font.py && python3 tools/gen_misans_medium.py

# ② 回到旧版 MiSans-Regular（自动跳过归一，H_SCALE=1）
MISANS_TTF=/usr/share/fonts/truetype/misans/MiSans-Regular.ttf \
  python3 tools/gen_misans_font.py
MISANS_MEDIUM_TTF=/usr/share/fonts/truetype/misans/MiSans-Medium.ttf \
  python3 tools/gen_misans_medium.py

# ③ 原生 1.18em 宽体（需按下方清单适配标签）
MISANS_H_SCALE=1 python3 tools/gen_misans_font.py
MISANS_H_SCALE=1 python3 tools/gen_misans_medium.py
```

> 重新生成后务必跑 `python3 tools/check_font.py`；脚本已从 `.c` 头部读回字体源与 `H_SCALE`，三档都能正确校验。

#### 若坚持原生宽体：适配清单

| 屏上对象 | 现宽 | 建议 | 相邻约束 |
|---|---|---|---|
| `netRateLbl` | 138 → 150（本轮已做） | 原生需 ≥ 154 | 右卡片 x=160 最多到 310 |
| `netTimeLbl` | 138 | ≥ 150 | 同右卡片，`等待 WiFi 03:24` = 147.9 |
| `netIpLbl` | 138 | ≥ 150 | `IP 192.168.4.1` ≈ 135（原生） |
| `netPlayingLbl` / `netTitleLbl` | 138 | 保持 + 靠滚动 | 8 汉字变 151px，必须滚 |
| `netRowLbl` | 134 | 启用滚动或缩字号 | 节目列表 6 行 |
| `rdsPsLbl` | 132 | 启用滚动 | 8 汉字 151px |
| `scaleLbl[2]` | 52 | ≥ 56 | 右端 252+56=308 < 320 |
| `fmChipUnitLbl` | 36 | ≥ 44 | 与 `rdsPsLbl` x=166 冲突，需一并右移 |
| `muteLbl` | 34 | ≥ 40 | 与 `volLbl` x=242 冲突，需重排底栏 |
| `hintLbl` | 192 | ≥ 210 | 与 `muteLbl` x=203 冲突 |
| `amMenuRowRng` | 172 | ≥ 174 | 菜单浮层宽 288 |
| `chipLbl` | 84 | ≥ 80（原生 73~76，实际够） | — |

> 这张表就是本轮选择「归一」而非「硬上宽体」的原因：牵一发动全身，且用户此前明确要求坐标不动。

#### 验证

- `python3 tools/check_font.py`：**全部 35 项通过**（新增 6 项 §8.43 断言：字体源、归一系数、`中` advance = 256/16 px、3759 汉字全为 16px、ASCII 最宽 18.06px、位图仅 +11.4 KB；像素级比对按新字体 + H_SCALE 重渲染后仍逐像素一致）
- 全工程 **17 个编译单元** C++/C 语法预检通过
- 十套 PC 功能回归全通过：FM 112、AM 菜单 39、音量 51、音量曲线 28、**网络流韧性 58**、滚动 74、WiFi 73、AP 41、stations 45、StreamTitle 42
- `preview/字体对比_Bold-Wide.png` 目检：第 2 组（归一）明显更粗，三行文案 `91.9 / 100.7 / 125.4 px` 全在 138px 框内；第 3 组（原生）`等待 WiFi 03:24 = 147.9 px` 明确越界
- 屏上 / WEB 预览重建并目检，§8.43 说明块正常

> 沙盒无 ESP32 工具链与实屏，**未替你烧录实测**。烧完看三点：① 屏上所有中文明显变粗，但没有一个字被裁、没有哪行错位；② 模式 chip「FM 调频 / AM 调幅 / 网络电台」与正文同字重；③ 长台名与长曲目的滚动触发位置和换字体前一致。若想看原生宽体效果，按上面 ③ 生成后先改适配清单再编译。


### 8.44 频率大字也用 MiSans-Bold-Wide（48px 专用字库）

按实机要求：

> **屏幕侧频率字体也使用 MiSans-Bold-Wide**

§8.43 把整屏 `misans_16` / `misans_16m` 换成了 Bold-Wide，但**频率大字还是 LVGL 内置 Montserrat**——屏上最醒目的那行数字反而跟正文不是一套字体：

| 标签 | 旧字体 | 容器 |
|---|---|---|
| `freqLbl` `101.10` / `27000` | `&lv_font_montserrat_48` | `(10, 0, 182, 52)` |
| `freqUnitLbl` `MHz` / `kHz` | `&lv_font_montserrat_16` | `(136, 52, 56, 18)` |
| `freqSubLbl` `调谐频率` | `&misans_16` | 已是 §8.43 的 Bold-Wide |
| `fmChipFreqLbl` / 标尺刻度 / AM 菜单范围 | `&misans_16` | 已是 §8.43 的 Bold-Wide |

#### 为什么不能直接用原生 1.18em 宽体

48px 下实测 Bold-Wide 原生宽度（`0` = 38.30px、`1` = 28.56px、`.` = 16.98px）：

| 频率文案 | 原生 1.18em | 归一 1em | 182px 容器 |
|---|---|---|---|
| `101.10` | 179.3 px | 151.9 px | 原生勉强 / 归一 OK |
| **`108.00`** | **198.9 px** | **168.5 px** | **原生越界 16.9 px** |
| **`27000`** | **183.4 px** | **155.5 px** | **原生越界 1.4 px** |
| `26000` | 187.9 px | 159.2 px | 原生越界 |
| `75.00` | 162.8 px | 138.0 px | OK |
| `144` | 102.3 px | 86.7 px | OK |

FM 上限 108.00、AM CB 段上限 27000 都会裁字。所以**沿用 §8.43 同一策略**：A8 位图与 advance 一起按 `H_SCALE = 1/1.18 = 0.847458` 横向归一，保留 Bold 字形粗细、宽度回到 1em。这样大字与正文**同字重、同宽度体系**，不会出现「大字比正文宽 18%」的不协调。

#### 新增 `misans_freq48.c`

| 项 | 值 |
|---|---|
| 生成脚本 | `tools/gen_misans_freq.py`（独立脚本，不碰已验证的主字库脚本） |
| 字体源 | `tools/fonts/MiSans-Bold-Wide.ttf`（与 §8.43 同一个 TTF） |
| 字号 / 归一 | 48px / `H_SCALE = 0.847458` |
| 字集 | ASCII 0x20–0x7E 全集（95 字形，改格式串 / 加单位 / 加占位符零缺字） |
| 格式 | 4bpp PLAIN、`box_w` 偶数化、20-bit `bitmap_index`、`LARGE=0` |
| 位图 | **51 046 B（49.8 KB）** |
| `line_height` / `base_line` | **52 / 8**（贴合 `freqLbl` 容器 182×52） |
| `lv_font_t` 名 | `misans_freq48` |

**垂直落位**沿用主字库的 `ofs_y = ASCENT - y1`。LVGL 8.4 的 `gpos.y = (line_height - base_line) - box_h - ofs_y`，代入 48px metrics（ascent 51、数字 y0≈13、box_h≈40）得**字形顶 y=6、底 y=46**，容器内上下各留 6px；小数点落在 y=36..45，位置正确。

自检图 `preview/字体对比_频率大字.png` 按 LVGL 解压规则逐像素还原了 `101.10 / 108.00 / 27000 / 75.00` 四行，全部完整落在 182×52 框内，右侧标注实测宽度 `152 / 168 / 155 / 138 px`。

#### 具体改动

| 文件 | 内容 |
|---|---|
| `tools/gen_misans_freq.py` | **新增**：48px 频率字库生成器（含自检预览图） |
| `misans_freq48.c` | **新增**：95 字形 / 49.8 KB，放 sketch 根目录，Arduino IDE 自动编译 `.c` |
| `ui.cpp` | `LV_FONT_DECLARE(misans_freq48)`；`freqLbl` → `&misans_freq48`；`freqUnitLbl` → `&misans_16`；**四个标签的坐标、宽度、颜色、差异更新全不动** |
| `lv_conf.h` | **关掉 `MONTSERRAT_16 / 20 / 32 / 48`**（全工程再无引用），只保留 `14`（`LV_FONT_DEFAULT` 与 `display.cpp` 颜色测试页仍用）。新增字库 49.8 KB 由关掉的内置字体抵消，对 §8.24 那条 108% 报错只会更有利 |
| `tools/check_font.py` | 新增 15 项 §8.44 断言（结构、ASCII 覆盖、段长、字体源、`H_SCALE` 与主字库一致、`line_height/base_line`、最长频率文案 ≤182px、垂直落位、48px 像素级比对、源码接线静态核对） |
| `_check/check.sh` | C 语法预检加入 `misans_freq48.c` |
| `tools/gen_preview.py` / 预览 | 屏① 频率大字 CSS 近似 + §8.44 说明块（离线 HTML 无法内嵌 7.96MB TTF） |

#### 没动什么

- **坐标**：`(0,0,196,72)` 卡片、`freqLbl (10,0,182,52)`、`freqUnitLbl (136,52,56,18)`、`freqSubLbl (10,52,124,18)`、`sigLbl`、信号条、标尺 3 刻度与 7 tick、游标、存台小钉 —— 全部一字未改
- **颜色与刷新**：`C_FM` / `C_DIM`、`set_text()` 差异更新、搜台进度、AM 17 段菜单联动
- **其余字库**：`misans_16.c` / `misans_16m.c` 本轮零改动（§8.43 已生成）
- **功能**：§8.42 网络流韧性、§8.41 音量听感曲线、§8.39 FM 75–108 / 331 点搜台、§8.40 AM 02 段 525–1605、§8.38 17 段菜单、§8.37 A 键分派、§8.33 FM 预置表、§8.35 启动栈溢出修复、StreamTitle、WiFi 稳定性 —— 全部一字未动
- `LV_FONT_FMT_TXT_LARGE=0`、`LV_FONT_DEFAULT` 不变

#### 三档切换

```bash
# ① 默认：Bold-Wide 48px 归一（本轮交付）
python3 tools/gen_misans_freq.py

# ② 原生 1.18em 宽体（108.00 会裁，需把 freqLbl 扩到 ≥200px 或字号降到 44px）
MISANS_H_SCALE=1 python3 tools/gen_misans_freq.py

# ③ 换回旧 Montserrat（不推荐，仅回退用）
#    ui.cpp 两处字体改回 &lv_font_montserrat_48 / _16，
#    lv_conf.h 把 16/48 改回 1，并删掉/不编译 misans_freq48.c
```

> 重新生成后跑 `python3 tools/check_font.py`：校验脚本会从 `.c` 头部读回字体源与 `H_SCALE`，`MISANS_H_SCALE=1` 时「最长频率文案 ≤182px」断言会如实失败，提示你要扩容器——不会静默放过。

#### 验证

- `python3 tools/check_font.py`：**全部 50 项通过**（§8.43 的 35 项 + §8.44 新增 15 项）。其中「最长频率文案 `108.00` = 168.5px ≤ 182px」「抽样字形垂直完整落在 0..52 容器」「48px 4bpp 解压与原始渲染一致（抽样 11 字形，最大误差 15/255）」三条是关键契约
- 全工程 **18 个编译单元** C++/C 语法预检通过（新增 `misans_freq48.c`）
- 十套 PC 功能回归全通过：FM 112、AM 菜单 39、音量 51、音量曲线 28、网络流韧性 58、滚动 74、WiFi 73、AP 41、stations 45、StreamTitle 42
- `preview/字体对比_频率大字.png` 目检四行频率完整、垂直居中；屏上 / WEB 预览重建并目检，§8.44 说明块正常

> 沙盒无 ESP32 工具链与实屏，**未替你烧录实测**。烧完看四点：① `101.10` 与正文同款粗体、不再是无衬线 Montserrat；② 调到 `108.00` 与 AM `27000` 不裁字、不压 `MHz` 单位；③ `MHz` / `kHz` 也变粗；④ 编译输出 `Sketch uses ...` 应不超过 §8.43 那版。若 `108.00` 仍裁，先确认 `misans_freq48.c` 已在 sketch 根目录被 Arduino IDE 编译。


### 8.45 三模式都没声音：全链路自检 + 一键恢复

> **★§8.47 结案提示★**：本节下面的「② 极性被重置 / 用 `ampmute low`、`ampmute high` 试哪档有声再点 `muteinv`」是**尚未拿到实机结论时**的排查路径。后续实机确认 **GPIO45 = LOW 工作 / HIGH 静音**，旧版极性宏猜反了才是硬件侧根因；宏已按硬件事实改写、开机自检会直接比较工作电平、`audiofix` 会归位极性。新机不必再试极性，只有换板才用 `muteinv`。本节其余内容（开机 `[AUD]`、`audiofix`、`/api/audio`）仍然有效。

按实机反馈：

> **FM/AM/网络电台 都没有声音**

**先给判断**：三个模式同时无声，问题一定不在某个解码器或 TEF 补丁，而在三条链路**共用**的那一节。逐条审计了 `app_set_mute()` / `apply_volume()` / `settings_load()` / `net_audio_init()` / `settings_apply()` / `app_set_mode()` / `setup()` 顺序后，**代码里没有必然让三模式全静音的死 bug**——预滚静音有「缓冲填满 / 4s 超时」双兜底，切模式会重新调用 `app_set_mute(app.muted)` 并重算 TEF 软静音，音量 LUT 三档都单调、57% 对应 gain 57。

真正的问题是**这四个运行时状态全是黑盒**：`cfg.quietLog` 默认开，开机连一行音频状态都不打印，`AUDIO_Set_Volume` / `AUDIO_Set_Mute` 的串口行也被吞掉，于是「静音 / 音量 0 / MUTE 极性 / 启动未完成」完全无法区分。

#### 四个共同根因（按现场概率）

| # | 根因 | 为什么三模式全哑 | 怎么一眼确认 |
|---|---|---|---|
| ① | `cfg.muted = true`（NVS 里存了静音，或误按 B 短按） | `app_set_mute()` 同时拉 GPIO45 + `AUDIO_Set_Mute(1)` + `setMute(true)` | 屏上橙色「静音」徽章；`[AUD] 静音=★开★` |
| ② | ~~`cfg.muteInvert` 被重置~~ → **§8.47 已结案** | 旧版极性宏猜反，开机把 GPIO45 钉在 HIGH = 静音 | `[AUD] GPIO45=` 与期望 `LOW(0)` 比对，现在自检直接报错 |
| ③ | `cfg.volume = 0` | `gain=0` → TEF `-60 dB` 且 `setVolume(0)`，两条链路全静音 | `[AUD] 音量=0/100 gain=0` |
| ④ | **启动仍在反复重启** | §8.35 的 `Guru Meditation` 没确认修好，根本没跑到播放 | 串口有没有 4 条 `[BOOT]` + `[AUD]`；栈余量 |

另两个只影响单模式，自检也要能看出来：⑤ TEF 未 Active / 软静音卡住 → 只有 FM/AM 无声；⑥ 解码器输出静音 / 0 台 → 只有网络电台无声。

> **② 已由 §8.47 结案**：实机给出「GPIO45 = LOW」，即**低电平工作 / 高电平静音**。旧版按「常见功放低电平静音」猜的 `AMP_MUTE_ACTIVE=LOW / RELEASE=HIGH` 正好相反，`setup()` 开机就把脚钉在静音电平。`muteinv` 点一下有声，正是因为它把工作电平翻成了 LOW。现在宏直接写硬件事实，并由 `cfgv2` 一次性迁移把旧 `muteinv=true` 归位，不需要人工试。

#### 改了什么

**① 开机强制自检（不受 `quietLog` 约束，只打印一次，不产生周期噪声）**

`setup()` 末尾 `app_set_mute()` 之后调 `app_audio_boot_check(BOOT_STACK_FREE())`，串口出三行：

```
[AUD] 开机自检 · 栈余量 5432B · 模式 FM 调频 · 判定：软件侧正常（GPIO45=LOW 工作；若仍无声查功放供电）
[AUD]   静音=关 音量=10/100 曲线=1→gain 32 (TEF -10 dB / I2S 32) · MUTE极性=默认 GPIO45=0
[AUD]   TEF present=1 initOk=1 active=1 softMute=0 · NET wantPlay=0 userMute=0 preroll=0 outMute=0 台数=48
[AUD]   ★静音已开启：GPIO45 + TEF + 解码器三重静音，三个模式必然全无声 → audiofix / mute 0；★
```

**这三行没打印出来 = 还在反复重启**，直接回到 §8.35 看栈与 `[BOOT]`。

**② `audiofix` 一键恢复**（WEB 按钮 / 串口命令），按计划一次排空软件侧所有可能：

1. `net_audio_force_unmute()` —— 清 `s_muted` + **卡住的 `s_prerollMute`**，把 `setMute(false)` 真正写给库，并重申音量（部分库版本 `setMute` 会重置内部增益）
2. `app_set_mute(false)` —— 统一解除 GPIO45 / TEF 软静音 / `audioI2S setMute`，并 `apply_volume()` 重申两条链路
3. `volume==0` → 回 `VOLUME_DEFAULT(10)`（§8.47）
4. 网络模式保持 TEF 软静音（防功放前串音），FM/AM 解除
5. FM/AM 重新 `tef_tune()`；网络 `net_audio_play()` 重新发起连接
6. `settings_save()` 写 NVS，重启不会再回到静音 / 音量 0
7. 打印「修复前 / 修复后」两份快照 + 判读

**③ `ampmute low|high|release`** —— 把 GPIO45 直接钉到指定电平（不改 NVS）。§8.47 后 `low` = 工作（默认）、`high` = 静音（调试用），保留给换板或量电平；`release` 恢复自动。手动电平会在下次切模式 / 静音时被 `app_amp_mute_pin()` 覆盖，属预期行为。

**④ `audiodiag`** —— 随时回读全链路到串口 + `g_last_cmd_report`（WEB 显示），不受 `quietLog` 约束。

**⑤ WEB `/api/audio` + 置顶卡片** —— 控制台最上方新增「★ FM / AM / 网络电台 都没声音？先点这里」，状态行每秒显示判定与 GPIO45 实际电平；按钮 `audiofix` / `读取全链路` / `ampmute low` / `ampmute high` / `defreset` / `mute 0` / `vol 10` / `audiodiag`。`/api/status` 同步新增 `audioVerdict / audioGpio45 / audioMuteInvert / audioTefActive / audioTefSoftMute / audioNetOutputMute / audioGain` 七个字段。

#### 具体文件

| 文件 | 内容 |
|---|---|
| `audio_diag.h` | **新增**：`AudioSnapshot` / `AudioFixPlan` / `audio_plan_fix()` / `audio_boot_verdict()`，header-only 纯函数，无 Arduino 依赖，PC 可真实编译回归 |
| `app_state.h/.cpp` | `app_audio_snapshot()` / `app_audio_boot_check()` / `app_audio_fix()`；`app_cmd` 新增 `audiodiag` / `audiofix` / `ampmute` |
| `TriRadio-S3.ino` | `setup()` 末尾调开机自检 |
| `net_audio.h/.cpp` | `net_audio_force_unmute()` / `net_audio_mute_state()` |
| `tef6686.h/.cpp` | `tef_soft_muted()` / `tef_active()` 只读 getter |
| `web.cpp` | `/api/audio` 路由 + `/api/status` 七个字段 + 就绪日志 |
| `web_page.h` | 置顶诊断卡片、`audioDiag()`、`status()` 每秒刷新 |
| `tools/gen_preview.py` / 预览 / README / 修复说明 | §8.45 说明块与离线卡片 |

#### 没动什么

- **音量 / 静音既有逻辑**：`VOL_GAIN_LUT` 三档、`volume_to_tef_db()`、`app_set_mute()`、`apply_volume()`、`cfg` 迁移与 NVS 键名 —— 一字未改，`audiofix` 只是调用它们
- **§8.42 网络流韧性**：预滚静音的缓冲/4s 双兜底、指数退避、WiFi 联动全部保留；`net_audio_force_unmute()` 只是新增一条外部强制入口
- **§8.44 频率大字 / §8.43 Bold-Wide 字库 / §8.41 音量曲线 / §8.35 启动栈溢出修复 / §8.38 AM 17 段菜单 / §8.39 FM 75–108 / §8.40 AM 525–1605** —— 全部一字未动
- 屏上 UI、字库、`lv_conf.h` 零改动；新日志只在开机打一次，`quietLog` 仍默认开，不会把之前治好的「咕咚脉冲音」带回来

#### 验证

- 新增 `_check/test_audio_diag.cpp`：**真实编译 `audio_diag.h` 纯函数，50 项断言全过**，覆盖正常快照、四个共同根因、两个单模式根因、网络模式 TEF 软静音不误报、异常叠加警告不互相覆盖、判读优先级、源码接线静态核对
- 全工程 **18 个编译单元**语法预检通过；原有十套 PC 功能回归全通过（FM 112 / AM 菜单 39 / 音量 51 / 音量曲线 28 / 网络流韧性 58 / 滚动 74 / WiFi 73 / AP 41 / stations 45 / StreamTitle 42）
- `check_font.py` 50 项全过；WEB / 屏上预览重建目检

> 沙盒无 ESP32 工具链与实板，**未替你烧录实测**。

#### 烧录后按顺序做

1. **看串口有没有 `[AUD]` 三行** —— 没有 → 还在反复重启，回 §8.35；有 → 记下 `判定` 那句
2. 无论判定是什么，**先点一次 `audiofix`**（WEB 置顶卡片 / 串口），听三个模式
3. 仍无声 → 点 `defreset` 把四项出厂默认（含极性归位）再应用一次；只有换了不同接法的板子才需要 `muteinv`
4. 两档都无声 → 查功放供电 / 3.3 V 瞬态压降 / 功放前混音与使能脚；FM/AM 单独无声看下方 V102 诊断卡（`tefdiag`），网络单独无声看「网络电台稳定性」卡
5. 把 `[AUD]` 三行贴回来，我按 `muted / volume / gain / GPIO45 / tefActive / netOutputMuted` 直接给最后一步


### 8.46 状态栏 WiFi / 电量用 LVGL 默认图标 + 电池采样

按实机要求：

> 屏幕侧 WIFI 使用 lvgl 默认图标，状态栏竖条电量 lvgl 默认图标。

并给出电池侧口径（原文保留在 `config.h`）：

```cpp
/* 扩展：电池采样（ADC1_CH2，需外部分压）与模拟音源切换（TEF6686 模拟输出 / CS4345）
 * 这两脚原图未标注，占用空闲 GPIO，可按实际硬件改。 */
#define PIN_BAT_ADC       3
#define PIN_AUDIO_SRC_SEL 13      /* 0=TEF6686 模拟音频, 1=CS4345 后级 */
/* 电池参数出厂默认值；运行时实际值存于 g_state.batDiv / batCal，
 * 可由 WEB 后台或串口现场修改并写入 NVS，无需重新编译固件。 */
#define BAT_DIV_RATIO     2.0f
#define BAT_ADC_CAL       1.00f
```

#### 旧状态栏

| 元素 | 旧版 | 新版 |
|---|---|---|
| `(224,4,88,16)` 一格 | `misans_16` 文字 `"WiFi -52"` | 拆两格：WiFi 图标 `(202,4,54,16)` + 电量 `(256,4,56,16)` |
| WiFi | 纯文字 | **`LV_SYMBOL_WIFI`**（U+F1EB，LVGL 内置 FontAwesome 图标）+ RSSI 数字 |
| 电量 | 无 | **`LV_SYMBOL_BATTERY_EMPTY/1/2/3/FULL`**（U+F240~F244，竖条格数五档）+ 百分比 |
| 字体 | 全 `misans_16` | 仍全 `misans_16`，**挂 fallback 后图标自动走 LVGL 默认字体** |

**关键技术点**：`LV_SYMBOL_*` 的码点在 U+F2xx 私有区，`MiSans-Bold-Wide.ttf` 里根本没有这些字形。若直接把字符串写给 `misans_16`，只会得到空白或缺字占位符。本轮给 `misans_16.c` 的 `lv_font_t.fallback` 挂上 `LV_FONT_DEFAULT`（即 `&lv_font_montserrat_14`，LVGL 内置字体自带 FontAwesome 符号段）：

```c
LV_FONT_DECLARE(lv_font_montserrat_14);
const lv_font_t misans_16 = {
    ...
    &font_dsc,
    &lv_font_montserrat_14 /* fallback ★§8.46 LVGL 默认图标★ */
};
```

LVGL 的 `lv_font_get_glyph_dsc()` 在本字库查不到码点时自动遍历 fallback 链 → **图标来自 LVGL 默认字体，汉字与数字仍全部走 §8.43 的 Bold-Wide**，整屏字重体系零回退。`tools/gen_misans_font.py` 同步输出该字段，重新生成不会丢；**4010 个字形与 485.6 KB 位图一个字节都没动**，只是链接字段变了。

#### 电量数据源

`battery.h`（纯逻辑，PC 可真实编译回归）+ `battery.cpp`（硬件侧）：

```
raw(0..4095, 8 次平均) → Vadc = raw/4095 × 3.3V
                       → Vbat = Vadc × batDiv × batCal
Vbat ∉ [0.20, 5.00] V  → 未接 / 浮空 / 分压接错 → 空电池 + "--"
否则 3.30V=0% / 4.20V=100% 线性钳位
pct → 五档竖条图标： 0-19 空 / 20-44 ¼ / 45-69 ½ / 70-89 ¾ / 90-100 满
```

每 1s 在 `app_tick_1s()` 里采一次，写 `app.batRaw / batVolt / batPct / batValid`；屏上 `ui_update()` 与 `/api/status` 读同一份镜像。低电量（<20%）变橙只在颜色变化时写 style，不破坏 §8.30 的「差异更新防闪烁」。

**参数落位**：用户给的 `g_state.batDiv / batCal` 在本工程等价于 `cfg.batDiv / cfg.batCal`（`Settings` 结构 + NVS 键 `batdiv` / `batcal`，`getFloat`/`putFloat`）。旧设备无这两键 → 自动用出厂 2.0 / 1.00，无需迁移；越界值在 `settings_load()` 里钳回合法区间。WEB 与串口命令 `batdiv` / `batcal` / `batget` 现场修改、立即（下个 1s 采样）生效、写 NVS，**不用重新编译固件**。

`PIN_AUDIO_SRC_SEL`(GPIO13) 按原文保留宏与注释，**本轮不驱动**：现有 `app_set_mute()` 已用 TEF 软静音做两条模拟源互斥，再加一个 GPIO 只会引入两套状态源。两脚都按注释所说「原图未标注，占用空闲 GPIO，可按实际硬件改」，ADC 未接分压时不会误报 0% 或 100%。

#### 具体文件

| 文件 | 内容 |
|---|---|
| `config.h` | 用户原文 4 宏 + 电池换算常量；`Settings` 加 `batDiv / batCal` |
| `battery.h` / `battery.cpp` | **新增**：纯逻辑（钳位 / 电压 / 百分比 / 五档）+ ADC 8 次平均 |
| `app_state.h/.cpp` | `AppState` 加 4 字段；`app_tick_1s()` 采样；`batdiv / batcal / batget` 三命令 |
| `TriRadio-S3.ino` | `setup()` 调 `battery_init()`（GPIO3 INPUT） |
| `ui.cpp` | 状态栏拆两格 + `LV_SYMBOL_*` + 五档映射 + 低电量颜色差异更新 |
| `misans_16.c` / `tools/gen_misans_font.py` | **只加 fallback 与字体声明**，字形/位图零改动 |
| `settings.cpp` | 默认值 / getFloat / putFloat / 越界钳位 |
| `web.cpp` / `web_page.h` | `/api/status` 加 `batPct / batVolt / batRaw / batValid / batLevel / batDiv / batCal / batGpio`；状态卡电池行、调参卡片、命令速查 |
| `tools/gen_preview.py` / 预览 / 本文件 / 修复说明 | §8.46 说明块与离线 mock |

#### 没动什么

- **字库位图**：`misans_16.c` 4010 字形 / 485.6 KB、`misans_16m.c`、`misans_freq48.c` 全部零改动，只有 `misans_16` 多一个 fallback 指针
- **§8.43 整屏 Bold-Wide / §8.44 频率大字 / §8.42 网络流韧性 / §8.41 音量曲线 / §8.45 三模式全静音自检 / §8.35 启动栈溢出修复 / §8.38 AM 17 段菜单 / §8.39 FM 75–108 / §8.40 AM 525–1605** —— 全部一字未动
- 音量 / 静音 / TEF / I2S / WiFi 链路零改动；`lv_conf.h` 零改动；状态栏左侧 chip 与中间时钟坐标不变

#### 验证

- 新增 `_check/test_battery.cpp`：**真实链接 `battery.cpp` + 可注入 ADC 桩，49 项断言全过**，覆盖宏口径、参数钳位、电压换算、有效性兜底、百分比单调与钳位、五档阈值边界、`LV_SYMBOL_*` 码点字节、8 次平均采样、`batdiv` 现场生效、源码接线静态核对
- `check_font.py` **54 项全过**（新增 4 项：fallback 指向默认字体、`LV_SYMBOL_*` 接线、位图零改动、生成器同步）
- 全工程 19 个编译单元语法预检通过；原有 11 套 PC 功能回归全通过
- WEB / 屏上预览重建目检

> 沙盒无 ESP32 工具链、无外部分压电路与实屏，**未替你烧录实测**。GPIO3 若未按图接分压，屏上会正确地显示空电池 + `--`；接好后在 WEB 用 `batcal` 对照万用表微调即可，不必重编译。


### 8.47 四项出厂默认（实机指定）+ GPIO45 极性归位

实机给出四个值：

> **GPIO45 = LOW，设置默认 A键 反向，B键 反向，亮度 25%，默认音量 10%。**

#### ① GPIO45 = LOW：这条不只是改个默认值，是 §8.45 那个悬案的结案

上一轮排查「FM/AM/网络电台都没声音」时，我列了四个共同根因，其中 ② 写的是「`cfg.muteInvert` 被重置 → GPIO45 一直输出静音电平」，并建议用 `ampmute low` / `ampmute high` 各听 2 秒再点 `muteinv`。你这次直接给了结论：**LOW 那档有声**。

于是硬件事实清楚了：

| | 旧版（按「常见功放」猜） | ★实机★ |
|---|---|---|
| 工作（未静音） | `AMP_MUTE_RELEASE = HIGH` | **`LOW`** |
| 静音 | `AMP_MUTE_ACTIVE = LOW` | **`HIGH`** |

旧版把宏猜反了，`setup()` 里 `app_amp_mute_pin(false)` 开机就把 GPIO45 钉在 **HIGH = 静音**，三条链路在功放前被统一掐断——**这才是三模式同时没声音的硬件侧根因**。`muteinv` 之所以点一下就有声，正是因为它把工作电平翻成了 LOW，而不是什么玄学。

本轮把宏直接写成硬件事实，不再靠反转标志绕：

```c
#define AMP_MUTE_ACTIVE   HIGH   /* 高电平静音 */
#define AMP_MUTE_RELEASE  LOW    /* 低电平工作 = 实机 GPIO45 = LOW */
#define AMP_WORK_LEVEL    LOW    /* 开机自检判读用 */
#define DEF_MUTE_INVERT   0      /* 默认不再反转 */
```

`app_amp_mute_pin(false)` 开机即输出 LOW；`muteinv` 保留给「换了不同接法的板子」，不再需要新机点。

**开机自检现在能直接点破这件事**：`audio_diag.h` 新增比较 `digitalRead(PIN_AMP_MUTE)` 与 `AMP_WORK_LEVEL`，未静音时不等就报：

```
[AUD] 开机自检 · 判定：GPIO45 工作电平错误 → 三模式全无声
[AUD]   ★GPIO45 工作电平错误：未静音时应为 LOW(0)，实测 1 → 三模式全无声，
        audiofix 会把极性归位到「高电平静音 / 低电平工作」；★
```

`audiofix` 的执行顺序也跟着改了：**先**把 `cfg.muteInvert` 归位，**再**调 `app_set_mute(false)`。反过来会按错误极性又把 GPIO45 写成 HIGH，修完仍然没声。

#### ② A/B 反向、亮度 25%、音量 10%

| 项 | 旧默认 | ★新默认★ | 生效处 |
|---|---|---|---|
| `encAReverse` / `encBReverse` | `false` | **`true`** | `settings_apply()` → `encoders_set_reverse()` |
| `brightness` | `85` | **`25`** | `settings_apply()` → `display_set_brightness()` |
| `volume` (`VOLUME_DEFAULT`) | `57` | **`10`** | `settings_apply()` → 两条链路；`audiofix` 音量 0 的恢复目标也跟着变 10 |

音量 10% 在 §8.41 听感曲线下 `gain=32 / −10 dB`，**不会**低段无声（线性曲线下 10% 才是 −20 dB）。旧版 12/21 档迁移仍按 `old*100/21` 算，与新默认值无关；`test_volume.cpp` 里「旧版 100% = +24 dB」那段历史对照改用常数 57，不依赖 `VOLUME_DEFAULT`。

#### ③ 为什么必须做 NVS 一次性迁移

只改 `settings_factory_defaults()` **没用**：老设备 NVS 里已经有 `br / enca / encb / vol100 / muteinv`，`getXxx(key, 默认值)` 会直接返回旧值把新默认盖掉。

尤其危险的是 **`muteinv`**：上一轮为了「让 GPIO45 输出 LOW 才有声」，很多设备把它翻成了 `true`。本版宏已经改成硬件真实，若保留旧 `true`，工作态反而变回 **HIGH** —— 升级完又没声，而且看起来像「改了默认值却没生效」。

所以 `settings_load()` 里加了一次性迁移键 **`cfgv2`**：

- 首次运行本版（无 `cfgv2`）→ 强制把四项写回用户指定值，并把 `br / enca / encb / vol100 / vol / muteinv` 一次性落盘，串口打印 `[SET] §8.47 出厂默认已写入 NVS：…`
- 之后 `cfgv2` 存在 → **完全尊重**你后续用命令改的任何值，绝不反复覆盖
- 换板或想重来 → WEB / 串口 `defreset`，立即应用到硬件（GPIO45 / 编码器 / 背光 / 音量）并写 NVS；`defget` 回显「出厂默认 vs 当前生效值」

#### ④ WEB 文案同步修订

上一轮「三模式都没声音」卡片里那句「**99% 是 GPIO45 MUTE 极性，用 ampmute low/high 各听 2 秒，哪档有声点 muteinv**」已经过时，改成：

- 卡片头部明确「**实机已确认 LOW 工作 / HIGH 静音，宏已按硬件事实改写，首次升级由 cfgv2 自动归位**」
- 两个 `ampmute` 按钮改标注为「LOW（工作·默认）」/「HIGH（静音·调试）」
- `muteinv` 按钮降级为「换板才点：翻转极性」
- 新增「出厂默认」卡片：`defreset` / `defget`
- 音量快捷按钮、输入框默认、亮度输入框、状态卡占位全部改成 `10` / `25`
- `/api/status` 新增 `defBrightness / defVolume / defEncReverse / encAReverse / encBReverse / workLevel`，`/api/audio` 的 `fix` 增加 `fixGpio45 / workLevel`

#### 具体文件

| 文件 | 内容 |
|---|---|
| `config.h` | `AMP_MUTE_ACTIVE/RELEASE/WORK_LEVEL` 按硬件事实；`VOLUME_DEFAULT=10`；集中定义 `DEF_BRIGHTNESS=25 / DEF_ENC_REVERSE=1 / DEF_MUTE_INVERT=0 / CFG_DEFAULT_VER=2` |
| `settings.cpp` | 四项出厂默认 + `cfgv2` 一次性迁移（含旧 `muteinv` 归位）；越界回退用 `DEF_BRIGHTNESS` |
| `audio_diag.h` | `AudioFixPlan.fixGpio45`；工作电平判读 + 警告 + verdict；正常提示改为查供电 |
| `app_state.cpp` | `audiofix` 先归位极性再解静音；`defreset / defget` 两命令；极性注释与报告文案 |
| `web.cpp` / `web_page.h` | 结论修订、出厂默认卡片、六字段 `/api/status`、`fix` 扩展 |
| `tools/gen_preview.py` / 预览 / 本文件 / 修复说明 | §8.47 说明块与离线 mock |
| `_check/test_audio_diag.cpp` / `test_volume.cpp` | 适配新默认 + 新增极性判读 7 项断言 |

#### 没动什么

- **音量 / 静音既有逻辑**：`VOL_GAIN_LUT` 三档、`volume_to_tef_db()`、`app_set_mute()`、`apply_volume()`、`flip_level()` 一字未改；只是宏常量和默认值变了
- **§8.46 状态栏图标 / 电池采样、§8.45 音频自检、§8.44 频率大字、§8.43 字库、§8.42 网络流韧性、§8.41 音量曲线、§8.35 启动栈溢出修复、§8.38 AM 17 段菜单、§8.39 FM 75–108 / §8.40 AM 525–1605** —— 全部一字未动
- `muteinv` / `ampmute` / `enca` / `encb` / `bright` / `vol` 命令全部保留，随时可单独改
- 屏上 UI 布局、字库、`lv_conf.h` 零改动

#### 验证

- `_check/test_audio_diag.cpp` 新增 **10 项 §8.47 断言**（HIGH 报异常 / warn 点名期望与实测 / verdict / 静音态不误报 / 静音判读 / LOW 零异常 / 组合修复计划 / 文档 / config 四项 / cfgv2+命令接线），共 **60 项全过**
- `test_volume.cpp` 旧版对照改用常数 57，**51 项全过**；12 套 PC 功能回归、19 个编译单元语法、`check_font.py` 54 项全通过
- WEB / 屏上预览重建目检

> 沙盒无实板，**未替你烧录实测**。烧完看串口有没有 `[SET] §8.47 出厂默认已写入 NVS`，以及 `[AUD]` 那行 `GPIO45=0`、判定「软件侧正常（GPIO45=LOW 工作…）」。若 `[AUD]` 仍报工作电平错误，点一次 `defreset` 即可。


### 8.48 屏幕侧：WiFi 连接后状态图标为彩色

实机要求一句话：

> 屏幕侧修正 wifi 连接后状态图标为彩色

#### 旧版哪里不对

§8.46 把状态栏右侧从文字 `"WiFi -52"` 换成了 LVGL 默认图标 `LV_SYMBOL_WIFI` + RSSI，但那一格 `wifiLbl` 的 `text_color` 从创建到更新一直是 **`C_DIM`（灰 0x8FA3C0）**——连上 WiFi 也灰、没连也灰。而离线预览里那个 WiFi 图标从一开始就是青色的，**实机和预览对不上**，这就是要「修正」的点。

还有一个细节：不能简单地把整格染成彩色。预览里是**图标青、RSSI 数字灰**，如果整格变色，数字也跟着变，视觉上反而更吵。

#### 做法：拆一格为两格，总宽不变

| | 旧（§8.46） | ★新（§8.48）★ |
|---|---|---|
| `(202,4,54,16)` | 一个 `wifiLbl`：图标 + `" -52"`，整格 `C_DIM` | 拆成 `(202,4,18,16)` `wifiIconLbl` + `(220,4,36,16)` `wifiRssiLbl` |
| 图标颜色 | 永远灰 | **`sb_wifi_icon_color()`**：未连接灰 / 已连接青 / 弱信号橙 |
| RSSI 数字 | 与图标同色 | **永远 `C_DIM` 灰**，与离线预览一致 |
| 电池 `(256,4,56,16)` | — | **一格未动** |
| 时钟 `(120,4,80,16)` | — | **一格未动** |

`18 + 36 = 54px`，三段总宽与 §8.46 完全相同，`clockLbl` / `batLbl` / `chipBg` 的坐标一个像素都没改。

**没有用单 label 的内联重着色**：LVGL 8.4 的 `lv_label_set_recolor()` 虽能只给图标上色，但不同子版本对 recolor 的编译开关处理有差异，真机编译失败就得回头改。拆两个 label 只用到本工程已经在用的 `lv_label_create` / `lv_obj_set_style_text_color` / `lv_label_set_text`，零新 API 依赖。

#### 三档颜色

新增 `statusbar.h`（纯逻辑，PC 可真实编译回归）：

```c
#define SB_WIFI_C_OFF    0x8FA3C0u   /* 未连接：灰 = C_DIM   */
#define SB_WIFI_C_GOOD   0x25D0D8u   /* 已连接：青 = C_FM    */
#define SB_WIFI_C_WEAK   0xFFA500u   /* 弱信号：橙 = C_AM    */
#define SB_WIFI_RSSI_WEAK  (-80)

static inline uint32_t sb_wifi_icon_color(bool connected, int rssi) {
  if (!connected) return SB_WIFI_C_OFF;
  return (rssi < SB_WIFI_RSSI_WEAK) ? SB_WIFI_C_WEAK : SB_WIFI_C_GOOD;
}
```

- **未连接** → 灰 `0x8FA3C0`，旁边 RSSI 显示 `--`
- **已连接且信号好** → 青 `0x25D0D8`，与 `C_FM`、离线预览的 `#25d0d8` 同款
- **已连接但 RSSI < -80 dBm** → 橙 `0xFFA500`，一眼看出该挪位置了；不用红色以免和屏上「静音 / 告警」撞色

三个常量故意与 `ui.cpp` 的 `C_DIM / C_FM / C_AM` 取同值，`statusbar.h` 里重复定义一份是为了让纯逻辑头不依赖 LVGL、能在 PC 上真实链接回归。

#### 不破坏差异更新

`ui_update()` 每 200ms 跑一次，但：

- 图标 label 的文本**恒为** `LV_SYMBOL_WIFI`，不需要 `set_text`
- 只有 `sb_wifi_icon_color()` 的返回值在「灰 / 青 / 橙」之间跳变时才调一次 `lv_obj_set_style_text_color()`，用 `static uint32_t s_lastWifiCol` 挡住重复写
- RSSI 与电池仍走原来的 `set_text()` 差异更新

LVGL 的 style setter 每次调用都会 invalidate 对象，旧版每 200ms 无条件刷一遍是状态栏周期性闪动的主要来源（§8.30）；本轮没有引入任何新的周期写。

#### 离线预览同步

`tools/gen_preview.py` 给 WiFi 图标单独加了 `.wifiico`（青）与 `.wifioff`（灰）两个 class，RSSI 数字继承 `.sb` 的灰色、电池图标独立保持青色：

- 前 3 屏（FM / AM / 网络电台）演示**已连接彩色**
- 第 7 屏（AM 频率菜单）演示**未连接灰色 + `--`**

这样不用烧录也能一眼对照两种状态。

#### 具体文件

| 文件 | 内容 |
|---|---|
| `statusbar.h` | **新增**：配色常量 + `sb_wifi_icon_color()` + 档位名 |
| `ui.cpp` | include；`wifiLbl` 拆成 `wifiIconLbl / wifiRssiLbl`；`ui_update()` 加颜色差异更新 |
| `tools/gen_preview.py` / 两张预览 | `.wifiico` / `.wifioff` 两态 + §8.48 说明块 |
| `web_page.h` | 新增「状态栏 WiFi 图标（§8.48）」说明卡片 |
| `tools/check_font.py` | 新增 4 项接线断言 |
| `_check/test_statusbar.cpp` | **新增**：真实编译 `statusbar.h`，配色 / 布局 / 接线回归 |
| `README.md` / `修复说明.txt` | §8.48 |

#### 没动什么

- **布局**：`clockLbl (120,4,80,16)`、`batLbl (256,4,56,16)`、`chipBg (8,3,84,18)` 全部原坐标；三段总宽 54px 不变
- **§8.46** 的 `LV_SYMBOL_WIFI` / `LV_SYMBOL_BATTERY_*` 五档竖条、`misans_16` 的 `LV_FONT_DEFAULT` fallback 一个字节没动
- **§8.47** 四项出厂默认、`cfgv2` 迁移、`defreset/defget`；**§8.45** 音频自检；**§8.43/8.44** 字库；**§8.42** 网络流韧性；**§8.41** 音量曲线；**§8.38** AM 17 段菜单 —— 全部一字未动
- WiFi 连接逻辑、`wifi_mgr`、RSSI 采样来源零改动，只是把已有状态**画**成彩色
- `lv_conf.h`、字库位图零改动

#### 验证

- 新增 `_check/test_statusbar.cpp`：**真实编译 `statusbar.h`，31 项断言全过**，覆盖三档颜色常量、未连接不上色、分界 -80 dBm、遍历 -100..0 dBm「已连接永不回灰」、`LV_SYMBOL_WIFI` 码点、拆格坐标、差异更新、预览两态、文档与既有功能接线
- `check_font.py` **58 项全过**（新增 4 项 §8.48 断言，源码 BMP 字符零缺字）
- 13 套 PC 功能回归全通过；19 个编译单元 C++/C 语法预检通过
- WEB / 屏上预览重建目检：前 3 屏图标青、第 7 屏图标灰 + `--`

> 沙盒无实屏，**未替你烧录实测**。烧完连上 WiFi 看状态栏右侧：WiFi 图标应变青（信号很差时变橙），旁边的 `-52` 仍是灰的；关掉 WiFi 或等它掉线，图标回灰、数字变 `--`。


### 8.49 热点模式下 WiFi 标志呼吸闪烁，连接上后常亮

实机要求：

> 屏幕侧，热点模式下 WIFI 标志呼吸闪烁，连接上后 wifi 标志常亮

§8.48 刚把 WiFi 图标做成了「连上变彩色」，这轮补上**动效**：配网时闪、连上后稳。

#### 三态判定

| 状态 | 动效 | 颜色（§8.48 不动） | 说明 |
|---|---|---|---|
| **STA 已连上 WiFi** | **常亮** `opa=255` | 青 / 弱信号橙 | 「连接上后常亮」，优先级最高 |
| **未连 + 热点模式 `WIFI_AP`** | **呼吸闪烁** `64↔255` | 灰（STA 未连） | 等手机连 `SZ_Radio` 配网 |
| 其余离线（收音 / 保持模式未连） | 常亮 `opa=255` | 灰 | 不闪，不制造假提示 |

判定放在 `statusbar.h` 的 `sb_wifi_motion(bool connected, WifiMode mode)`：

```c
if (connected) return SB_WIFI_MOTION_STEADY;   /* 连接上后一定常亮 */
if (mode == WIFI_AP) return SB_WIFI_MOTION_BREATH;
return SB_WIFI_MOTION_STEADY;
```

**为什么「已连接」优先**：`WIFI_AP` 在本工程是 **AP+STA** 模式（`softAP` 常开做配网，STA 同时连已存 WiFi）。手机还没连热点、但 STA 已经连着家里路由器时，不该再闪；「连接上后常亮」按字面就该赢。

#### 呼吸曲线

```c
#define SB_WIFI_BREATH_PERIOD_MS  2000UL
#define SB_WIFI_BREATH_MIN_OPA    64
#define SB_WIFI_BREATH_MAX_OPA    255   /* LV_OPA_COVER */

p   = nowMs % 2000;
tri = (p < 1000) ? p : (2000 - p);           /* 0..1000 三角波 */
opa = 64 + (255 - 64) * tri / 1000;          /* 64..255..64 */
```

`ui_update()` 本来就是每 200ms 一拍，周期 2000ms 正好 **10 档**：`64 / 102 / 140 / 178 / 216 / 255 / 216 / 178 / 140 / 102`。最小值取 **64(25%) 而不是 0**——完全消失会像「图标没了」，25% 更像呼吸；最大值 `255 = LV_OPA_COVER`，与 LVGL 默认一致，退出呼吸时补写一次就恢复常亮。

#### 实现方式：不启用 LVGL 动画对象

`ui.cpp` 只加了一个差异更新块：

```c
static uint8_t s_lastWifiOpa = 0;
uint8_t opa = sb_wifi_opa(app.wifiConnected, app.wifiMode, millis());
if (opa != s_lastWifiOpa) {
  s_lastWifiOpa = opa;
  lv_obj_set_style_opa(wifiIconLbl, (lv_opa_t)opa, 0);
}
```

选 `millis()` 三角波而不是 `lv_anim_start()` 的三个理由：

1. **零额外定时器**、不依赖 `LV_USE_ANIM` / LVGL tick 配置，PC 桩里 `g_nowMs` 可直接注入做回归
2. 动画对象要管生命周期（切屏 / 删对象时忘 `lv_anim_del` 就是野指针），这里只是每拍算个整数
3. 与 §8.30 以来全工程的「差异更新」写法一致：呼吸时每拍写一次（本来就要变），**常亮时一帧都不写**；退出呼吸只补写一次 255。LVGL 的 style setter 每次调用都会 invalidate 对象，常亮态绝不能每 200ms 白刷一遍

只改 `(202,4,18,16)` 那个 18px 图标 label 的**整体 opa**：RSSI 数字在另一个 label、电池 / 时钟 / chip 都是独立对象，一个像素都不受影响。颜色由 §8.48 的 `sb_wifi_icon_color()` 独立决定，**颜色与透明度完全解耦**。

#### 离线预览与 WEB 回显

- `tools/gen_preview.py` 加 `@keyframes sbBreath{0%,100%{opacity:1}50%{opacity:.25}}` + `.wifibreath`（2s 循环）近似实机三角波；keyframes 首帧是 `opacity:1`，静态截图也能看清图标。**前 3 屏 = 连接上常亮青色，第 7 屏（AM 频率菜单）= 热点模式呼吸**；普通离线灰常亮在 §8.49 说明块里给了内联小样，三态一页对照
- `/api/status` 新增 `wifiMotion`（`breath` / `steady`）与 `wifiIconOpa`（当前档位 64..255），WEB 状态卡「WiFi 图标动效」每秒刷新
- 命令速查新增 `wifimode ap`（切热点看呼吸）与 `wifimode radio`，配 `defget` 就能现场验完再切回

#### 具体文件

| 文件 | 内容 |
|---|---|
| `statusbar.h` | `SbWifiMotion` / `sb_wifi_motion()` / `sb_wifi_breath_opa()` / `sb_wifi_opa()` / 档位名 |
| `ui.cpp` | `ui_update()` 加 `s_lastWifiOpa` 透明度差异更新块 |
| `_check/stubs/lvgl.h` | 补 `lv_opa_t` 与 `lv_obj_set_style_opa()` 声明 |
| `web.cpp` / `web_page.h` | 两个动效字段、状态卡行、§8.49 卡片、两条速查命令 |
| `tools/gen_preview.py` / 两张预览 | 呼吸 CSS、第 7 屏 AP 态、三态小样、§8.49 说明块 |
| `tools/check_font.py` | 新增 3 项 §8.49 接线断言 |
| `_check/test_statusbar.cpp` | 扩展呼吸 / 优先级 / 曲线 / 解耦断言 |
| `README.md` / `修复说明.txt` | §8.49 |

#### 没动什么

- **§8.48**：三档颜色、18px + 36px 拆格、`s_lastWifiCol` 颜色差异更新全部一字未动
- **§8.47** 四项出厂默认 / `cfgv2`；**§8.46** `LV_SYMBOL_*` 与 `misans_16` fallback；**§8.45** 音频自检；**§8.43/8.44** 字库；**§8.42** 网络流韧性；**§8.38** AM 17 段菜单 —— 全部保留
- WiFi 连接逻辑、`wifi_mgr` 三模式策略、RSSI 采样来源零改动，只是把已有状态**画**成动效
- `lv_conf.h`、字库位图零改动（没有新字符进源码，字集校验零缺字）

#### 验证

- `_check/test_statusbar.cpp` 扩展后 **共 62 项断言全过**：新增呼吸曲线端点 / 半周期峰值 / 周期边界连续 / 10 档单调 / 三态优先级 / AP+STA 已连不闪 / 颜色与 opa 独立 / `LV_OPA_COVER` 一致 / WEB 字段与预览接线
- `check_font.py` **61 项全过**（新增 3 项 §8.49 断言）；13 套 PC 功能回归、19 个编译单元语法预检全通过
- WEB / 屏上预览重建目检：前 3 屏常亮、第 7 屏呼吸动画、三态小样齐全

> 沙盒无实屏，**未替你烧录实测**。烧完用 `wifimode ap` 切热点，看状态栏 WiFi 图标是否 2s 淡入淡出；连上 WiFi 后应立即停闪、保持常亮（青色）；`wifimode radio` 切回、断开 WiFi 时应灰常亮不闪。


### 8.50 屏幕侧：RDS 行「等待电台信息」显示不完整

实机要求：

> 屏幕侧修正 收音机页面 RDS行 等待电台信息 显示不完整

#### 根因：字符串本身被按字节截断，不是标签裁切

第一反应会以为是 `rdsPsLbl` 那 132px 太窄。实测不是——MiSans 16px（§8.43 横向归一后汉字 advance 仍是 16px）下 6 个汉字只要 **96px**，132px 绰绰有余。真正缺字发生在**更上游**：

| | 值 |
|---|---|
| `app_state.h` 旧定义 | `char rdsPs[16]` |
| 「等待电台信息」UTF-8 | 6 汉字 × 3B = **18B**，加 `'\0'` 要 **19B** |
| `snprintf(app.rdsPs, 16, "等待电台信息")` | 只写 15B + NUL = **5 个完整汉字「等待电台信」** |
| `tef_read_status()` 每秒重写占位 | 同样截断 |
| WEB `/api/status` 的 `rds` | 也是半截 |

巧的是 15B 正好落在第 6 字「息」的起始字节上，所以没切出乱码，只是**少了最后一个字**——看起来就像被标签裁掉，实际是缓冲不够。

叠加 §8.36 的旧逻辑：当时把占位映射成空串用的是 `strcmp(ps, "等待电台信息")` **精确比对**，截断后的「等待电台信」根本不匹配 → 过滤没生效 → 半截文字反而摆到了 RDS 徽章后边。这就是「删了又没删干净、还缺个字」的完整链条。

#### 两层修复

**A. 源头不再截断**（新增 `rds_ps.h`）

```c
#define RDS_PS_BUF  32      /* 16 → 32 */
char rdsPs[RDS_PS_BUF];
```

所有写占位的地方（开机初始化、`tef_read_status()` 每 1s 轮询）改用 `rds_ps_write(dst, cap, src)`：按 **UTF-8 字符边界**回退，即使以后有人传更小的 buffer，也只会少一个完整汉字，绝不会切出半个字或乱码。

**B. 屏上归一化，覆盖所有历史变体**

占位判定从「精确 `strcmp`」改成**前缀** `等待电台`：

```c
rds_ps_is_wait("等待电台信息")   → true
rds_ps_is_wait("等待电台信息…")  → true
rds_ps_is_wait("等待电台信")     → true   /* 旧 16B 缓冲残留 */
```

`rds_ps_for_screen(ps, showWait)` 把任何占位变体都归一成**完整的 `等待电台信息`** 再上屏。所以哪怕旧设备 NVS 里残留着半截串、或某次 `tef_read_status()` 被小 buffer 截断，屏上也不会再缺字。真实 RDS PS（如 `CITY FM`）两种开关下都原样显示。

#### 默认完整显示，可一键回退

§8.36 曾要求「屏上删掉这行字」，本轮按实机最新要求改成**完整显示**：

| `rdswait` | 屏上行为 |
|---|---|
| `1`（默认） | 未锁台显示完整 **等待电台信息**（6 字） |
| `0` | 右段留空（回到 §8.36） |

开关写 NVS 键 `rdswait`，旧设备没有这个键自动用默认 `1`；WEB 命令速查、状态卡、`/api/status` 的 `rdsWaitShow` 字段都可现场切，不用重新编译。`rdsPsLbl` 创建时直接用 `cfg.rdsWaitShow ? RDS_PS_WAIT_TEXT : ""`，**首帧就是完整 6 字**，不会先闪一下半截或空白。

WEB `/api/status` 的 `rds` 字段也走 `rds_ps_normalize()`，诊断与串口拿到的同样是完整串。

#### 没动什么

- **屏上布局**：`rdsPsLbl (166,4,132,20)` 坐标、宽度、字体 `misans_16`、颜色 `C_TEXT`、`set_text()` 差异更新全部原样
- FM 信息卡第一行 `[RDS][101.10][MHz][PS]`、第二行存台信息、标尺小钉、游标、A 键三手势零改动
- **§8.49** 热点呼吸 / 连接常亮、**§8.48** 三档配色、**§8.47** 四项出厂默认与 `cfgv2`、**§8.46** 图标 fallback 与电池采样、AM 17 段菜单、音量曲线、网络流韧性全部一字未动
- `lv_conf.h`、字库位图零改动（「息」等 6 字都在 §8.43 的 4010 字集里，源码扫描零缺字）

#### 具体文件

| 文件 | 内容 |
|---|---|
| `rds_ps.h` | **新增**：`RDS_PS_BUF` / `rds_ps_write()` / `rds_ps_is_wait()` / `rds_ps_for_screen()` / `rds_ps_normalize()` |
| `app_state.h` / `app_state.cpp` | `rdsPs` 扩到 32；初始化改安全写；`rdswait` 命令 |
| `tef6686.cpp` | PS / RT 占位改 UTF-8 安全写 |
| `ui.cpp` | 删两个旧宏，`fm_rds_ps_for_screen()` 改归一化，首帧完整文案 |
| `config.h` / `settings.cpp` | `cfg.rdsWaitShow` + NVS `rdswait`，默认 `true` |
| `web.cpp` / `web_page.h` | `rds` 归一化、`rdsWaitShow` 字段、状态卡行、§8.50 卡片、两条速查 |
| `tools/gen_preview.py` / 两张预览 | 屏① 显示完整 6 字；§8.36 历史块加「§8.50 起已改回」标注 |
| `tools/check_font.py` | 新增 3 项接线断言 |
| `_check/test_rds.cpp` | **新增**：真实编译 `rds_ps.h` + 复现旧截断 + 接线回归 |
| `_check/test_fm.cpp` | §8.36 断言更新为 §8.50 语义 |
| `README.md` / `修复说明.txt` | §8.50 |

#### 验证

- 新增 `_check/test_rds.cpp` **33 项断言全过**：复现旧 16B `snprintf` 确实得到「等待电台信」、32B 完整写入、遍历 `cap=2..40` 输出恒为合法 UTF-8 且恒为原串前缀、`cap` 落在续字节上正确回退、四种占位变体命中、真实 PS 不受影响、`showWait` 两态、96px < 132px 容量核对、全链路接线静态核对
- `check_font.py` **64 项全过**（新增 3 项 §8.50 断言）；14 套 PC 功能回归、19 个编译单元语法预检全通过
- WEB / 屏上预览重建目检：屏① RDS 右段完整 6 字，WEB 状态卡回显 `rds="等待电台信息"`

> 沙盒无实屏，**未替你烧录实测**。烧完看 FM 页 RDS 徽章右边应是完整「等待电台信息」；调到有 RDS 的强台会换成真实 PS；点 `rdswait 0` 立刻留空、`rdswait 1` 立刻恢复。


### 8.51 AM 菜单改称「频段列表」· 删列表内操作提示 · A 旋钮正向

实机要求：

> 屏幕侧将AM频率菜单 改为频段列表，将列表中 的操作提示删除，A按键 改为正向

#### ① 术语改名

| 位置 | 旧 | 新 |
|---|---|---|
| 浮层标题 `amMenuTitle (10,5,190,18)` | `AM 频率菜单 · 17 段` | **`AM 频段列表 · 17 段`** |
| 第 ⑦ 屏预览 tag | `AM 频率菜单` | `AM 频段列表` |
| 屏⑥ 手势表 | `长按弹 17 段菜单` | `长按弹频段列表` |
| 串口 `[AM]` / 选段通知 / 取消通知 | `频率菜单` | `频段列表` |
| WEB 播放控制说明 | `频率菜单（A 旋转选择 / A 单击确认）` | `频段列表` |

同为 4 个汉字，190px 标签宽度不变；数据表 17 段范围（含 §8.40 的 02 段 525-1605）、`ammenu` 命令、NVS `triam/seg`、菜单三手势一个字节没动。§8.38 / §8.40 的历史章节仍保留旧称，避免与当时记录对不上。

#### ② 删除列表内操作提示

浮层 `y=158` 的 `amMenuHint`（`A旋转选择 · A单击确认 · B取消`）**整行删除**：不再创建 LVGL 对象，少占 48KB 内存池，底部改为留白；浮层 `288×178`、7 行 `y=50+i*19`、底栏 `y=206` 的坐标全部不动。

顺带清掉两处同类文案，免得屏上「操作提示」还留在别处：`ui_am_menu_open()` 打开时那条带按键说明的通知、底栏菜单态的 `A旋转·A单击确认·B取消`（改成中性 `AM 频段列表`）。**非菜单态 AM 底栏仍是 `A波段·长按列表·B音量`，没有删**；菜单手势（A 旋转选择 / A 单击确认 / 再长按或 B 取消）完全不变，只是屏上不再把说明写出来。

#### ③ A 按键改为正向（这里有个升级坑）

§8.47 时用一个宏 `DEF_ENC_REVERSE=1` 把 **A 和 B 同时**设成反向。只把它改成 0 会连 B 一起改，所以拆开：

```c
#define DEF_ENC_A_REVERSE 0      /* ★A 正向★ */
#define DEF_ENC_B_REVERSE 1      /* B 保持 §8.47 的反向 */
#define DEF_ENC_REVERSE  DEF_ENC_B_REVERSE  /* 兼容旧引用 */
#define CFG_DEFAULT_VER  3       /* NVS 键 cfgv3 */
```

**只改默认值对老设备无效**：`cfgv2` 已存在、`enca=true` 已落盘，`prefs.getBool("enca", 默认值)` 会直接返回旧值把新默认盖掉。所以新增 `enc_default.h` + 一次性迁移键 `cfgv3`：

```c
if (!prefs.isKey("cfgv3")) {
  cfg.encAReverse = enc_a_after_upgrade(false, cfg.encAReverse);  /* 强制正向 */
  prefs.putUChar("cfgv3", CFG_DEFAULT_VER);
  prefs.putBool("enca", cfg.encAReverse);
}
```

| 设备状态 | 结果 |
|---|---|
| 全新 / 擦过 Flash | cfgv2→cfgv3 依次执行，最终 **A 正向 / B 反向** |
| 老设备（cfgv2 存在、enca=true） | 跳过 cfgv2，cfgv3 强制 **A 正向**，B 原值不动 |
| 之后用户 `enca 1` 改回反向 | cfgv3 已存在 → **完全尊重**，重启不被覆盖 |

串口打印 `[SET] §8.51 A 旋钮方向归位：正向（B 保持反向）· 已写 NVS cfgv3` 作为凭据；`defget` 分别回显 A/B 的默认与当前，`/api/status` 新增 `defEncAReverse / defEncBReverse`（旧的单一 `defEncReverse` 保留兼容）。WEB 速查加 `enca 0`。

> 一点预期内的手感变化：菜单内「A 旋转选择」用的是同一个编码器 A，方向会随全局一起变正。这是「A 正向」按字面就该有的效果，不是菜单逻辑坏了；要单独让菜单反向得另加映射，本轮没做。

#### 没动什么

- 17 段数据表、菜单手势、FM 三手势、A+B 组合键、幅度 / 步进 / 标尺小钉、`AM_MENU_*` 布局宏全部原样
- **§8.50** RDS 完整显示、**§8.49** 热点呼吸、**§8.48** 三档配色、**§8.47** GPIO45 极性 / 亮度 25% / 音量 10% / `cfgv2`、**§8.46** 电池采样、**§8.35** 启动栈溢出修复全部保留
- `lv_conf.h`、字库位图零改动（「频段列表」「正向」都在 §8.43 的 4010 字集里，源码扫描零缺字）

#### 具体文件

| 文件 | 内容 |
|---|---|
| `enc_default.h` | **新增**：A/B 独立默认、`enc_a_after_upgrade()`、`enc_dir_name()` |
| `config.h` / `settings.cpp` | 两个宏 + `CFG_DEFAULT_VER 3` + `cfgv3` 迁移块 |
| `app_state.cpp` | `defreset` / `defget` 分别回显 A/B；AM 通知改术语 |
| `web.cpp` / `web_page.h` | 两个新字段、§8.51 卡片、`enca 0` 速查 |
| `ui.cpp` | 标题改名、删 `amMenuHint`、底栏菜单态中性文案 |
| `am_menu.cpp` / `am_menu.h` | 串口日志改名；头文件加改名说明 |
| `tools/gen_preview.py` / 两张预览 | 第 ⑦ 屏改名 + 删提示、屏⑥ 手势表、§8.51 说明块 |
| `tools/check_font.py` | 新增 3 项接线断言 |
| `_check/test_enc_default.cpp` | **新增**：迁移决策纯逻辑回归 |
| `_check/test_am_menu.cpp` / `test_fm.cpp` | 改名与删提示断言、版本同步 |
| `README.md` / `修复说明.txt` | §8.51 |

#### 验证

- 新增 `_check/test_enc_default.cpp` **17 项断言全过**：A/B 默认独立、cfgv3 不存在时无论旧值都归位正向、cfgv3 存在时尊重用户反向、B 不参与迁移、全链路接线静态核对
- `_check/test_am_menu.cpp` 扩到 **49 项全过**（新增 10 项 §8.51 断言：标题、三处提示删除、底栏、串口、WEB、预览、两个宏与 cfgv3）
- `check_font.py` **67 项全过**；15 套 PC 功能回归共 **794 项断言**、19 个编译单元语法预检全通过
- WEB / 屏上预览重建目检：第 ⑦ 屏标题改「AM 频段列表」、`y=158` 留白、底栏只留中性列表名

> 沙盒无实屏，**未替你烧录实测**。烧完看三件事：串口那行 `§8.51 A 旋钮方向归位：正向`；AM 页长按 A 弹出后标题是「AM 频段列表」且列表里没有按键说明；转 A 时方向与之前相反（已变正）。`defget` 应显示 `A=正向 B=反向`。


### 8.52 状态栏 WiFi 图标颜色跟随左上角模式徽章

实机要求：

> 屏幕侧，将状态栏的WiFi标志颜色改成跟页面左上角的徽章颜色一致

#### 旧行为与不一致点

状态栏左上角 `chipBg (8,3,84,18)` 是模式徽章，`accent()` 让它随模式变色：

| 模式 | chipBg 徽章 |
|---|---|
| FM 调频 | 青 `0x25D0D8` |
| AM 调幅 | 橙 `0xFFA500` |
| 网络电台 | 紫 `0xA78BFA` |

而 §8.48 给右上 `wifiIconLbl` 定的是**固定两档**：已连接信号好青、`< -80 dBm` 橙。所以切到 AM / 网络页时，左边徽章变橙 / 紫，右边 WiFi 图标仍是青，两边对不上。

#### 做法：徽章色变成单一来源

`statusbar.h` 新增三个常量与一个纯函数，`ui.cpp` 全部引用它们：

```c
#define SB_BADGE_C_FM   0x25D0D8u
#define SB_BADGE_C_AM   0xFFA500u
#define SB_BADGE_C_NET  0xA78BFAu
static inline uint32_t sb_badge_color(RadioMode mode);
```

| 位置 | 改动 |
|---|---|
| `ui.cpp` `C_FM/C_AM/C_NET` | `0x25D0D8` 等字面量 → `SB_BADGE_C_*` |
| `ui.cpp` `accent()` | 三元表达式 → `return sb_badge_color(app.mode);` |
| `sb_wifi_icon_color()` | 新签名 `(connected, rssi, badgeColor)`，已连接**直接返回 badgeColor** |
| `ui_update()` | 把开头已算好的 `ac` 传给图标函数 |

这样「chipBg 背景色」和「WiFi 图标色」物理上来自同一组常量，不可能出现两处数字不一致。切 FM→AM→网络时 `ac` 变化，`s_lastWifiCol` 差异更新与 `chipBg` 同帧各写一次 style；其余 200ms 节拍零调用，不会闪。

**未连接仍是灰 `0x8FA3C0` + `--`**，§8.49 的热点呼吸态（灰图标 + opa 三角波）一字未动。`badgeColor` 传 0 时兜底回退 FM 青，绝不写出黑色图标。

#### 弱信号这一档的取舍

旧「-81 dBm 单独变橙」**取消**：FM / 网络页下橙色反而与徽章不一致，直接违背「颜色一致」。弱信号仍有完整诊断链——`sb_wifi_color_name()` 返回 `weak`、新增 `sb_wifi_is_weak()`、`/api/status` 回 `wifiSignal`、WEB 状态卡显示「★信号偏弱★」、屏上 RSSI 数字本来就有。`SB_WIFI_C_GOOD / SB_WIFI_C_WEAK / SB_WIFI_RSSI_WEAK` 作为兼容常量保留，不再参与分档上色。

#### 没动什么

- 状态栏布局 `(202,4,18,16)` 图标 / `(220,4,36,16)` RSSI / `(256,4,56,16)` 电池、时钟、chip 坐标一字未改
- RSSI 数字永远 `C_DIM` 灰；`s_lastWifiCol` / `s_lastWifiOpa` 两个独立差异缓存、§8.49 三态优先级与呼吸曲线全部原样
- **§8.51** 频段列表 / A 正向、**§8.50** RDS 完整 6 字、**§8.47** 四项出厂默认、**§8.46** 图标 fallback 与电池采样、字库与 `lv_conf.h` 零改动

#### 具体文件

| 文件 | 内容 |
|---|---|
| `statusbar.h` | `SB_BADGE_C_*`、`sb_badge_color()`、三参数 `sb_wifi_icon_color()`、`sb_wifi_is_weak()` |
| `ui.cpp` | `C_*` 引用徽章常量、`accent()` 同源、调用处传 `ac`、注释 |
| `web.cpp` / `web_page.h` | `wifiIconColor` / `badgeColor` / `wifiSignal` 三字段、状态卡行、§8.52 卡片 |
| `tools/gen_preview.py` / 两张预览 | 前三屏 WiFi 图标 inline 色跟随各自 chip、§8.52 说明块 |
| `tools/check_font.py` | 新增 3 项接线断言 |
| `_check/test_statusbar.cpp` | 颜色段改写 + §8.52 专项段 |
| 其余 `_check/test_*.cpp` | 版本断言同步 |
| `README.md` / `修复说明.txt` | §8.52 |

#### 验证

- `_check/test_statusbar.cpp` 扩到 **73 项断言全过**（新增 §8.52 段：三模式徽章色、3 模式 × 101 个 RSSI 颜色恒等徽章、全区间未连接恒灰、弱信号诊断仍可用、单一来源接线、预览三屏、既有功能未动）
- `check_font.py` **70 项全过**；15 套 PC 功能回归共 **805 项断言**、19 个编译单元语法预检全通过
- WEB / 屏上预览重建目检：屏① 青 / 屏② 橙 / 屏③ 紫，各自与左上角 chip 同色；屏⑦ 未连接灰呼吸不变

> 沙盒无实屏，**未替你烧录实测**。烧完切 FM→AM→网络电台看右上角 WiFi 图标是否与左上角徽章同步变色；关掉 WiFi 应回灰，`wifimode ap` 仍呼吸。


### 8.53 设置页「AM 波段」→「息屏时间」· WEB 后台增加息屏功能

实机要求：

> 屏幕侧，设置页面 将AM波段 替换成 息屏时间，WEB后台增加息屏功能

#### ① 屏上设置页：只换第 4 行

| | 旧 | 新 |
|---|---|---|
| `names[3]` | `AM 波段` | **`息屏时间`** |
| `v[3]` | `band_name(app.amBand)`（中波 MW） | `screen_off_label()`（常亮 / N 秒 / N 分钟） |
| `adjust(3)` | 循环长/中/短波 | **`screen_off_next()` 循环 6 档** |

`SET_ROWS 10`、每行 `y=46+i*18`、name 150px / val 138px / 字体颜色全部不动。**AM 波段功能本身保留**：AM 页 A 单击循环短→中→长波、`band` 命令、`app_cycle_am_band()` 都还在，只是设置页不再占这一行。

档位：`0 / 15 / 30 / 60 / 120 / 300` 秒。**默认 `0 = 常亮`**，老设备 NVS 无 `scrtim` 键也自动用 0——升级后行为与旧版完全一致，不会「烧完屏幕莫名黑了」。改完立即生效并写 NVS。

#### ② 息屏到底做了什么

新增 `screen_sleep.h`（纯逻辑）+ `screen_sleep.cpp`（状态机）：

- **息屏 = 只把背光 PWM 写 0**：`display_set_brightness(0)`。LCD 内容仍在、唤醒零延迟，不动 LVGL / 音频 / WiFi / 网络流，也不用 light sleep 后重新初始化 SPI。
- **唤醒恢复 `cfg.brightness`**（默认 25%），并重置空闲计时。
- `settings_apply()` / `settings_set_brightness()` 在息屏态下**不写背光**，否则 WEB 改亮度会把黑屏偷偷点亮。
- `setup()` 调 `screen_sleep_init()`，`loop()` 每轮调 `screen_sleep_loop()`（只多一行）。

#### ③ 输入门：第一下只唤醒，不执行动作

`encoders_poll()` 开头加 `enc_input_edge()`（两路 AB 变化或按键电平相对记录状态变化），统一交给 `screen_sleep_on_activity()`：

| 状态 | 行为 |
|---|---|
| 未息屏 + 有输入 | 重置空闲计时，手势正常派发 |
| **息屏中 + 有输入** | **唤醒 + 吞掉本轮全部输入**（返回 `true`），同步 `lastAB / accum / down / longFired` 防补发 |

所以黑屏时按一下不会误切台、误静音、误进设置页；按住期间持续记活动，长按 20 秒也不会被 15 秒档误息屏。§8.37 双击窗口、§8.38 菜单手势、A+B 组合键的分派逻辑一个字节没改。

#### ④ WEB 后台

| 能力 | 命令 / 字段 |
|---|---|
| 设档位 | `scrtim 0\|15\|30\|60\|120\|300`（只认档位表，非法返回 false） |
| 立即息屏 | `screenoff` |
| 立即唤醒 | `screenwake` |
| 读回 | `scrget`（档位 / 状态 / 空闲 / 剩余 / 亮度） |
| 状态回显 | 状态卡「息屏时间 / 状态」每秒刷新；`/api/status` 新增 `screenOffSec / screenOffLabel / screenActive / screenState / screenIdleMs / screenRemainMs / screenBrightness` |
| 卡片 | 6 个档位按钮 + 3 个手动按钮 + 4 条命令速查 |

NVS 键 `scrtim`（UShort），越界值由 `screen_off_normalize()` 钳回 0。屏上与 WEB 共用同一份 `cfg.screenOffSec` 与同一个状态机。

#### 没动什么

- 设置页 10 行布局、其余 9 行内容、A/B 手势、FM / AM / 网络三页
- **§8.52** 徽章同色、**§8.51** 频段列表 / A 正向、**§8.50** RDS 完整 6 字、**§8.49** 热点呼吸、**§8.47** 四项出厂默认、**§8.46** 电池采样、字库与 `lv_conf.h` 零改动（本轮无新增屏上汉字，6 字都在 §8.43 的 4010 字集里）

#### 具体文件

| 文件 | 内容 |
|---|---|
| `screen_sleep.h` / `screen_sleep.cpp` | **新增**：6 档纯逻辑 + 到期/唤醒/强制息屏状态机 |
| `config.h` / `settings.cpp` | `cfg.screenOffSec` + NVS `scrtim` + 钳位 + 息屏态背光保护 |
| `ui.cpp` | 设置页第 4 行改名、文案、旋钮切档 |
| `encoder.cpp` | `enc_input_edge()` / `enc_sync_after_wake()` 输入门 |
| `TriRadio-S3.ino` | `screen_sleep_init()` / `screen_sleep_loop()` |
| `app_state.cpp` | `scrtim / screenoff / screenwake / scrget` 四命令 |
| `web.cpp` / `web_page.h` | 7 字段、状态卡行、§8.53 卡片、4 条速查 |
| `tools/gen_preview.py` / 两张预览 | 屏⑤ 改行、§8.53 说明块 |
| `tools/check_font.py` | 新增 4 项接线断言 |
| `_check/test_screen_sleep.cpp` | **新增**：真实链接 `screen_sleep.cpp` + 可注入时钟/背光 |
| `_check/test_volume.cpp` | 息屏输入门桩（保持 §8.37/8.38 手势回归） |
| 其余 `_check/test_*.cpp` | 版本断言同步 |
| `README.md` / `修复说明.txt` | §8.53 |

#### 验证

- 新增 `_check/test_screen_sleep.cpp` **真实链接 `screen_sleep.cpp`，59 项断言全过**，覆盖档位归一 / 正反循环 / 文案 / 到期边界 / 剩余毫秒 / 到期只写一次背光 / 输入吞事件语义 / 手动息屏唤醒 / 改档位立刻亮回 / `millis()` 回卷 / 全链路接线静态核对
- `check_font.py` **74 项全过**；16 套 PC 功能回归共 **864 项断言**、20 个编译单元语法预检全通过
- WEB / 屏上预览重建目检：屏⑤ 第 4 行「息屏时间 / 常亮」，WEB 卡片与状态卡行就位

> 沙盒无实屏，**未替你烧录实测**。烧完在设置页把第 4 行转到 30 秒，静置半分钟看背光熄灭；按任意键应立刻亮回且**不会切台/静音**；WEB 点「立即息屏」「立即唤醒」并看状态卡倒计时。


### 8.54 热点模式下状态栏 WiFi 标志三色呼吸

实机要求：

> 屏幕侧 热点模式下 状态栏 WiFi标志 三色呼吸

#### 旧行为与不一致点

| 状态 | §8.49 | §8.52 之后 |
|---|---|---|
| 已连 WiFi | 常亮 | 常亮，颜色跟随模式徽章（青/橙/紫） |
| **未连 + 热点 AP** | **灰图标 + `opa 64↔255` 呼吸** | **仍是灰** |
| 其余离线 | 灰常亮 | 灰常亮 |

§8.52 让已连接图标跟上了整机三色体系，但明确写了「未连接仍灰」。于是热点等待手机连 `SZ_Radio` 配网时，右上角图标一直灰着，和左上角徽章、已连接态都不搭。

#### 做法：只改呼吸态的颜色，透明度一字不动

`statusbar.h` 追加 §8.54 纯逻辑：

```c
#define SB_WIFI_AP_COLOR_COUNT      3
#define SB_WIFI_AP_COLOR_PERIOD_MS  SB_WIFI_BREATH_PERIOD_MS  /* 2000UL */
static const uint32_t kSbWifiApColors[3] = {
  SB_BADGE_C_FM, SB_BADGE_C_AM, SB_BADGE_C_NET   /* 青 / 橙 / 紫 */
};
static inline uint8_t  sb_wifi_ap_color_index(uint32_t nowMs);
static inline uint32_t sb_wifi_ap_color(uint32_t nowMs);
static inline const char* sb_wifi_ap_color_name(uint32_t nowMs);
```

- **三色直接复用 §8.52 的三种徽章色**，零新增色值：`chipBg` / 已连接图标 / 热点呼吸图标共用同一组常量。
- **节奏与呼吸对齐**：`nowMs / 2000 % 3`——一次完整呼吸（2s）用一种颜色，青 → 橙 → 紫 → 青，**6 秒一轮**。颜色边界正好落在三角波谷值 `t=0/2000/4000`（`opa=64`），换色瞬间最暗，看不出跳色；每一色都完整经历 `64→255→64`。
- **统一决策** `sb_wifi_display_color(connected, mode, rssi, badgeColor, nowMs)`：

| 状态 | 返回 |
|---|---|
| ① 已连 WiFi（含 AP+STA） | `sb_wifi_icon_color(true, rssi, badgeColor)` → §8.52 跟随徽章，**不三色** |
| ② 未连 + `WIFI_AP` | `sb_wifi_ap_color(nowMs)` → **三色呼吸** |
| ③ 其余离线 | 灰 `0x8FA3C0` 常亮，**不闪不三色** |

屏上 `ui.cpp` 与 WEB `/api/status` 都调它，`wifiIconColor` 与屏上写的颜色永远同源。判定优先级完全沿用 §8.49 的 `sb_wifi_motion()`。

#### 为什么不闪

不加 LVGL 动画、不加定时器：`ui_update()` 200ms 节拍里用**同一个 `millis()`** 算颜色索引，`s_lastWifiCol` 差异更新**每 2s 只在换色那一拍写一次 style**；`s_lastWifiOpa` 仍独立按 200ms 写透明度。两个 `static` 缓存互不干扰，§8.49 的 `opa` 三角波与三态优先级一个字节没改。

#### WEB 回显

`/api/status` 新增 `wifiTriBreath / wifiApColorIndex / wifiApColorName`；`wifiIconColor` 改为统一决策的当前值。状态卡「WiFi 图标动效」显示「热点模式 · ★三色呼吸★ · 当前 青（0/3）」，「WiFi 图标色 / 徽章」行同步显示当前三色。速查 `wifimode ap（看三色呼吸）` / `wifimode radio`。

#### 离线预览

第 ⑦ 屏图标改用 `@keyframes sbTriBreath`（6s，同时驱动 `color` 与 `opacity`）；静态截图按惯例定格首帧 = **青全亮**，真实三色轮播需在浏览器里看动画。旧 `@keyframes sbBreath` 与 `.wifibreath` 保留给 §8.49 历史三态小样。

#### 没动什么

- `wifiIconLbl (202,4,18,16)`、RSSI 灰字、电池、时钟、chip 坐标与配色
- §8.49 `opa` 三角波、三态优先级、两个差异缓存；§8.52 徽章同色；§8.53 息屏；§8.51 频段列表 / A 正向；§8.50 RDS 完整 6 字；字库与 `lv_conf.h` 零改动

#### 具体文件

| 文件 | 内容 |
|---|---|
| `statusbar.h` | 三色表 / 索引 / 名称 / `sb_wifi_display_color()` 统一决策 |
| `ui.cpp` | 颜色调用改统一决策；注释；`s_lastWifiCol` 差异更新不变 |
| `web.cpp` / `web_page.h` | 3 个新字段、状态卡三色回显、§8.54 卡片、速查 |
| `tools/gen_preview.py` / 两张预览 | `sbTriBreath` 动画、第 ⑦ 屏、§8.54 说明块 |
| `tools/check_font.py` | 新增 4 项接线断言 |
| `_check/test_statusbar.cpp` | §8.54 专项段 + 接线断言同步 |
| 其余 `_check/test_*.cpp` | 版本断言同步 |
| `README.md` / `修复说明.txt` | §8.54 |

#### 验证

- `_check/test_statusbar.cpp` 扩到 **97 项断言全过**（新增 §8.54 段：三色表与常量、6s 循环边界、9 轮遍历、`millis()` 回卷、三态统一决策、颜色与 opa 解耦、换色边界落在谷值、全链路接线、既有功能未动）
- `check_font.py` **78 项全过**；16 套 PC 功能回归共 **888 项断言**、20 个编译单元语法预检全通过
- WEB / 屏上预览重建目检：第 ⑦ 屏三色动画（截图定格青全亮）、WEB 卡片与状态卡行就位

> 沙盒无实屏，**未替你烧录实测**。烧完 `wifimode ap` 后看右上角 WiFi 图标：每 2 秒换一色（青→橙→紫），同时明暗呼吸；连上 WiFi 应立即停闪常亮并回到模式徽章色；切回收音模式回灰常亮。


### 8.55 后台 WEB 精简为四个分页

实机要求：

> 精简后台WEB页面，调整为 FM调频，AM调幅，网络电台，设置，四个分页

#### 旧版问题

`web_page.h` 把 **25 张卡片**全塞在一页两列里：FM 预置台、AM 波段、网络 CSV、息屏电池、历轮 §8.48~§8.54 的屏幕侧版本说明混在一起，滚轮拉不到底，找一个功能要翻很久；手机窄屏更挤。状态卡还只在左列第一屏，往下翻就看不见。

#### ① 四个 tab + 四个 pane

| 分页 | 卡片 |
|---|---|
| **FM 调频** | FM 自动搜台 / 预置台、RDS 占位完整显示、FM 步进与频率、FM/AM 出声链路与 TEF 诊断 |
| **AM 调幅** | AM 波段快切（长/中/短波 + 循环）、17 段频段列表 `ammenu`、AM 步进、A 旋钮正向 / 反向 |
| **网络电台** | 节目列表、CSV 导入导出、缓冲 / 码率、StreamTitle 诊断、断流自动重连稳定性 |
| **设置** | 三模式无声排查、WiFi 配网、息屏时间、设置页同步、出厂默认、电池、脉冲音抑制、WiFi 稳定性、音量曲线、LED 说明、命令速查、状态栏 WiFi 快捷切换 |

- tab 选中态沿用三种模式徽章色（FM 青 / AM 橙 / 网络紫），设置页用中性亮色。
- 设置页卡片最多，用两列 `setgrid`；其余三页单列，手机窄屏 `@media` 自动转单列。
- 每页顶部一行 `panetip` 说明本页范围。

#### ② 常驻区：切页不丢状态

把三样东西移到四个 pane **之外**，任何分页都能看见：

| 常驻 | 内容 |
|---|---|
| 当前状态 | 原来 11 行 `kv` 改成 **2 列紧凑网格 + 单行省略**，模式 / 频率 / 信号 / 音量 / 电池 / WiFi / 图标色 / 动效 / IP / RDS / 息屏每秒照常刷新 |
| 快捷控制 | 上下台 / 播放停止 / 静音 / 切模式 / 音量 / 频率 |
| 最近命令返回 | `lastcmd` 独立一行 + 「三模式无声排查 → 设置页」跳转按钮 |

隐藏页里的元素照样被 `status()` 每秒赋值（`display:none` 不影响 `textContent`），全部 **81 个 DOM id 唯一且一个没删**，所有 `cmd()` 按钮与 `/api/*` 接口原样。

#### ③ 两层精简

1. **按主题分页**：一次只看 3~13 张卡，不再一页塞 25 张。
2. **默认折叠**：12 段超长「判读 / 根因」文字、§8.48 / §8.49 / §8.52 / §8.54 四张纯说明卡收进 `<details>`——**文字一字不删**，点开即可查；带操作按钮的功能卡（息屏、RDS、AM 方向、热点切换、音量曲线、电池校准等）全部保留在可见区。

#### ④ 交互

| 行为 | 实现 |
|---|---|
| 点 tab | `showTab()` 只 toggle `on` class，不重建 DOM |
| 记住上次分页 | `localStorage['triradio_tab']` |
| 首次打开 | 按 `/api/status` 的 `mode` 自动落在 FM / AM / 网络页（`s_tabInit` 只跑一次，用户手动选过则优先） |
| 常驻切模式 | `goMode()` 发 `mode` 命令并同步跳到对应分页 |
| 无声排查 | `goSet()` 跳设置页并滚到音频急救卡 |

#### 离线预览

`gen_preview.py` 除原有的「后台 WEB 控制台」截图（默认定格 FM 调频页），另生成 **`TriRadio-S3_WEB后台_四页全览.png`**：把四个 pane 同时展开并加页标题，方便逐页核对卡片没有漏。UI 总览也新增 §8.55 说明块与四页小样。

#### 没动什么

**固件侧一行未改**：`statusbar.h` 三色呼吸、`screen_sleep.*` 息屏、`ui.cpp` 屏上 UI、`web.cpp /api/status`、`app_state.cpp` 命令表、`config.h`、字库与 `lv_conf.h` 全部原样。本轮只重排 `web_page.h` 的 HTML + 少量页面内 JS（新增分页函数），`gen_preview.py` 只加预览产物。

#### 具体文件

| 文件 | 内容 |
|---|---|
| `web_page.h` | 四 tab / 四 pane / 常驻区 / 折叠说明 / 分页 JS |
| `tools/gen_preview.py` | §8.55 说明块 + 四页全览 HTML/PNG |
| `preview/` | 新增 `后台WEB控制台_四页全览.html` / `.png`，重建其余四张 |
| `tools/check_font.py` | 新增 4 项接线断言 |
| `_check/test_web_tabs.cpp` | **新增**：DOM 结构、id 唯一、命令零丢失、分页逻辑、预览与文档静态核对 |
| 其余 `_check/test_*.cpp` | 版本断言同步 |
| `README.md` / `修复说明.txt` | §8.55 |

#### 验证

- 新增 `_check/test_web_tabs.cpp` **33 项断言全过**：四个 tab / pane、81 个 id 唯一且关键 id 逐个恰好一次、四页卡片归类、常驻区在 pane 外、12 段折叠、5 个分页函数、命令与接口零丢失、预览与文档接线
- `check_font.py` **82 项全过**（无新增屏上汉字，字库零缺字）；17 套 PC 功能回归共 **921 项断言**、20 个编译单元语法预检全通过
- WEB 预览重建并目检：默认 FM 调频页状态卡 / 快捷控制常驻，四页全览逐页带标题

> 沙盒无实屏，**未替你烧录实测**。烧完在浏览器打开设备地址，点四个 tab 看各自卡片；切到 AM 页时状态卡仍在顶部每秒刷新；点「切到网络电台」应同时发命令并跳页；刷新页面应回到上次分页。


### 8.56 后台 WEB 改用用户模板 · 七页对应屏幕侧功能

实机要求：

> WEB后台用这个模板，对应屏幕侧功能

用户附了 `WEB控制台_离线演示.html`（另一套固件的离线演示页）。**版式照用，接口不照抄**。

#### 沿用模板的部分

| 模板元素 | 保留 |
|---|---|
| `header` + `nav`（7 个按钮）+ `main > section` | ✅ |
| `.card` / `.row` / `table` 可编辑单元格 | ✅ |
| `.drop` 拖拽 .csv + `FileReader` | ✅ |
| `#msg` toast、`kbd`、`.tag`、`.muted` | ✅ |
| 配色变量 | ✅ 主色换成工程青 `#25d0d8`（原模板 `#25d0ff`） |

另在 `header` 加一条**常驻状态行 `#hstate`**：模式 / 频率 / 音量 / 电池 / WiFi / 图标动效 / 息屏 / 时钟每秒刷新，切到任何一页都不丢状态（保留 §8.55 的优点）。

#### 七页 ↔ 屏幕侧功能

| 分页 | 对应屏上 | 真实接口 |
|---|---|---|
| **状态** | 三模式主屏 + 状态栏 | `/api/status`（每秒）、`/api/cmd`（mode/freq/vol/mute/seek/band/toggle/prev/next/boot）、`/api/audio`、`/api/tefdiag` |
| **记忆频率** | FM 页预置台（§8.33）：A 单击切存台 / 长按全局搜台 | `/api/fm/presets|info|export|import|add|rename|setfreq|remove|clear|scan`、`cmd('fmscan')`/`cmd('fmthr')` |
| **网络电台** | 网络电台页 | `/api/stations|info|export|import|add|remove|clear`、`cmd('play')` |
| **设置** | 屏上设置页 | `/api/settings`（bright/fmstep/amstep/enca/encb/wifimode/tz/web/batdiv/batcal）、`cmd('volcurve')`/`cmd('voltrim')`/`cmd('ammenu')` |
| **WiFi 配网** | 状态栏 WiFi 图标 / 热点三色呼吸（§8.54） | `/api/wifi/scan`、`/api/wifi/save`、`cmd('wifimode')`/`cmd('wifiretry')`/`cmd('wifitx')` |
| **定时** | 屏上设置页第 4 行「息屏时间」（§8.53） | `cmd('scrtim')`/`screenoff`/`screenwake`/`scrget` |
| **关于** | 屏上手势 / 链路 / 版本背景 | 静态说明 + 真实 API 速查 |

#### 演示模板里「不接」的东西

演示模板是另一套固件，下列路由 / 控件在本工程**都不存在**，一律不摆假接口：

`state` / `set` / `presets.csv` / `stations.csv` / `stations/upload` / `timer` / `reboot` / `wifi/wake` / `presets/del` / `stations/del` / **屏幕旋转** / `page=` / **定时休眠** / **定时广播**。

对应处理：

- **FM CSV**：模板是 `name,band,freq_khz` 三列 + 19 个 band 选项；本工程是 `freq,name` 两列（MHz 十进制，兼容 kHz 整数），屏上没有 19 段 band 表 → 改成两列 + 台名/频率可编辑，AM 17 段列表另放设置页 `ammenu`。
- **覆盖导入**：模板一个 `stations/upload?mode=replace` 搞定；本工程没有该路由 → 先 `POST /api/stations/clear` 再 `POST /api/stations/import`，两步都是真实接口，页内写明。
- **定时页**：屏上当前只有「息屏时间」6 档（0/15/30/60/120/300 秒），所以该页只摆 `scrtim / screenoff / screenwake / scrget`；**定时休眠 / 定时广播明写「屏上没有这两项功能，不摆假控件、不接假接口」**，不伪造。
- **屏幕旋转 / 页面参数**：换成三模式切换、RDS 占位开关、AM 波段快切等屏上真实存在的控件。

#### 屏上功能一个没丢

§8.45 音频急救（`audiofix` / `/api/audio`）、§8.46 电池分压校准、§8.47 出厂默认、§8.48 彩色图标、§8.49 呼吸、§8.50 RDS 完整 6 字（`rdswait`）、§8.51 频段列表 / A 正向、§8.52 徽章同色、§8.53 息屏、§8.54 三色呼吸、§8.31/§8.42 稳定性诊断、音量曲线与 FM 衰减——全部挪到对应分页，命令与接口原样。

#### 交互与预览

- `showPage(n)` 只 toggle `on` class，`localStorage['triradio_page']` 记住上次分页。
- `load()` 每秒拉 `/api/status`，`loadLists()` 每 3 秒拉预置台 / 电台表 / `/api/settings`；隐藏 section 里的元素照样被赋值，不报 null。
- `gen_preview.py` 的 MOCK 重写：按真实路由精确分派，补 `text()/blob()` 让导出 CSV、载入清单、拖拽导入都有演示数据；`SETTINGS` / `FM_CSV` / `STATIONS_CSV` 三份演示数据。
- 新增 **`TriRadio-S3_WEB后台_七页全览.png`**：给 `<body>` 挂 `.allpage` class，7 个 section 同时展开并加 `data-title` 页标题，逐页核对没漏卡。UI 总览新增 §8.56 说明块。

#### 没动什么

**固件逻辑一行未改**：`web_page.h` 是本轮唯一必须覆盖的文件。`statusbar.h` 三色呼吸、`screen_sleep.*` 息屏、`ui.cpp` 屏上 UI、`web.cpp` 路由与 `/api/status`、`app_state.cpp` 命令表、`config.h`、字库与 `lv_conf.h` 全部原样。

#### 具体文件

| 文件 | 内容 |
|---|---|
| `web_page.h` | 模板 CSS/HTML + 7 页真实功能 + 全量真实 API JS |
| `tools/gen_preview.py` | MOCK 重写 + §8.56 说明块 + 七页全览 |
| `preview/` | 新增 `后台WEB控制台_七页全览.html` / `.png`，重建其余 |
| `tools/check_font.py` | §8.55 断言换成 §8.56（模板结构 / 真接口 / 假接口零 / 屏上命令） |
| `_check/test_web_tabs.cpp` | **重写**为模板版回归 |
| 其余 `_check/test_*.cpp` | 版本断言同步 |
| `README.md` / `修复说明.txt` | §8.56 |

#### 验证

- `_check/test_web_tabs.cpp` **34 项断言全过**：模板骨架、7 nav/7 section、96 个 id 唯一、23 个真实路由全覆盖、12 个演示假接口零接入、七页功能对应、常驻状态行、42 组屏上命令保留、预览与文档接线、固件零改动。
- `check_font.py` **85 项全过**；17 套 PC 功能回归共 **922 项断言**、20 个编译单元语法预检全通过。
- WEB 预览重建并目检：默认状态页常驻条 / 7 个 nav 正常，七页全览逐页带标题。

> 沙盒无实屏，**未替你烧录实测**。烧完浏览器打开设备地址，点 7 个 tab 看各自卡片；切页时 header 状态仍每秒刷新；「覆盖导入」会先清空再导入；定时页只有息屏 6 档；刷新页面应回到上次分页。


### 8.57 出厂默认网络电台清单 = 用户导入的 48 台

实机要求：

> 将导入设置为默认网络电台列表

用户附 `RadioS3_stations.csv`，内容与之前串口日志 `[NET] 节目表 48 台 · 3317/30720 字节` **完全一致**——说明设备里已经导入过这份清单，现在要它成为**出厂默认**，而不是旧版 8 台 SomaFM 示例。

#### 输入清洗

用户文件本身就是标准两列 CSV（`名称,URL` 表头 + 48 行 `台名,URL`），无需拆行合并：

| 项 | 值 |
|---|---|
| 表头 | `名称,URL` → 归一成固件标准 `name,url`（`is_header()` 也认「名称」，两者都可） |
| 台数 | **48**（一行不删、一台不增、不按 URL 去重） |
| 规范 CSV | **3317 字节 / 30720 上限**（CRLF、UTF-8 无 BOM） |
| 流类型 | 37 条 `.m3u8`（HLS）+ 11 条 MP3 / 直链；34 条 `https`、14 条 `http` |
| 特殊 URL | `经典音乐广播` 带 `?wsSession=…&wsIPSercert=…` 共 149 字节；`大猫*台` 为 `IP:端口` 直链；央视/卫视伴音为 `piccpndali.v.myalicdn.com` |

全部原样收进 `DEFAULT_CSV`：无逗号/引号/反斜杠，不需要 CSV 转义；URL 里的 `&`、`?`、端口冒号在 C 字符串里都合法。

#### 改了什么

- **`stations.cpp`**：`DEFAULT_CSV` 由 8 台 SomaFM 换成这 48 台；注释、开机 `stations_init()` 分支说明同步。
- **`stations.h` / `app_state.cpp` / README 历史段落**：所有「默认 8 台 / 8 台 SomaFM 示例」措辞统一成「默认 48 台清单（§8.57）」。
- **新增 `RadioS3_stations.csv`**（工程根 + 交付根各一份）：规范 `name,url` CRLF 文件，可直接拿去 WEB 后台「选择文件 / 拖拽」导入，也与 `/api/stations/export` 输出**逐字节一致**（回归里加了断言）。
- **`web_page.h`**：网络电台页写明出厂默认 48 台 / 3317 字节；「下载模板」示例换成本清单前 2 台，不再用 `stream.example.org` 假地址。
- **`tools/gen_preview.py`**：离线 MOCK 的 8 台 SomaFM 换成真实 48 台，`STINFO` / `STRESULT` / `/api/audio` 的台数与字节同步成 48 / 3317；WEB 后台预览里的电台表就是这份清单。
- **字库零改动**：48 个台名共 101 个汉字，全部已在 4010 字形的 `misans_16.c`（GB2312 一级超集）内，`check_font.py` 新增断言逐字核对；`DEFAULT_CSV` 进 `.rodata` 约 +3.2 KB Flash，对 4bpp 瘦身版的约 93% 没有实质影响。

#### ★三条语义务必保留★

1. **只在「文件系统与旧 NVS 都无任何记录」的首次开机载入**，且**不写盘**（等用户第一次改动才落盘）。
2. **已经导入过列表的设备开机读文件优先**——你这台设备里已经是 48 台 / 3317 字节，升级后**不会被默认表覆盖，也不会重复**；老设备里的旧 NVS 列表照常自动迁移到文件。
3. **一键清除后重启仍是 0 台**，不会又冒出默认 48 台（空 CSV 也会写成文件，`s_initialized` 为 true）。损坏文件安全回退时回退到的是**新 48 台清单**，不是旧 8 台。

#### 两点实机提醒

- `.m3u8` 是 HLS，ESP32-audioI2S 能否解码取决于库版本与分片格式；**HLS 通常不发 ICY/ID3 元数据**，所以 StreamTitle 行会停在占位，这是流本身特性不是固件 bug（§8.27 已有 `icytest` / `icydiag` 可判别）。
- `经典音乐广播` 那条 URL 里的 `wsSession` / `wsIPSercert` 像**时效 token**，过期后该台会连不上；另几条 `IP:端口` 直链也可能随服务端变动失效，届时在 WEB 后台直接改 URL 即可，不影响其它 47 台。

#### 具体文件

| 文件 | 内容 |
|---|---|
| `stations.cpp` | `DEFAULT_CSV` 换成 48 台 + 注释 |
| `stations.h` / `app_state.cpp` | 注释同步 |
| `RadioS3_stations.csv` | **新增**规范 CSV（可直接导入） |
| `web_page.h` | 默认清单说明 + 模板示例 |
| `tools/gen_preview.py` | MOCK 48 台 + §8.57 说明块 |
| `preview/` | 重建 4 个 WEB 预览与 UI 总览 |
| `tools/check_font.py` | 追加 §8.57 断言（汉字零缺字 / 48 台 / 3317 B / 文件接线） |
| `_check/test_stations.cpp` | 默认表断言重写并新增 9 项 |
| `_check/test_web_tabs.cpp` | 追加默认清单接线断言 |
| 其余 `_check/test_*.cpp` | 版本断言同步 |
| `README.md` / `修复说明.txt` / `升级自检报告.txt` | §8.57 |

#### 验证

- `test_stations.cpp` **54 项全过**（原 45 项 + 新增 9 项）：默认 48 台、首台「古典音乐」/ 末台「耳朵的旅行」、HLS + https、149 字节长 query、IP:端口直链、3317 字节、导出与随附 CSV 逐字节一致、清除后重启仍 0 台、损坏回退新 48 台。
- 17 套 PC 回归共 **932 项断言**、20 个编译单元语法预检、字库 **96 项**全过。
- 干净沙盒升级模拟（§8.56 基线 → 只覆盖补丁）关键文件逐字节一致、全套回归照过。
- WEB / 屏上预览重建并目检：后台电台表 48 行、`scount` 显示 48 台、状态卡 3317 字节。

> 沙盒无 ESP32 工具链与实屏，**未替你烧录实测**。烧完看串口 `[NET] 节目表 48 台 · 3317/30720 字节 · 介质 …`；全新设备（擦过 Flash/NVS+FS）首开就是这个数，你这台已导入过的设备应仍是原来的 48 台、不会变多。WEB 后台导出 CSV 与随附文件逐字节一致。


### 8.58 热点模式只发射热点（纯 AP 配网）

实机要求：

> 热点模式只发射热点AP模式进入配网状态

#### 旧行为与真因

`WIFI_AP` 策略在 §8.31 用的是 **`WIFI_AP_STA` 双模**：一边 `softAP()` 发 `SZ_Radio` 热点，一边用 NVS 里已存的凭据 `WiFi.begin()` 连外部路由器，还要「先连 STA、连上后按 `WiFi.channel()` 同信道放热点」。配网状态下设备其实一直在尝试连别的 WiFi，带来四个和「专心配网」相悖的表现：

| 现象 | 原因 |
|---|---|
| 手机连着热点却偶尔掉线 | AP 与 STA 共用一个射频，STA 连到别的信道时 AP 被强制跟着切 |
| 状态栏 WiFi 图标在热点态变常亮 | AP+STA 下 STA 连上了家里路由器，`connected=true` 压过呼吸态 |
| 屏上 IP 行可能显示外部路由器地址 | `wifi_mgr_ip()` 在 `s_ap` 为真时返回 `softAPIP()`，但双模下状态语义混乱 |
| 掉线 / 重连计数在配网时仍增长 | 连接状态机、看门狗、SNTP 对时全程在跑 |

§8.31 的 STA-first / 8s 兜底只是缓解同信道冲突，**没有改变「配网时还在连外部 WiFi」这个语义**。

#### 新行为（仅 `WIFI_AP` 策略）

| 项 | 旧 | 新（§8.58） |
|---|---|---|
| WiFi mode | `WIFI_AP_STA` | **`WIFI_MODE_AP`（纯 AP）** |
| STA 接口 | 启用 + `WiFi.begin()` | **完全关闭、零 `begin()`** |
| 连接状态机 | 去抖 / 重连 / 看门狗 / 对时全跑 | **整段跳过**（`s_connected` 恒 false） |
| AP 信道 | `WiFi.channel()` 跟随 STA | **固定 `AP_CHANNEL = 1`** |
| 热点启动时机 | 等 STA 连上 / 8s 兜底 | **开机立即发射** |
| 状态栏图标 | 可能常亮 | **恒三色呼吸**（§8.54） |
| 屏上 IP | 可能混入外部地址 | **恒 `192.168.4.1`** |
| mDNS | STA 连上分支 / AP 分支两处 | **AP 起来即启**，配网态 `sziradio-s3.local` 可解析 |
| 保存凭据 | 立刻 `begin()` 新 SSID | **只写 NVS**，切「保持/收音」后才连接 |
| 「立即重连」 | 可用 | **明确返回 false**（没有 STA 可重连） |

`WIFI_KEEP` / `WIFI_RADIO` 仍是**纯 `WIFI_MODE_STA`**，绝不发射热点；§8.31 的全部 STA 稳定性逻辑在这两种策略下原样保留。

#### ★一个真实的坑：不能写 `WiFi.mode(WIFI_AP)`★

`config.h` 里 `enum WifiMode { WIFI_RADIO=0, WIFI_KEEP=1, WIFI_AP=2 }` 已有**同名枚举符** `WIFI_AP`（这是策略，不是接口模式），而 arduino-esp32 的 `wifi_mode_t` 枚举值是 `WIFI_MODE_AP`（也是 2）。写 `WiFi.mode(WIFI_AP)` 类型不对且极易混淆；PC 桩也刻意**不定义** `WIFI_AP` 宏以免污染策略枚举。全工程一律用 **`WIFI_MODE_AP`**（真机由 `<esp_wifi.h>` 提供枚举、PC 桩由 `_check/stubs/WiFi.h` 提供等价数值），`wifi_mgr.h` 里**故意不补宏定义**，否则后续 include 的枚举声明会被替换成整数字面量。

#### 扫描附近信号：唯一短暂 APSTA 窗口

配网页还要能「搜索附近网络」，而 ESP-IDF 的 `esp_wifi_scan_start()` 需要 STA 接收接口。做法是扫描时临时 `WiFi.mode(WIFI_MODE_APSTA)`：

- ★**绝不 `WiFi.begin()`、不连接、不发射**★，STA 只做接收扫描；
- 热点继续在 `AP_CHANNEL` 发射，扫完 `scanDelete()` 后**立刻恢复 `WIFI_MODE_AP`**；
- `s_apOnly` 全程保持 true，`wifi_mgr_loop()` 仍早退，不会被扫描带进连接状态机；
- 屏上「WiFi 配网」扫描列表与 WEB `/api/wifi/scan` 都照常可用。

这是整机唯一出现 `APSTA` 的时刻，稳态始终「只发射热点」。

#### 切进 / 切出配网（不整栈重建）

`wifi_mgr_set_mode()` 现在比较的是**接口形态** `s_apOnly`：

- **进 `WIFI_AP`**：`WiFi.disconnect(false)` 停 STA（不擦 NVS 凭据）→ `WIFI_MODE_AP` → 立即 `start_softap(AP_CHANNEL)` → STA 状态量清零、`s_nextRetryAt=0`。**mDNS 与 WEB 不重启**，正在配网的手机不掉线。
- **出 `WIFI_AP`**：`softAPdisconnect(true)` 关热点 → `WIFI_MODE_STA` → 若已存凭据则 `WiFi.begin(ssid,pass)` 并给 15s 首次超时 → 给 1.5s 状态宽限。
- `KEEP ↔ RADIO` 形态都是纯 STA，不重建任何接口，只重算低噪声 TX/beacon。

#### 保存配网的语义（WEB 已同步）

```
手机连 SZ_Radio（免密码）→ http://192.168.4.1 → WiFi 配网页
  → 扫描 / 输入 SSID + 密码 → 选连接策略
  → 「保持 / 收音」：保存 NVS → 关热点 → 启 STA → 连新 WiFi
    （页面会随热点关闭而断开，请用外部 WiFi 下 http://sziradio-s3.local/ 重开）
  → 「热点」：只保存 NVS，仍留在纯 AP 配网态，不连接
```

`/api/wifi/save` 现在回显 `apOnly / ifMode / note`；WEB 的 `saveWifi()` 按 `j.apOnly` 区分「仍留在配网态」与「正在重连」，不再误导。屏上设置页 WiFi 模式行也直接显示 **`热点·纯AP`**。

#### 屏上 / 网络电台的预期表现

- 状态栏 WiFi 图标在热点态**恒三色呼吸**（`connected` 恒 false），切到「保持/收音」并连上外部 WiFi 才常亮跟随徽章色；
- 屏上 IP 行恒 `192.168.4.1`；
- **纯 AP 配网态没有外网**，网络电台会停在「等待 WiFi」/ 重连退避，这是预期不是 bug；切回「保持」后 §8.42 的流韧性看门狗会立即续播；
- 电池、息屏、FM 搜台、AM 频段列表、音量曲线、StreamTitle 左滚全部不受影响。

#### 具体文件

| 文件 | 内容 |
|---|---|
| `wifi_mgr.cpp` | **核心**：纯 AP 分支、`s_apOnly`、删 STA-first / 8s 兜底、进出切换、保存语义、扫描临时 APSTA、getter |
| `wifi_mgr.h` | 策略注释、接口形态 getter、禁止 `WIFI_MODE_AP` 宏的由来 |
| `config.h` | 新增 `AP_CHANNEL 1`；`WIFI_AP_FALLBACK_MS` 标注为历史常量 |
| `web.cpp` | `/api/status` 新增 `wifiApOnly / wifiApActive / wifiIfMode / wifiApChannel`；`/api/wifi/save` 回显 `apOnly / ifMode / note` |
| `web_page.h` | 配网页写明纯 AP 语义、接口形态行、保存提示按 `apOnly` 分档、状态卡每秒回显 |
| `ui.cpp` | 设置页 WiFi 模式行 `热点·纯AP`；状态栏注释同步 |
| `statusbar.h` | §8.49 / §8.54 注释同步（**函数逻辑一行未改**，97 项断言照旧） |
| `_check/stubs/WiFi.h` | `WIFI_MODE_*` 数值、`modeCalls / apstaCalls / apDisconnectCalls` 探针 |
| `_check/test_ap.cpp`、`_check/test_wifi_stability.cpp` | 重写为纯 AP 语义并新增断言 |
| `preview/`、`tools/gen_preview.py`、`tools/check_font.py` | 说明块 / MOCK / 字库零缺字断言 |
| `README.md` / `修复说明.txt` / `升级自检报告.txt` | §8.58 |

**字库零改动**：本轮新增中文（纯 / 模式 / 接口 / 形态 / 配网 / 扫描 / 临时 / 恢复 / 稳态 等）全部已在 4010 字形的 GB2312 一级超集内，`check_font.py` 逐字核对。`lv_conf.h`、三份字库、分区表、屏上布局坐标全部未动。

#### 验证

- `test_ap.cpp` **65 项全过**（含 `WiFi.mode(WIFI_MODE_AP)`、零 `begin()`、固定 `AP_CHANNEL`、扫描后恢复纯 AP、切回保持才 `begin()` 新凭据、`force_reconnect` 拒绝 / 恢复）；
- `test_wifi_stability.cpp` **98 项全过**（含纯 AP 下 60s 零 begin / 零重连 / 零掉线 / 不对时、进纯 AP 必须停 STA、保存零 begin、§8.31 的 TX 保底与去抖/退避全部不回归）；
- 17 套 PC 回归共 **987 项断言**、20 个编译单元语法预检、字库 **105 项**全过；
- 干净沙盒升级模拟（§8.57 基线 → 只覆盖补丁）关键文件逐字节一致、全套回归照过。

> 沙盒无 ESP32 工具链与实屏，**未替你烧录实测**。烧完按 `修复说明.txt` 走：切热点 → 手机搜 `SZ_Radio` 免密码直连 → 串口看 `[WiFi] 启动 … ★纯 AP 配网★（STA 关闭 …）` → 状态栏恒三色呼吸、屏上 IP `192.168.4.1` → 保存凭据并把策略切「保持」→ 热点消失、连上新 WiFi、状态栏常亮。

---


### 8.59 WEB 后台浏览器流媒体播放（手机 / 电脑也能听）

实机要求：

> web后台增加播放流媒体功能，也能在手机和电脑上播放网络电台的内容

#### 结论先说

在 WEB 后台 **p2「网络电台」页新增 HTML5 播放器**，点「▶ 浏览器」后**手机 / 电脑的浏览器直接连清单里的真实流 URL**，声音从手机 / 电脑的扬声器或耳机出来。它与原有的「设备喇叭播放」是**两条独立链路**，可同时开、各听各的。

| | 设备播放（原有） | 浏览器播放（§8.59 新增） |
|---|---|---|
| 入口 | 表格「▶ 设备」/ `cmd('play', N)` | 表格「▶ 浏览器」/ `playWeb(i)` |
| 走的接口 | `GET /api/cmd?cmd=play&val=N` | **无新接口**，用 `/api/stations` 已返回的 `url` |
| 谁连上游 | ESP32（WiFi STA） | **手机 / 电脑浏览器自己** |
| 解码 / 出声 | ESP32-audioI2S → I2S → CS4345 → 功放 → 喇叭 | 浏览器 → 本机扬声器 / 耳机 |
| 占用设备资源 | MCU / PSRAM / I2S / WiFi | **零**（不碰 ESP32） |
| 影响每秒状态刷新 | 会 | **不会** |

#### ★为什么不做「设备中转 / 流代理」★

最直觉的做法是让 ESP32 把上游流拉下来、由 `/api/stream` 转给浏览器，这样同源、无 CORS。本工程**明确不做**，两条硬理由：

1. **Arduino `WebServer` 是同步阻塞模型**。`server.handleClient()` 跑在 `loop()` 里，一个 handler 里做长连接 `client.write()` 会把整个 loop 卡住 —— LVGL 刷新、双 EC11 编码器、屏幕息屏计时、`/api/status` 每秒刷新全部停摆。要绕开就得换 `ESPAsyncWebServer`，那是引入新依赖、改动远超本轮范围。
2. **§8.58 纯 AP 配网态下设备自己没有外网**（STA 接口关闭），代理也拉不到第三方流；手机连着 `SZ_Radio` 热点同样上不了网。这个场景做代理并不能让浏览器播出来。

浏览器直连是**唯一不增加 MCU 负担、音质无损、手机 / 电脑通用**的方案。代价是 HLS 在桌面浏览器受 CORS 限制，下面如实说明并给出兜底。

#### 流类型自动分流（48 台实测）

`/*@PURE-START*/ … /*@PURE-END*/` 里是 4 个无 DOM 依赖的纯函数（`isHlsUrl` / `isHttpUrl` / `streamKind` / `browserPlayMode`），Node.js 可直接 `vm` 执行回归：

| 类型 | 台数 | 浏览器播放方式 |
|---|---|---|
| MP3 / ICY / 直链 | **11** | HTML5 `<audio src>` 直接播，不需要任何脚本 |
| HLS `.m3u8` | **37** | iOS / macOS Safari：`canPlayType('application/vnd.apple.mpegurl')` → 原生播；桌面 Chrome / Edge / Firefox：自动加载 `hls.js@1.5.20`（jsDelivr CDN）走 MSE |

- 「经典音乐广播」那条 `…/playlist.m3u8?wsSession=…&wsIPSercert=…` 共 149 字节，`/\.m3u8(?:[?#]|$)/` 仍能正确判成 HLS，query 不干扰；
- `IP:端口` 直链、`https` 的央视 / 卫视伴音全部原样透传，不做去重、不改写；
- 后台页面本身是 HTTP，加载 http / https 流都不构成混合内容问题。

判定矩阵：`MP3 → audio`、`HLS+Safari → native-hls`、`HLS+Hls → hlsjs`、`HLS+两者都无 → unsupported`（触发降级提示）、非 http(s) → `invalid`（不去连）。

#### 页面里有什么

- `<audio id="webAudio" controls playsinline>` —— 原生控件，移动端不强制全屏，自带播放 / 暂停 / 进度 / 音量；
- 当前台名 / 完整 URL / 流类型 / 状态条（就绪 → 准备中 → 缓冲 → ● 播放中 / ✕ 失败原因）；
- 「▶ 播放 / 继续」「◀ 上一台」「下一台 ▶」「■ 停止」「⟳ 同步到设备播放」；
- **浏览器音量滑块**，明确写着「只改浏览器音量，不改设备音量」；
- 「设备当前台（`netIndex`，0-based）」与「浏览器当前台」双行回显，表格里**蓝色行 = 浏览器台、紫色行 = 设备台**；
- header 常驻条每秒多一段 `♫ 浏览器 xxx`，切到别的分页也能看到播放器状态；
- 「⟳ 同步到设备」把浏览器当前台用真实的 `/api/cmd?cmd=play&val=N` 发给设备，两边听同一台。

#### ★必须如实告知的边界★

1. **CORS**：`<audio>` 媒体元素默认 `no-cors`，跨域 MP3 / ICY 可以播；但 **hls.js 走 XHR / fetch 拉 `.m3u8` 与 `.ts` 分片，会受上游 `Access-Control-Allow-Origin` 限制**。很多电台服务器不带头，桌面 Chrome 的 HLS 不保证可播 —— 失败时页面明确提示改点「▶ 设备」用喇叭听，绝不假装成功。
2. **§8.58 纯 AP 配网态**：手机连 `SZ_Radio` 热点、设备没外网，浏览器也连不到第三方流。请切到「保持」后在同一 WiFi 下用 `http://sziradio-s3.local/` 打开后台再播；配网态下请用「▶ 设备」听喇叭。
3. **ICY 非标准响应 / 证书 / 时效 token**：部分 Shoutcast 返回 `ICY 200 OK` 而非标准 HTTP 状态行，浏览器可能拒绝；`wsSession` 这类 token 过期后该台连不上。页面捕获 `play()` 拒绝与 `error` 事件给具体原因，WEB 里直接改 URL 即可，不影响其它 47 台。
4. **HLS 通常不发 ICY / ID3 元数据**，浏览器播放器显示台名而非曲目名（设备侧 §8.27 的 StreamTitle 逻辑完全不受影响）。
5. **两条链路可同时播**，会听到两份声音；只想听一处就停掉另一条。浏览器音量与设备音量互不相干。

#### 零新增固件路由

`web.cpp` 的 `server.on(` 仍是 **25 个**（§8.58 基线），`wifi_mgr.cpp` / `stations.cpp` / `ui.cpp` / `app_state.cpp` / 三份字库 / `lv_conf.h` / 分区表 / 屏上布局坐标**一行未改**。播放器只消费现有 `/api/stations` 的 `url` 字段；设备播放仍走现有 `/api/cmd?cmd=play`。页面里没有任何「流转发 / 代理」端点，延续 §8.56 起「不接假接口」的纪律。

> **只覆盖 `web_page.h` 一个文件重新编译即可生效**，和 §8.56 一样是零固件逻辑改动的轻量轮次。

#### 具体文件

| 文件 | 内容 |
|---|---|
| `web_page.h` | **唯一必须覆盖的文件**：播放器 CSS / p2 卡片 / 双按钮表格 / 纯函数 / 播放与降级逻辑 / header 指示 / p6 说明 |
| `_check/test_web_stream.js` | **新增**：Node.js 真实执行 36 项（纯函数分流、判定矩阵、零假接口、边界文案） |
| `_check/check.sh` | 新增 `[3/3]` 段跑 Node 回归（用相对脚本目录，升级目录也能跑） |
| `_check/test_web_tabs.cpp` | 追加 §8.59 接线断言 |
| `tools/check_font.py` | 追加 §8.59 断言 + 全工程源码汉字零缺字 |
| `tools/gen_preview.py` / `preview/` | §8.59 说明块、离线播放器演示态、4 个预览重建 |
| `README.md` / `修复说明.txt` / `升级自检报告.txt` | §8.59 |

**字库零改动**：新增中文（浏览器 / 流媒体 / 扬声器 / 耳机 / 降级 / 跨域 / 缓冲 / 暂停 等）全部已在 4010 字形的 GB2312 一级超集内，逐字核对零缺字。

#### 验证

- `test_web_stream.js` **36 项全过**（Node.js `vm` 真实调用纯函数，不是字符串匹配）：48 台自动分流 37 HLS / 11 直链、带 query 长 URL 判定、播放方式 5 种分支、零流转发假接口、`web.cpp` 路由数仍 25、边界文案齐全；
- 17 套 C++ 回归共 **996 项断言**、Node.js 播放器回归 **36 项**、20 个编译单元语法预检、字库 **115 项**全过；
- 干净沙盒升级模拟（§8.58 基线 → 只覆盖 `web_page.h`）关键文件逐字节一致、全套回归照过。

> 沙盒无 ESP32 工具链与实屏，**未替你烧录实测**。烧完在手机 / 电脑浏览器打开 `http://sziradio-s3.local/`（配网态 `http://192.168.4.1`，但配网态无外网播不了第三方流）→ p2「网络电台」→ 点任意一行的「▶ 浏览器」→ 本机扬声器出声；点「▶ 设备」则设备喇叭出声；「⟳ 同步到设备」让两边听同一台。

---

### 8.60 屏幕侧亮度 15–100% / 设置页「休眠时间」/ WEB 休眠选项 / 定时广播

用户一次提了四件事：

> 屏幕侧，设置页面亮度最低15%-100%，把WiFi配网 改成 休眠时间，WEB后台增加休眠选项，定时页面增加定时广播设置，可以定时电台频率，网络电台的节目

本版在**纯 §8.59 基线**上落地（上一轮用户已明确「全部回滚到 8.59」，本轮不恢复 WebDAV / NAS 音乐，也不带回 §8.61~§8.67 的任何东西）。

#### ① 亮度 15%–100%

新增 `BRIGHTNESS_MIN 15`（`BRIGHTNESS_MAX` 仍是 100）。**单一钳位源**放在 `settings_set_brightness()`，屏上旋钮（步长 5）、WEB 滑杆 `min=15`、`bright` 命令、`/api/settings` 以及老设备 NVS 里可能存的 0 / 5 / 10，全部走同一函数：低于 15 自动归 15，高于 100 归 100。`settings_apply()` 在息屏/休眠态只更新 `cfg`，不点亮黑屏。默认仍是 25%，不改听感、不改背光 PWM 映射。

#### ② 设置页第 8 行：「WiFi 配网」→「休眠时间」

10 行坐标、字体、颜色一个像素没动，只把第 8 行（索引 7）换成「休眠时间」，A / B 旋转循环 6 档：**不休眠 / 15 秒 / 30 秒 / 1 / 2 / 5 分钟**，立即生效并写 NVS 键 `slptim`。默认 0 = 不休眠，老设备没有该键也自动 0 —— 升级后行为与旧版一致，不会「烧完莫名停播」。

**屏上 WiFi 扫描功能没丢**：设置页第 8 行让位后，`ui_open_scan()` 由 `wifiscan` 命令（新增 `ui_settings_open_scan()`）与 WEB「WiFi 配网」页的「扫描附近信号」按钮触发，扫描浮层、6 行列表、提示文案全部原样。

#### ③ 「息屏」与「休眠」的分工

| | 息屏（§8.53） | 休眠（本版） |
|---|---|---|
| 背光 | 写 0 | 写 0（复用息屏状态机） |
| 声音 | **照常播** | **停**：网络流 `net_audio_stop()` + TEF `soft mute` |
| WiFi / RTC / LVGL / WEB | 全保持 | **全保持** |
| 唤醒 | 任意输入 / `screenwake` | 任意输入 / `sleepwake` / **定时广播到点** |

**为什么不用 `esp_deep_sleep` / `esp_light_sleep`**：硬件休眠会丢 RAM、断 WiFi、要重初始化 SPI / LVGL / I2S，定时广播（RTC 到点自动切台播放）就做不到了。这里是**软休眠**——省的是声音、背光与网络带宽，状态全在，唤醒 / 闹钟零延迟。第一下按键或旋钮**只唤醒、不执行原本动作**（`encoder.cpp` 里休眠输入门优先于独立息屏门），防黑屏误切台 / 误静音；按住期间持续算活动，长按 20 秒也不会被 15 秒档误休眠。

`power_sleep.h/.cpp`：上半段纯函数（档位 / 到期 / 剩余 / 文案），下半段运行时状态机。`power_sleep_wake(bool resumePlay)` 的 `resumePlay=false` 专供定时广播：只亮屏、不恢复休眠前旧台，由广播自己切台，避免「先播旧台再播新台」两次连流。

#### ④ WEB 后台休眠选项

- **p3「设置」页**新增休眠卡片：6 档下拉 + 6 个快捷按钮 + `立即休眠 / 立即唤醒 / 读回 sleepget` + 状态 / 倒计时；亮度滑杆改 `min=15` 并写明范围。
- **p0 状态卡**新增「休眠时间 / 状态」行，header 常驻条新增休眠与定时广播两段，切页也不丢每秒刷新。
- `/api/status` 新增 `sleepSec / sleepLabel / sleepActive / sleepState / sleepIdleMs / sleepRemainMs` 与 `brightnessMin`。
- 命令：`slptim N` / `sleepnow` / `sleepwake` / `sleepget`。

#### ⑤ 定时广播（p5「定时」页）

演示模板里那个 `timer` 假路由**依旧没有接入**；本版用屏上 + 真实命令通道落地：

| 项 | 内容 |
|---|---|
| 启用 | 开关（默认关闭，配置保留） |
| 时间 | 每天 `HH:MM`（`input type=time`） |
| 音源 | **FM 调频**（频率）、**AM 调幅**（频率）、**网络电台**（节目下拉） |
| 频率 | FM 75.00–108.00 MHz，填 `98.50` 或 `98500` 都认；AM 100–30000 kHz（如 `900`） |
| 节目 | 下拉来自 `/api/stations` 真实 48 台清单，台号 1-based |
| 动作 | 到点 → 唤醒休眠（不恢复旧台）→ 切模式 → 调频或选台 → 开始播放 → 屏上弹通知 + 串口 `[BCAST]` |
| 持久化 | 独立 NVS 命名空间 `trbcast`，与 `Settings` / WebDAV 无关 |
| 命令 | `bcast 1 07:30 fm 98500` / `bcast 1 07:30 am 900` / `bcast 1 07:30 net 12` / `0` / `on`；`bcastoff / bcastget / bcasttest` |

`broadcast_timer.h/.cpp`：纯函数负责解析、频率/台号归一、**同一分钟只触发一次**（`day*1440+h*60+m` 作 key）、未对时不触发、文案；运行时只做切台/调频。`app_tick_1s()` 每秒把设备侧真实本地时间喂给判定，不另起定时器。

**三条如实边界**：

1. **依赖 RTC 对时**：§8.58 纯 AP 配网态（`WIFI_AP`）STA 关闭、不对时，定时广播**不会触发**，WEB 状态行显示「未对时」；请切「保持 / 收音」连 WiFi 完成 NTP。
2. **不强行改用户静音**：若设备处于静音，定时广播仍会切台但不出声（不会偷偷 `app_set_mute(false)` 写 NVS）。
3. **零新增路由**：全部走既有 `/api/cmd?cmd=…&val=…`，`server.on` 仍是 **25** 个；`val` 含空格与冒号，前端 `cmd()` 已用 `encodeURIComponent` 编码。

**没动**：默认 48 台清单、FM 75–108、AM 17 段列表（525–1605）、状态栏三色呼吸 / 徽章同色、息屏、GPIO45=LOW 四项出厂默认、音量听感曲线、七页 WEB 模板、§8.59 浏览器流媒体播放器（CDN hls.js）、FM/AM/网络播放判定、字库与 `lv_conf.h`。离线预览 MOCK 也同步：p3 休眠卡片、p5 定时广播表单可直接在浏览器里填→保存→看状态行变化。

#### 验证与覆盖

新增 `_check/test_power_sleep.cpp`（档位 / 到期 / 剩余 / 文案 / 亮度单一钳位 / 设置页第 8 行 / 输入门 / 零新增路由）、`_check/test_broadcast_timer.cpp`（解析矩阵 / 频率边界 / 台号归一 / 同分钟只一次 / 未对时不触发 / 文案 / 全链路接线）、`_check/test_bcast_form.py`（真实 Chromium：定时页表单保存、节目下拉、立即试播、关闭、休眠按钮、亮度下限、每秒刷新不覆盖编辑）。**19 套 C++ 回归**、Node 36 项、字库、`node --check`、20+ 编译单元语法预检、Playwright 交互回归全过。沙盒无 ESP32 工具链与实屏，**未替你烧录实测**。

⚠️ 本版**新增 4 个工程文件**：`power_sleep.h/.cpp`、`broadcast_timer.h/.cpp`。只挑文件覆盖时别漏（多个编译单元 include 头、链接还要两个 .cpp）；图省事直接用完整工程包。设备 NVS 里的 `trinas` 等遗留键值本版不读，无需清除。

烧完这样验：① 设置页转亮度，最低只能到 15%；② 第 8 行是「休眠时间」，转到 30 秒静置半分钟应停播 + 黑屏，按任意键立刻恢复且不会切台；③ WEB「设置」页点「立即休眠 / 立即唤醒」看状态卡；④「定时」页填 `07:30 / FM / 98.50` 保存，点「立即试播」应切到 FM 98.50 并弹通知；切「网络电台」音源时节目下拉应有 48 台。**若状态行显示「未对时」，先切「保持 / 收音」连 WiFi**，定时广播才会在到点触发。

---

### 8.61 内嵌 WEB 页与状态字段精简（只做精简，不改功能）

承 §8.60，本轮**不新增功能、不改任何屏上行为**，只把固件里最大的一块常量和几处冗余收一收。方向对应 Arduino 官方的 *Reduce the size and memory usage of your sketch*：**先砍 flash 里的静态字符串，再合并重复字段**，不动字库、分区表、PSRAM 与运行时堆。

| 文件 | 精简内容 | 体积 |
|---|---|---|
| `web_page.h` | 删空行与缩进、压缩 12 段超长说明、把历轮改动的长 `<details>` 收成一行摘要；**所有标签 / id / 命令 / 真实路由一字不删**；`levelinfo` 行改用 `volumeGain` | 72714 → **69874 B（−2840 B）** |
| `web.cpp` | `/api/status` 删掉 `netVolumeSteps`（与 `volumeGain` **恒同值**，见 §8.41），只留 `volumeGain`；每次状态响应少约 20 字节 | −89 B |
| `power_sleep.cpp` | 删未使用的静态变量 `s_resumeMuted`（休眠恢复只看 `app.muted`，不读快照） | −95 B |
| `preview/*` | 两个离线 HTML 与三张截图按新页面重建 | HTML 各 −2840 B |

**★真正省下的是 flash：−2840 B★**。`WEB_PAGE_HTML` 是 `static const char[]` PROGMEM 常量，字节数直接等价于固件占用；`web.cpp` / `power_sleep.cpp` 少的主要是注释与未引用变量，编译后不额外占 flash。运行时 RAM / 堆 / LVGL 对象数**没有变化**——本轮不碰字库（4010 字形）、不碰 48 台清单、不碰任何状态机。

**字段合并的接线闭合**：前端 `load()` 的「两条链路电平」行原本读 `j.netVolumeSteps`，现在读 `j.volumeGain`（同值），`gen_preview.py` 的 MOCK 里两个字段都还在但只消费 `volumeGain`，不存在断链；README §8.41 里关于 `netVolumeSteps` 的历史记录按惯例保留。

**功能锚点逐个核对仍在**：定时广播表单（`bcastSave` / `bcastNet` / `bcasttest`）、休眠卡片（`slptim` / `sleepnow` / `sleepwake`）、亮度滑杆 `min=15`、浏览器播放器（hls.js 分流）、`wifiscan`、七页 nav、118 个 id 无重复、`/api/cmd` 全部命令、25 个路由。**屏上设置页 / 状态栏 / 息屏 / 休眠 / 定时广播逻辑一行未改**。

#### 验证与覆盖

19 套 C++ 回归 **1088 项**、Node 36 项、字库 127 项（全工程源码汉字零缺字）、真实 Chromium 表单 18 项、`check.sh` 四段、`node --check`、18 个编译单元语法预检全过；从 §8.60 完整工程包覆盖本轮补丁的落位模拟逐字节一致、同数回归全过。沙盒无 ESP32 工具链与实屏，**未替你烧录实测**。

⚠️ 本轮**没有新增、没有删除工程文件**，只覆盖 6 个文件（`web_page.h` / `web.cpp` / `power_sleep.cpp` + 3 个预览产物），NVS 完全不动，从 §8.60 升级直接覆盖即可。

烧完这样验：浏览器打开后台，七页布局、定时广播表单、休眠按钮、亮度下限 15% 应与 §8.60 完全一致；`GET /api/status` 里不再有 `netVolumeSteps`，`volumeGain` 正常；状态卡「两条链路电平」仍显示「网络 gain X/100」而不是「—」。

---

### 8.62 WEB 后台网络电台列表收纳为 5 条

用户要求：

> WEB后台 网络电台列表 收纳为5条

截图里 47 台一次铺完太长，本版把 **p2「网络电台」页的清单默认收纳为 5 条**，其余一键展开。**纯前端显示过滤，固件 C++ / 路由 / 字库 / NVS / 屏上逻辑一行未动**。

| 项 | 行为 |
|---|---|
| 默认 | 只显示前 **5 条** + 1 行折叠提示「… 已收纳 43 台（第 6–48 台）」 |
| 控制条 | 「收纳为 5 条 · 另收纳 43 台」+「展开全部 48 台」按钮 |
| 展开 | 48 条全显示，末尾给「收起为 5 条」；控制条按钮同步切换 |
| 台数徽章 | 仍显示真实 **48 台**（不是 5） |
| 台号 | 显示的是**真实索引 +1**（1–5 / … / 48），不重新编号 |
| 状态 | `s_stExpanded` 只存在本次页面会话，刷新后回默认 5 条；**刻意不写 NVS**，不给设备加配置键 |

**★选中台不藏★**：当前设备台（`s_devIdx`，紫行）或浏览器台（`s_webIdx`，蓝行）若在第 6 台以后，会**额外自动出现在收纳视图里**并按真实台号排序。`/api/status` 台号变化时 `load()` 立刻重绘（不等 3 秒 `loadLists`），所以从屏上 / 命令换到第 20 台，收纳视图也能马上看到那一行，不会出现「正在播的那台被藏起来」。

**★纯显示过滤★**：只挑要渲染的真实索引数组，不改 `s_webList` 源数组。▶ 设备 / ▶ 浏览器 / 删除传的都是真实 `i`；节目表、CSV 导入导出、**定时广播节目下拉仍完整 48 台**、播放器上一台/下一台、蓝/紫行高全部不受影响。折叠提示行明确写出「播放 / 删除 / 导入导出仍对全部台生效」。台数 ≤5 时收纳不生效、全部显示；清单清空时返回空数组，不越界。

收纳判定抽成 `stVisibleIndices(n, expanded, webIdx, devIdx)` / `stFoldCount()` 纯函数放进 `PURE-START` 段，Node 可直接真实执行回归。

#### 验证与覆盖

Node 回归 **36 → 54 项**（新增 18 项：默认 5 条、展开全部、选中台额外可见、越界忽略、台数 ≤5 / 清空、收纳计数、真实索引接线、零源数组改动）；真实 Chromium 交互 **18 → 34 项**（新增 16 项：默认 6 行、折叠提示文案、台号 1–5、徽章仍 48 台、节目下拉仍 48 台、展开 49 行、表内按钮、第 20/38 台自动可见与高亮、跨过 3.3 秒轮询不被打回）。19 套 C++ 回归 **1088 项**逐套同数、字库 **1032 汉字零缺字**、`check.sh` 四段、`node --check`、120 个 DOM id 无重复、18 个编译单元语法预检全过。沙盒无 ESP32 工具链与实屏，**未替你烧录实测**。

⚠️ 本轮**无新增、无删除工程文件**，只覆盖 `web_page.h`、`tools/gen_preview.py`、`preview/*` 与 `_check` 两个测试脚本；从 §8.61 直接覆盖重新编译即可，NVS 完全不动。

烧完打开后台 p2 页：应只看到前 5 条 + 折叠提示，点「展开全部 48 台」看全表，再点「收起为 5 条」回去；从屏上切到第 20 台后，收纳视图里会自动多出第 20 台那一行（紫色 devrow）。

---

### 8.63 WEB 后台网络电台列表右边滚动条查看

用户要求：

> WEB后台 网络电台列表 右边滚动条查看

承 §8.62 的「默认收纳 5 条」。上一轮展开 48 台会把整页拉得很长，本版把 **p2 表格装进固定高度滚动容器，展开后用右侧滚动条查看全部台**，页面不再被撑长。**纯前端 CSS/JS，固件 C++ / 路由 / 字库 / NVS / 屏上逻辑一行未动**。

| 项 | 行为 |
|---|---|
| 容器 | `#stscroll` 包住整张表（含 `thead`），`max-height:360px; overflow-y:auto; overflow-x:hidden` |
| 滚动条 | 浏览器原生右侧滚动条 + 显式配色（`::-webkit-scrollbar` 10px / `scrollbar-width:thin` / `scrollbar-color`），暗色主题下看得见 |
| 表头 | `thead th{position:sticky;top:0}` 吸顶；容器内表格改 `border-collapse:separate` 保证 sticky 生效 |
| 默认 | 仍是 §8.62 收纳 5 条（容器内容少，**无滚动条**）；控制条主按钮改「滚动查看全部 48 台」 |
| 滚动视图 | 48 条全在容器内，右侧滚动条上下查看；末尾提示「已展开全部 48 台 · 右侧滚动条查看 · 收起为 5 条」 |
| 页面高度 | 展开不再整页拉长（实测预览只增高 79px，容器从收纳态自然长到 360px 封顶） |

**★选中台自动滚入视野★**：每行新增 `data-i` 真实索引，`stRevealRow(i)` 只改容器 `scrollTop`、**不动整页滚动**。点 ▶ 设备 / ▶ 浏览器、`/api/status` 台号变化（屏上换台）、`stToggleFold()` 展开时，都会把当前台那一行滚进可视区；展开时先回顶部，若有选中台再滚到它。蓝行（浏览器台）/ 紫行（设备台）配色不变，§8.62「收纳态选中台额外可见」也原样保留。

**与上轮收纳并存**：默认 5 条，点「滚动查看全部」进滚动视图，再点「收起为 5 条」回顶部且滚动条消失。台号、台数徽章（仍 48 台）、▶ 设备 / ▶ 浏览器 / 删除、节目表、CSV 导入导出、定时广播节目下拉（仍完整 48 台）全部保持真实全表语义。状态仍只在本次页面会话内，刷新回默认 5 条，不写 NVS。

#### 验证与覆盖

Node 回归 **54 → 65 项**（新增 11 项：容器/CSS/滚动条配色/sticky/separate、`data-i` 与 `stRevealRow` 接线、播放与展开自动滚入、三处文案同步、路由仍 25）；真实 Chromium 交互 **34 → 49 项**（新增 15 项：`overflowY=auto`、高度封顶 360、收纳态无滚动条、表头 sticky、展开后 `scrollHeight 3291 > clientHeight 358`、**页面只增高 79px**、滚到底能看到第 48 台、滚到底表头仍吸顶、第 38 台自动滚入视野且改的是容器 `scrollTop`、收起后滚动条消失回顶部）。19 套 C++ 回归 **1088 项**逐套同数、字库零缺字、`check.sh` 四段、`node --check`、121 个 DOM id 无重复、18 个编译单元语法预检全过。沙盒无 ESP32 工具链与实屏，**未替你烧录实测**。

⚠️ 本轮**无新增、无删除工程文件**，只覆盖 `web_page.h`、`tools/gen_preview.py`、`preview/*` 与 `_check` 两个测试脚本；从 §8.62 直接覆盖重新编译即可，NVS 完全不动。

烧完打开后台 p2 页：默认仍是 5 条，点「滚动查看全部 48 台」，拖表格**右侧滚动条**看第 48 台，表头始终吸顶、整页不会变长；从屏上切到第 38 台，那一行会自动滚进可视区（紫色 devrow）。

---

## 9. TEF6686 V102 (F8602) 适配说明

**已按 NXP 真实协议实现，不再是猜测的命令表。** 帧格式、module/cmd 编号、补丁下载、初始化表全部来自 NXP `UserManualTEF668X.pdf` 与 `makserge/tef6686_radio` 的 Lithio V102 驱动，详见 `LITHIO_PATCH.md`。

- I2C `0x64`，写 `[module][cmd][1][p_hi][p_lo]…`；读先写 3 字节再 `requestFrom`。
- 上电自动扫描 `0x64/0x63/0x60/0x65/0x62`，下载 `PatchBytes + LutBytes`，执行 `tef_init_tab[]`。
- 参考时钟 `0x008CA000 = 9.216 MHz`，与本机晶振一致，**无需改**。
- FM 频率单位 10 kHz、AM 1 kHz；LW/MW/SW 由频率范围自动判定。
- 若你的模块是 **V205 (F8605)**：补丁数组与 init 表不同，只需替换 `tef6686_patch_v102.h` / `tef6686_init_v102.h` 两份数据，`tef6686.cpp` 的协议层不用动。

参考：
- https://github.com/RTVDXRO/TEF6686-AM_FM_RDS-Radio （`TEF6686GTK102.rar`、`UserManualTEF668X.pdf`）
- https://github.com/makserge/tef6686_radio （`Tuner_Drv_Lithio.cpp` / `Tuner_Interface.cpp` / `Tuner_Patch_Lithio_V102_p209.h`）

**无硬件演示模式**：`tef6686.h` 把 `TEF_SIMULATE` 改成 `1`，I2C / 补丁 / init 表全部跳过，场强 / RDS 由固件模拟，可先只装 ESP32 + 屏幕验证 UI、旋钮、设置页、WEB 与配网。真机务必保持 `0`。

---

## 10. 参考与致谢

- TEF6686 参考源码：https://github.com/RTVDXRO/TEF6686-AM_FM_RDS-Radio
- 网络电台播放器模型：https://github.com/e2002/yoradio （`prev/next/toggle/vol/play x` 命令模型、playlist 概念）
- LVGL 8.4：https://github.com/lvgl/lvgl
- ESP32-audioI2S：https://github.com/schreibfaul1/ESP32-audioI2S
- 中文字体：小米 **MiSans**（免费可商用，官方发布页获取），`tools/fonts/` 随包一份便于离线重新生成字体。
- UI 预览图、GPIO 表、旋钮手势图按用户提供的 `Sheet_20261101.png` / `uiok.png` / `旋钮PNG.png` / `主页面PNG.png` 绘制。

> 预览：`preview/` 内的 HTML 可直接在浏览器打开（已注入 mock 数据，无需设备），PNG 为同一页面的离线静态截图。
