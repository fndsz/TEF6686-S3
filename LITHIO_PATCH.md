# LITHIO_PATCH · FM/AM 没声音（真正根因已修复）

> 对应 `旋钮PNG.png` 底部：`FM 无声 → README 8.7 / LITHIO_PATCH.md`
> 一键入口：WEB 后台「★ FM/AM 没声音？按顺序点」卡片，或 `GET /api/cmd?cmd=fmdlag&val=1`。

## 0. 结论先说

**TEF6686 V102 (F8602 / Lithio) 上电后必须由 MCU 通过 I2C 下载固件补丁，再执行一整张初始化命令表，芯片才会从 Boot 进入 Active 并开始解调。**

上一版 `tef_init()` 只发了一条我按「通用约定」猜的 `SET_MODE`，既没下载补丁、也没跑 init 表，还用了**错误的 I2C 帧格式**。结果就是：

| 现象 | 原因 |
|---|---|
| FM/AM 完全没声音 | TEF 停在 Boot 状态，模拟输出恒静音 |
| 屏幕信号强度显示 **0 dBμV** | `Get_Quality_Data` 读不到有效数据（Boot 状态） |
| WEB 状态里的 RDS 字段一直是「等待电台信息」（屏上 §8.36 起留空） | 未解调，无 RDS 数据 |
| 旋钮换频率屏幕数字会变但没声 | 那是 UI 状态在变，TEF 根本没调谐成功 |

实拍照片右侧的 `0 dBμV` 就是最直接的证据：**初始值是 42，只有 I2C 读失败才会被写成 0**。

## 1. 真实协议（已按此重写 `tef6686.cpp`）

```
7-bit I2C 地址 : 0x64（驱动会自动扫 0x64/0x63/0x60/0x65/0x62）
写帧          : [module][cmd][index=1][p1_hi][p1_lo][p2_hi][p2_lo]...
读帧          : 先写 [module][cmd][1]（endTransmission 不带 repeated-start）
                再 requestFrom(0x64, N) 读 N 字节
module        : FM=0x20  AM=0x21  AUDIO=0x30  APPL=0x40
补丁帧        : 每块以 0x1B 开头 + 最多 24 字节（须 2 字节对齐切分）
```

旧版帧是 `[0x00][8bit cmd][4×16bit]`，**完全不对**。

关键命令（全部来自 NXP TEF668X UserManual + `makserge/tef6686_radio`）：

| 作用 | 帧 |
|---|---|
| 探测 / 读状态 | `APPL 0x40, cmd 0x80` → 2 字节 |
| 器件 ID | `APPL 0x40, cmd 0x82` → 6 字节 |
| 参考时钟 | `APPL 0x40, cmd 0x04, 0x008C, 0xA000, 0x0000` |
| 激活 | `APPL 0x40, cmd 0x05, 0x0001` |
| 上电 | `APPL 0x40, cmd 0x01, 0x0000` |
| 调谐 | `FM/AM, cmd 0x01, mode=1, freq` |
| 场强 | `FM/AM, cmd 0x81` → `[status][level]`，level/10 = dBμV |
| 立体声 | `FM, cmd 0x85` → bit15 |
| **软静音** | `AUDIO 0x30, cmd 0x0B, 0/1` |

**参考时钟 0x008CA000 = 9,216,000 Hz = 9.216 MHz**，正好是你板上的晶振，init 表原样可用，不用改。

FM 频率单位是 **10 kHz**（101.30 MHz → 10130）；AM 是 **1 kHz**（990 → 990）。AM 的长波/中波/短波由频率范围自动判定（LW 144–288 / MW 522–1710 / SW 2300–27000 kHz），不需要单独 Set_Band。

## 2. 现在开机做了什么

`tef6686.cpp: tef_init()`：

1. `Wire.begin(SDA=GPIO6, SCL=GPIO5)`，100 kHz（`config.h: TEF_I2C_HZ`，确认上拉可靠可提到 400000）
2. **扫描 I2C 地址**找到应答器件
3. 读 `Get_Operation_Status` + `Get_Identification`，串口打印 ID / HW / SW
4. **下载 `PatchBytes`（2676 B）+ `LutBytes`（34 B）** ← `tef6686_patch_v102.h`
5. **执行 `tef_init_tab[]`**（79 条：参考时钟、Activate、FM/AM 带宽/去加重/软静音/立体声/RDS、AUDIO 输出源、解除静音等）← `tef6686_init_v102.h`
6. `APPL_Set_OperationMode(0)` 上电 → `AUDIO_Set_Mute(0)` → `AUDIO_Set_Volume(0 dB)`
7. 主程序 `tef_tune()` 调到记忆频率

