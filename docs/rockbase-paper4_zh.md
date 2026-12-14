# RockBase Paper4 测试设备（v1.1 / v2 硬件）

本文档描述在 `rockbase-paper4` 分支上新增的 **RockBase Paper4** 板型：它是一台
带 UP / DOWN / AI 三个按键的 ESP32-S3 + 4.2 吋 400×300 墨水屏设备。原有的
NM-EPD-420-BW 板型保持不变，两者在 `idf.py menuconfig` 里二选一。

引脚依据 gitee 仓库 [Rockbase-iot/RockBase-Paper4](https://gitee.com/Rockbase-iot/RockBase-Paper4)
的 `src/config.h`（v1.1 / v2 硬件）。

## 1. 与 NM-EPD-420-BW 的差异

| 项目 | NM-EPD-420-BW（默认） | RockBase Paper4 |
| --- | --- | --- |
| 按键 | USER(GPIO45) + BOOT(GPIO0) | **UP(GPIO45) / DOWN(GPIO48) / AI(GPIO0)** |
| EPD RST | GPIO5 | **GPIO43**（同时是 U0TXD） |
| 电池 ADC 使能 | GPIO43 | **GPIO40**（同时给 I²C 上拉、AHT20、SD/NFC、WS2812 供电） |
| 音频使能 | GPIO44 | **GPIO41**（编解码与功放共用一个使能） |
| GPIO44 | 音频电源 | **WS2812 数据线，固件不得驱动** |
| 控制台 | UART0 | **必须 USB Serial/JTAG** |
| 面板 | GYE042A87 / SSD1683 | **GYE042A87 / SSD1683**（板型与面板解耦） |
| RTC INT | 无 | **GPIO5**（PCF8563，v1.1 从 GPIO43 挪来，可唤醒深睡） |

其余引脚（EPD SCK/MOSI/CS/DC/BUSY、I²S、I²C、电池 ADC 输入）两板一致，屏幕
FPC 也相同，因此面板选择（SSD1683 / UC8176）与板型选择互相独立。

## 2. 板型与面板配置

```text
idf.py menuconfig → ZECTRIX EPD demo
  Board                        → RockBase Paper4 v1.1 (UP / DOWN / AI keys)
  4.2-inch panel controller    → SSD1683 (GYE042A87, black/white, fast full update)
  Enable the 4-level (2bpp) output path → y
```

Paper4 出厂装的是 **GYE042A87 / SSD1683**（gitee `README_cn.md`：「Paper4 显示屏
…型号 GYE042A87，SSD1683驱动」），所以面板默认就是 SSD1683。

**面板选错会让全刷慢 2 倍以上**。SSD1683 有两套全刷波形：

| 0x22 掩码 | 序列 | 实测 |
| --- | --- | --- |
| `0xD7`（配合 `0x1A=0x64`） | 快速全刷 | 1.2–1.5 s |
| `0xF7` | 常规 / 低温扩展全刷 | ~3.4 s |

本工程的 SSD1683 路径用的就是 `0x1A=0x64 + 0x22=0xD7`，与参考工程
`GxEPD2_420_GYE042A87`（`useFastFullUpdate = true`）逐条一致；UC8176 路径用的是
`0x22=0xF7`，装在 GYE042A87 上就是 3.4 s 那一档。

4 灰阶改由独立的 `CONFIG_ZECTRIX_EPD_GRAY4` 控制（Paper4 默认开），不再绑死
UC8176：两个控制器都吃 `0x32` LUT + 0x24/0x26 双位平面。

## 3. 构建与烧录

```bash
idf.py -D SDKCONFIG=sdkconfig.paper4 \
      -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.rockbase-paper4" \
      set-target esp32s3
idf.py build
idf.py -p <串口> flash monitor
```

- `sdkconfig.paper4` 与 `build-paper4/` 与默认构建完全隔离，可以并存。
- 独立的 `SDKCONFIG` 路径是必须的：默认的 `sdkconfig` 里已经固化了旧板型的
  选择，只追加 `SDKCONFIG_DEFAULTS` 不会覆盖它。
- 监视器走 **USB Serial/JTAG**（板载原生 USB，IO19/IO20），不是 UART0。

### 为什么控制台必须换

v1.1 把 EPD 复位线从 GPIO5 挪到了 GPIO43，而 GPIO43 就是 U0TXD。只要控制台
走 UART0，任何一行日志都会在刷新过程中复位屏幕。`cmake/zectrix_board_switch.cmake`
会在检测到「Paper4 板型 + UART 控制台」时直接让配置失败，并提示改用
`sdkconfig.defaults.rockbase-paper4`。

## 4. 按键操作

| 操作 | 功能 |
| --- | --- |
| 单击 UP | 上一项 |
| 单击 DOWN | 下一项（按下即触发，不等松手） |
| 单击 / 长按 **AI** | 确认（长按同样算确认） |
| 长按 UP 1.5 秒 | 返回上一级菜单 / 取消当前测试 |
| 长按 DOWN 3 秒 | 白色全刷清屏、面板下电、关闭外设并进入深度睡眠（ext1 唤醒） |

按键语义集中在 `ZectrixBoard::IsConfirm() / IsBack() / IsShutdown()`，
UI 层不再直接比较 `button + action`，因此两个板型共用一套菜单代码。
长按 UP 不会同时产生一次「上一项」：UP 的单击改在**松手**时上报，长按已触发
时不再补发单击。

## 5. 需要保留并验证的功能

### 5.1 RockBase 局刷动画

SSD1683 配置下是 `DISPLAY GALLERY → ROCKBASE DEMO / PARTIAL`（`0x22=0xFC` 差分
局刷、整屏窗口）；`STREAM` / `BASELINE TEST` / `WINDOW` 三个档位只存在于 UC8176
面板构建。串口逐帧打印：

```text
RockBase profile=baseline frame=1/17 type=FULL total_us=... waveform_us=... error=ESP_OK
```

判定见 [docs/rockbase-demo_zh.md](rockbase-demo_zh.md)：首帧全刷、后续帧局刷、
无残影异常、`error=ESP_OK`。

### 5.2 四灰阶实验室

`4-GRAY LAB (2BPP)` 菜单含五个场景 + `RUN ALL`：

| 场景 | 检查内容 |
| --- | --- |
| ALIGNMENT | 边框、角块、对角线、中心十字：方向、位序、极性 |
| LEVEL BARS | 黑 / 深灰 / 浅灰 / 白 四条纯色带 + 标注 |
| RAMP + DITHER | 纯色阶与有序抖动半阶对比 |
| TEXT | 同一段文字在四个灰阶下的可读性 |
| GHOSTING | 均匀场与最坏图案，检查残影 |

每个场景全刷 2bpp，串口打印耗时：

```text
4-level scene LEVELS finished in 1234 ms: ESP_OK
```

四灰阶刷新会让 1bpp 局刷的基线失效，随后的菜单刷新会自动退回全刷，这是
预期行为。

SSD1683 上的四灰阶是从 UC8176 序列移植的：`InitSsd1683Gray4()` 在
`InitUc8176Gray4()` 基础上补了 `0x01`（MUX=300）和 `0x18`（内置温度传感器），
`0x32` LUT、`0x3F/0x03/0x04/0x2C` 与 `0x22=0xCF` 激活原样保留。**这几项还没有在
GYE042A87 玻璃上验证过**：第一次跑 4-GRAY LAB 时重点看四档灰度能否分辨、极性
是否正确（先看 `ALIGNMENT` 场景）。

### 5.3 硬件自检

`HARDWARE TESTS` 里的 BUTTONS 项会按板型依次要求按下 **UP → DOWN → AI**
（NM-EPD-420-BW 是 BOOT → USER），未用到的提示行会清空。

## 6. 注意事项

- **GPIO40 常高**：它同时是 I²C 上拉的唯一供电，固件在 Paper4 上把它作为
  常开电源（`ZECTRIX_ADC_POWER_ALWAYS_ON`），读电池时不再拉低。代价是 AHT20、
  SD、NFC、WS2812 升压轨在整个会话期间都上电。
- **深度睡眠唤醒**：只有 GPIO0–21 属于 VDD3P3_RTC，UP(45) / DOWN(48) 永远做不了
  唤醒源。关机前 `ZectrixBoard::PrepareDeepSleep()` 会做三件事：把 AI(GPIO0) 和
  RTC INT(GPIO5) 的 RTC IO 上下拉对齐到板上的外部 10k 上拉（只设
  `pinMode(INPUT_PULLUP)` 不够，RTC IO mux 有自己的上下拉寄存器，参考工程实测
  250 → 70 µA）；把 ADC/SD 轨(40) 拉低并 hold、面板 CS(46) 拉高并 hold、UP(45)
  保持输入上拉并 hold；最后 `gpio_deep_sleep_hold_en()`。唤醒用 **ext1 +
  ANY_LOW**（ext0 会让 RTC_PERIPH 域整晚保持供电）。开机时
  `InitPowerAndGpio()` 先 `gpio_deep_sleep_hold_dis()` 释放这些 hold。
- **GPIO0 是 strapping**：复位时 GPIO0 为低会进下载模式。唤醒复位那一瞬间如果
  BOOT 还按着，就可能落到下载模式而不是启动固件。实机先短按验证；若出现该现象，
  在 `PrepareDeepSleep()` 里去掉 GPIO0 只留 RTC INT，或改用浅睡眠。
- **RTC INT 可能变成定时唤醒源**：PCF8563 的 INT 是开漏。参考工程的工厂固件会
  故意让定时器继续跑（周期 60 s），这台设备如果跑过那套固件，RTC INT 可能每
  60 s 拉低一次把设备唤醒。
- **Flash 配置**：沿用默认的 16 MB 分区布局，Paper4 的 32 MB Flash 只会用到前
  16 MB，不影响本 Demo。
- **面板 BUSY 极性**：沿用现有驱动的高有效判定；若换装 BUSY 低有效的面板
  （如 HX8717 / SSD2683），需要先改驱动。
