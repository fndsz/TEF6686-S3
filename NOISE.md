# NOISE · WiFi / USB 周期性「咕咚 / 咯噔」脉冲音

> 适用：FM/AM 声音正常，但每隔一小段时间（约 100 ms / 1 s）出现一次「咕咚」脉冲、爆音或嗡声，插 USB 调试线时更明显。
> 本轮已在固件侧加了抑制开关，但**这类干扰的根子在电源与地**，软件只能缓解，硬件整改才是根治。

---

## 0. 先定性：这不是解码问题

FM/AM 走的是 `TEF6686 模拟直出 → 功放前混音`，**完全不经过 ESP32 的 I2S / audioI2S 解码**。所以：

- 不是音频缓冲 underrun，不是 I2S 时钟抖动，不是网络流卡顿；
- 是**数字侧的周期性电流尖峰，通过共享电源/地耦合进了模拟输出**。

三个典型源，周期都对得上：

| 源 | 周期 | 机理 |
|---|---|---|
| WiFi modem sleep 按 DTIM 唤醒 RF | 100 ms ~ 1 s | RF 瞬时拉电流 → LDO 跌落 → 耦合进 TEF AVDD / 功放 |
| softAP beacon（默认 100 TU ≈ 102 ms）+ 满功率 TX 19.5 dBm | ~100 ms | TX 瞬间几百 mA 跳变 |
| USB CDC 每次 `Serial.printf` + USB 5V 供电纹波 | 随操作 / 周期性 | USB 中断 + PC 开关电源噪声沿 USB 线进板 |

你贴的诊断里 `opStatus:3`、`device:0x090E`、`level:68`、`softMute:false` —— **芯片已经在 Active 正常解调**，进一步确认是外部耦合，不是 TEF 本身。

> 附带：`level:68` 是 0.1 dB 单位，即 **6.8 dBμV**，信号偏弱。弱信号时 TEF 的 softmute / highcut 会介入，人耳对底噪和脉冲更敏感。先换个强台（101.10 / 96.30）或接好天线再判断干扰程度。

---

## 1. 三个实验，5 分钟定位是哪一路

| 实验 | 操作 | 脉冲音消失 → 结论 |
|---|---|---|
| **A · 关 WiFi** | WEB 点「切『收音』模式」，或 `wifimode radio`。FM/AM 下 SNTP 对时完成会**自动关 WiFi** | WiFi RF / beacon / TX 尖峰是主因（最常见） |
| **B · 换供电** | 拔掉 PC USB，改用充电宝 / 隔离 5V 适配器给板子供电，串口也别接 | USB 5V 纹波 / 地环路是主因 |
| **C · 都关** | 电池供电 + WiFi 关 + 屏仍亮 | 若还有 → 屏 SPI 40 MHz 辐射或功放自激，查 P3 / P5 |

**最有效的软件动作就是实验 A**：项目本来就有「收音」策略，FM/AM 对时完自动关 WiFi，脉冲音会直接消失。你当前是**热点模式**（日志 `模式=热点`），WiFi 一直开着，所以干扰最明显。只是听 FM 的话，切回收音模式即可，WEB 后台会随 WiFi 一起休眠（这是设计行为）。

---

## 2. 硬件整改清单（按优先级）

### P0 · 电源去耦（最有效，必做）

```
USB 5V ──┬── 共模电感/磁珠 ──┬── [470µF + 100nF] ── 功放 VDD（粗线，直接取电）
         │                   │
         │                   └── LDO(3V3 数字) ── ESP32-S3 / LCD / CS4345
         │
         └── 另一路 LDO(3V3 模拟) ── π 滤波 ── TEF6686 AVDD / VREFR
                                  π = 10µF ─ 磁珠(600Ω@100MHz) ─ 100nF ∥ 10nF
```

- **TEF6686 的 AVDD 必须和数字 3V3 分开供电**，中间至少一颗磁珠 + 两级电容。共用 ESP32 那路 LDO 时，WiFi TX 尖峰会直接灌进模拟前端。
- 功放 VDD **从 USB 入口直接取**，不要从 ESP32 板载 LDO 后级取；入口并 470µF 电解吸收 100 ms 级的电流尖峰。
- 若用 DC-DC 给模拟供电，确认开关频率不在音频带，或改用 LDO。