串口应看到类似：

```
[TEF] I2C 器件应答 @ 0x64
[TEF] OpStatus=3  ID=0x6686 HW=0x0102 SW=0x0209
[TEF] 下载 V102 Lithio 补丁 Patch=2676 B / LUT=34 B …
[TEF] init 表执行 79 条，失败 0 条
[TEF] 初始化成功 · 参考时钟 0x008CA000 = 9216000 Hz (9.216 MHz)
[TEF] Tune FM 101100 kHz -> raw 10110 (module 0x20) OK
[TEF] AUDIO_Set_Mute(0) OK
```

## 3. 按顺序排查（WEB 后台点 4 个按钮即可）

| 步骤 | 命令 | 看什么 |
|---|---|---|
| ① | `fmdlag 1` / WEB「出声链路自检」 | 强制切 FM、解除 GPIO45 + TEF 静音、音量 57（统一 0..100 刻度；dB 映射见 README §8.28）、调 101.10；返回 report |
| ② | `tefdiag` / WEB「TEF 诊断」 | `/api/tefdiag` 返回 `addr / present / initOk / opStatus / device / hw / sw / level / patchBytes / softMute` |
| ③ | `tefreinit` / WEB「重新初始化 V102」 | 现场重跑补丁 + init 表，不用重启 |
| ④ | `muteinv` / WEB「翻转 GPIO45 极性」 | 立即反转功放 MUTE 极性并保存到 NVS |

**判读：**

- `present:false` → I2C 不通。查 SDA/SCL 是否接反、4.7 kΩ 上拉、模块供电、`TEF_I2C_ADDR` 是否 0x64、F8602 是否需要硬件复位。
- `present:true, initOk:false` → 补丁/初始化表有写失败。看串口打印「失败 N 条」，多半是 I2C 速率太高（确认上拉可靠后把 `TEF_I2C_HZ` 提到 400000）或上拉不足。
- `present:true, initOk:true, level:0` → 已初始化但没收到台。换已知强台（如 101.10）、查天线、确认 `Tune` 那条串口打印是 `OK`。
- `level>0` 但仍无声 → **功放侧问题**：点 ④ `muteinv` 试极性；再量 GPIO45 电平、量 TEF 模拟输出脚、查功放前混音网络与功放供电。
- 三模式全无声 → 几乎必是 GPIO45 极性或功放使能，④ 优先。

## 4. GPIO45 MUTE 极性

`config.h` 默认：

```c
#define AMP_MUTE_ACTIVE   LOW    /* 低电平 = 静音 */
#define AMP_MUTE_RELEASE  HIGH   /* 高电平 = 工作 */
```

很多功放板是**高电平静音 / 低电平工作**，正好相反。以前要改两行宏重新编译，现在直接发 `muteinv`（或点 WEB 按钮）即可现场翻转、立即生效并写入 NVS，重启后保持。

> `muteinv` 只翻转 GPIO45，不动 TEF 的 `AUDIO_Set_Mute` 与网络解码静音，三者仍由 `app_set_mute()` 统一同步。

## 5. 功放前混音

```
TEF6686 模拟直出 ──┐
                   ├──[ 混音 / 电阻网络 ]── 功放 ── 喇叭
CS4345 模拟输出 ───┘
GPIO45 ──────────────── 功放 MUTE
```

- 两路都是线路电平，不要直接并联；用电阻求和或模拟开关。
- 网络模式下 `AUDIO_Set_Mute(1)` 让 TEF 侧静音，混音节点只剩 CS4345；FM/AM 模式下 CS4345 无 I2S 数据，自然静默。
- 混音节点若有直流偏置导致功放保护，串 1 µF 隔直电容。

## 6. 无硬件演示模式

`tef6686.h → #define TEF_SIMULATE 1`：跳过全部 I2C / 补丁 / init 表，场强与 RDS 由固件模拟，可只装 ESP32 + 屏幕验证 UI、旋钮、设置页、WEB 与配网。真机务必保持 **0**。

## 7. 日志逐行判读（对应实机贴回来的那段串口）

```
TriRadio-S3 V12  (LVGL 8.4 / esp_lcd / audioI2S) =====
[LCD] SWAP=1 ORDER=RGB INVERT=1 MIRROR=(0,1) · 320x240 横屏     ✅ 颜色参数最终值，别再改
[TEF] I2C 器件应答 @ 0x64                                        ✅ I2C 通、上拉/接线/供电 OK
[TEF] OpStatus=0  ID=0x0000 HW=0x0000 SW=0x0000                  ⚠️ 见下，这是「补丁前」读数
[TEF] 下载 V102 Lithio 补丁 Patch=2676 B / LUT=34 B …             ✅
[TEF] init 表执行 79 条，失败 0 条                                ✅ 79 条写全部 ACK
[TEF] 初始化 成功 · 参考时钟 0x008CA000 = 9216000 Hz               ✅ 9.216 MHz 晶振对上了
[I2S] BCK=2 WS=43 DOUT=1 MCLK=GPIO44 · CS4345 Left-Justified      ✅ 网络链路已就绪
[WiFi] 启动 模式=热点 SSID= AP=on                                  ⚠️ 见下，SSID 打印的是 STA 名
[WEB] http://triradio-s3.local/ 就绪                              ⚠️ 热点模式下原先 mDNS 没启
[TEF] Tune FM 100700 kHz -> raw 10070 (module 0x20) OK            ✅ 调谐帧写成功
[TEF] AUDIO_Set_Mute(0) OK                                        ✅ TEF 软静音已解除
```

**两个「看起来成功但其实是坑」的地方：**

1. **`OpStatus=0 / ID=0x0000` 是在补丁下载之前读的**。芯片此刻处于 Boot 状态，读回来全 0 是**正常的**，参考实现 `TEF6686::init()` 也只检查 I2C 读成功（`result==1`），不看数值。旧版把它当成最终状态打印，容易误判成「芯片没起来」。
   → 新版改名为「补丁前探测（Boot 状态，读数全 0 属正常）」，并**在补丁 + init 表 + 上电之后新增一次复检**：
   ```
   [TEF] init 后复检: OpStatus=3 (期望 2/3/4) 芯片=已 Active  ID=0x080F HW=0x0102 SW=0x0209
   ```
   `OpStatus`：`0/1`=Boot/待机、`2`=Radio Standby、`3`=Active FM、`4`=Active AM。**这一行才是「芯片真的开始解调」的凭据**。79 条写 ACK 只证明 I2C 通，不能证明补丁被真正执行。

2. **`http://triradio-s3.local/` 在热点模式下打不开**：`MDNS.begin()` 原来只在「STA 连上外部 WiFi」的分支里调用，纯热点下 `WiFi.status()` 永远不是 `WL_CONNECTED`，于是 mDNS 从未启动，`.local` 自然解析不了。日志里 `SSID=` 为空是因为打印的是**用户配的 STA SSID**（未配置），不是热点名——热点其实叫 `TriRadio-S3`。
   → 新版 AP 起来就启 mDNS，并打印实际地址：
   ```
   [WEB] 热点 SSID=TriRadio-S3 密码=12345678 → 浏览器打开 http://192.168.4.1/ （或 http://triradio-s3.local/）
   ```
   **最稳的连法（按当前固件）**：手机/电脑连 WiFi **`SZ_Radio`（免密码开放）**，浏览器直接开 **`http://192.168.4.1`**，不依赖 mDNS。Windows 上 `.local` 还需要 Bonjour / mDNS 服务，用 IP 最省事。

> ★ **后续变更（README §8.29）** ★：上面这段开机日志是**旧版实机记录**，保留原样作为排错凭据。当前固件的配网热点已改为 **`SZ_Radio`（免密码开放）**、本机域名改为 **`http://sziradio-s3.local/`**；日志里那两行现在分别是 `[WEB] 热点 SSID=SZ_Radio 免密码(开放) → …` 和 `[WEB] http://sziradio-s3.local/ 就绪`。★最稳的连法仍是连 `SZ_Radio` 后浏览器开 `http://192.168.4.1`★，只是**不再需要输密码**；旧 `TriRadio-S3` / `12345678` / `triradio-s3.local` 已全部失效。mDNS「AP 起来就启」的修复本身不变。