### P1 · 单点接地（第二有效）

- AGND（TEF 模拟地、功放输入地）与 DGND（ESP32、LCD、USB）用 **0Ω 电阻或磁珠单点星形连接**，接点在电源入口。
- 功放地线**不要**经屏排线 / USB 屏蔽层回流；屏的地单独回 DGND。
- 用示波器探头地线夹在不同接地点上，若能测到 mV 级 100 ms 脉冲，就是地环路。

### P2 · 模拟输出滤波与混音

```
TEF L/R ── 1µF 隔直 ── 1kΩ ──┐
                              ├── 10kΩ 求和 ── 功放 IN
CS4345 L/R ── 1µF 隔直 ── 1kΩ┘
              （各路对地 1nF，fc ≈ 159 kHz，不影响音频，滤掉 RF/数字毛刺）
```

- 两路**不要直接并联**，用电阻求和或模拟开关；串 1 µF 隔直防直流偏置让功放进保护。
- TEF 输出脚就近对地加 100 pF~1 nF，把 WiFi 2.4 GHz 毛刺短路掉。
- 混音节点走线短、包地，远离屏排线与 WiFi 天线。

### P3 · 屏 / 数字线

- SPI `SCLK(8)` / `MOSI(4)` 各串 **22~33 Ω** 阻尼电阻，压低 40 MHz 边沿谐波。
- 屏排线远离 TEF 模拟区与 FM 天线，必要时加屏蔽并单端接 DGND。
- 还嫌吵可把 `config.h: LCD_PIXEL_CLK` 从 `40 MHz` 降到 `26 MHz`（ST7789 完全够用，刷新率略降但 EMI 明显小）。
- 固件侧已把 `lv_timer_handler()` 节流到 20 ms，减少 SPI/GDMA 活动密度。

### P4 · USB

- 5V 入口串共模电感或磁珠；USB 屏蔽层单端接地，不要两端都接形成环路。
- **听音評価时不要用 PC USB 供电 + 同时开串口监视器**，这是最容易引入噪声的组合。
- 固件侧 `quietLog`（默认开）已抑制旋钮调谐、静音、ICY 元数据的高频 `Serial.printf`。

### P5 · 天线

- FM 天线远离 WiFi 天线、屏排线、DC-DC 电感；同轴屏蔽层单点接 AGND。
- 天线输入串/并小磁珠，防止 2.4 GHz 从天线端反向灌进 TEF 前端。

---

## 3. 固件侧本轮已做的 6 件事

| 项 | 实现 | 默认 |
|---|---|---|
| 关 modem sleep | `esp_wifi_set_ps(WIFI_PS_NONE)`，消除 DTIM 周期唤醒尖峰 | 开 |
| 降 TX 功率 | `esp_wifi_set_max_tx_power()`，4 档 2 / 8.5 / 13 / 19.5 dBm | **13 dBm**（§8.31 起；STA 在线保底 13，FM/AM 最低 8.5，2 dBm 不再使用） |
| 拉长 AP beacon | `beacon_interval` 100 → **150 TU**；FM/AM 下 **200 TU** | 开（§8.31 起，不再用 300/500） |
| FM/AM 自动再降一档 | `wifi_mgr_on_mode_changed()` 按模式调档，WEB 仍在线 | 开 |
| 串口静默 | `quietLog` 抑制调谐/静音/ICY 的高频打印（开机与命令回显保留） | 开 |
| LVGL 节流 | `lv_timer_handler()` 20 ms 一次，降低 SPI/GDMA 活动密度 | 固定 |
| 音量接通 | `AUDIO_Set_Volume` 写入 TEF，见下节 | — |