**所以这段日志的结论**：固件侧 LCD / I2C / 补丁 / init 表 / 调谐 / 软静音 / I2S **六项全通**。若仍无声，按下面分：

| 复检行 | 判断 | 下一步 |
|---|---|---|
| `芯片=已 Active` + `/api/tefdiag` 里 `levelDbuV>0` | 芯片已在解调，固件侧没问题 | **100% 是功放侧**：点 `muteinv` 翻 GPIO45 极性 → 量 GPIO45 电平 → 量 TEF 模拟输出 → 查功放前混音网络/功放使能 |
| `芯片=仍未就绪`（OpStatus 仍 0/1，ID 全 0） | 补丁写进去了但没真正启动 | 查模块硬件复位脚、**9.216 MHz 晶振是否起振**、I2C 上拉；把 `TEF_I2C_HZ` 降到 100000 后发 `tefreinit` |
| `levelDbuV=0` 但 Active | 解调器在跑但没收到台 | 换已知强台（101.10 / 96.30）、查天线与天线输入 |

> `/api/tefdiag` 新版字段：`bootOpStatus`（补丁前）、`postOpStatus / postDevice / postHw / postSw / active`（复检）、`level / levelDbuV`（实时场强）、`softMute`、`refClockHz`。WEB 诊断卡片已能直接显示 JSON。

## 8. `/api/tefdiag` 里 `initOk:false` 但 `opStatus:3` / 声音正常

实机贴回来的 JSON：
```json
{"addr":"0x64","present":true,"initOk":false,"opStatus":3,
 "device":"0x090E","hw":"0x0100","sw":"0x0200","level":68,
 "softMute":false,"simulate":false,"refClockHz":9216000}
```

**芯片完全正常**：`opStatus=3` = Active FM，`device 0x090E` = TEF6686 Lithio 系列，`hw 0x0100` = V1.0，`sw 0x0200` = V2.00（与 p2.09 补丁一致），`level 68` = 6.8 dBμV，`softMute=false`。声音正确就是铁证。

`initOk:false` 是 **tefreinit 二次执行补丁造成的假失败**：V102 补丁只能在 Boot 状态下载，芯片已经 Active 时重跑整张 init 表，`0x1B` 补丁帧会被 NACK → `writesOk=false` → `initOk:false`。旧版 diag 的 `opStatus/device` 还取的是「补丁前」读数，二次 tefreinit 时恰好读到 Active，才出现这组合。

已修：
- `tef_reinit()` 先读状态，已 Active(2/3/4) 就跳过补丁下载，只重发运行时配置（上电 / 解除静音 / 音量 / 调谐）。
- `initOk` = 「写表全 ACK **或** 芯片已 Active」综合判定。
- diag 旧字段优先返回最新 Active 读数，新增 `initOkNote`、`volumeDb`、`wifiLowNoise`、`wifiTxLevel`、`quietLog`。

> 顺带：`level:68` 是 0.1 dB 单位 → 6.8 dBμV 偏弱。弱台下 softmute/highcut 会让人耳对噪声更敏感，评估干扰前先换强台或接好天线。音量与脉冲音见 `NOISE.md`。

## 9. 相关代码位置

| 文件 | 内容 |
|---|---|
| `tef6686.cpp` | 真实 I2C 帧、地址扫描、补丁下载、init 表、调谐、场强、诊断 |
| `tef6686_patch_v102.h` | Lithio V102 p2.09 补丁 2676 B + LUT 34 B（NXP/Catena） |
| `tef6686_init_v102.h` | 完整上电初始化命令表（含 9.216 MHz 参考时钟） |
| `app_state.cpp` | `fmdlag / tefdiag / tefreinit / muteinv`、`app_set_mute()` 三路同步 |
| `web_page.h` | 「★ FM/AM 没声音？」四步排查卡片 |
| `config.h` | `AMP_MUTE_ACTIVE/RELEASE`、`TEF_I2C_ADDR`、`TEF_I2C_HZ` |

参考：
- https://github.com/RTVDXRO/TEF6686-AM_FM_RDS-Radio （V102 手册 / `TEF6686GTK102.rar` / `UserManualTEF668X.pdf`）
- https://github.com/makserge/tef6686_radio （`Tuner_Drv_Lithio.cpp` / `Tuner_Interface.cpp` / `Tuner_Patch_Lithio_V102_p209.h`）