> 关 modem sleep 会让 WiFi 功耗略升，但换来「电流平稳、没有周期性尖峰」。电池供电场景可在 `wifiln 0` 与 `wifiln 1` 之间权衡。
> ★ **§8.31 稳定性变更** ★：为修「WiFi 常掉、经常重连」，TX 不再砍到 2 dBm、beacon 不再拉到 500 TU（会让手机判定 AP 消失）。关 modem sleep 保留不变——它同时也是官方排查周期性掉线的首要动作。若现场仍掉线，先用 `wifitx 3` / `wifiln 0` 一键排除功率与覆盖问题，再按 README §8.31「现场仍掉线时怎么查」查 3.3V 瞬态压降、RSSI 与路由器侧。
> 这些开关**运行时可切、写入 NVS、不用重新编译**。

### 命令速查（WEB 卡片或 `/api/cmd`）

| 命令 | 作用 |
|---|---|
| `wifiln 1` / `wifiln 0` | 低噪声开 / 关（关后恢复满功率 + modem sleep） |
| `wifitx 0..3` | TX **配置**档：0=2 · 1=8.5 · 2=13 · 3=19.5 dBm；★运行时 STA 在线保底 13 dBm，日志/WEB 显示生效档★ |
| `wifiretry` | ★手动触发一次显式重连并重置退避（§8.31 排查用）★ |
| `quiet 1` / `quiet 0` | 运行期串口静默 / 恢复打印 |
| `wifimode radio` | 切「收音」策略，FM/AM 对时后**自动关 WiFi**（最彻底） |
| `volget` | 回显当前音量 → TEF dB 映射 |
| `tefdiag` | 诊断 JSON 含 `volumeDb / wifiLowNoise / wifiTxLevel / quietLog` |

---

## 4. 附：音量为什么之前调不动（本轮已修）

FM/AM 是 TEF6686 **模拟直出**，音量由芯片内 `AUDIO_Set_Volume(module 0x30, cmd 0x0A, 0.1dB)` 寄存器决定，跟 ESP32-audioI2S 毫无关系。旧版 `app_set_volume()` 只调了 `net_audio_set_volume()`（那是网络电台的软件音量），`do_init()` 里又把 TEF 音量写死成 `0 dB` → **旋钮 B 只改屏幕数字，FM/AM 声音纹丝不动**。

本轮补上：

- `volume_to_db(0..100)`：`0 → -60dB(≈静音)`、`57 → 0dB`、`100 → +24dB`（钳到 TEF 上限）。旧版是 0..21 档，后来全链路统一成 0–100，见 `README.md §8.17`；NVS 会自动迁移旧值。
  > **后续变更（README §8.28）**：映射已改为 `db(v)=20log10(v/100)` 的 101 项查表（`0 → -60dB`、`57 → -5dB`、`**100 → 0dB = MAX**`），把 FM/AM 与网络电台响度对齐；`+24dB` 正增益已取消。0–100 刻度与 NVS 迁移不变。
- `tef_set_volume_db()` → 真实写 `AUDIO_Set_Volume`
- `app_set_volume()` / `app_set_mode()` / `app_set_mute(false)` / `settings_apply()` 四处统一应用，两条链路都写
- WEB 状态新增 `volumeDb`，卡片里实时显示

网络电台侧仍走 `Audio::setVolume()`，两者互不干扰（网络模式下 TEF 已被 `AUDIO_Set_Mute(1)` 静音）。

---

## 5. 还消不掉就上仪器

1. 示波器 AC 耦合看 **TEF AVDD**：有没有与 beacon 同频（~100 ms）的跌落，幅度 > 20 mV 就说明去耦不够 → 回到 P0。
2. 看 **TEF 模拟输出脚**：脉冲是叠加在音频上的毛刺还是整体基线跳动。前者查 P2 滤波，后者查 P1 地。
3. 看 **USB 5V**：PC USB 常带 几十 mV 开关纹波，和音频地形成环路 → P4。
4. 若把 WiFi 关掉、换电池供电仍有，多半是功放自激或屏 SPI 辐射 → P3 / P5，必要时在功放输入加 100 pF 对地。

---

参考：`LITHIO_PATCH.md`（TEF V102 链路）、`README.md §8.10`（WEB 访问）、`config.h`（`LCD_PIXEL_CLK` / `TEF_I2C_HZ` / 音量映射）。
