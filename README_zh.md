# RockBase-iot NM-EPD-420-BW 墨水屏参考 Demo

[English](README.md) | 中文

这是面向 RockBase-iot NM-EPD-420-BW ESP32-S3 开发板的独立开源 ESP-IDF
参考工程，用于验证 GYE042A87 400x300 黑白墨水屏、SSD1683 驱动、音频、Wi-Fi、
电池 ADC 和 BOOT/USER 按键。屏幕 UI 使用英文，并内置 TRMNL16 ASCII 点阵字库。

工程只依赖本目录中的组件和 ESP-IDF Component Manager 下载的官方
`espressif/esp_codec_dev`，不依赖 NM-EPD-420 商业固件、LVGL 或外部文件系统。
本项目是硬件评估与驱动参考，不包含完整产品固件或云服务。

> [!IMPORTANT]
> 本项目仅适用于 RockBase-iot NM-EPD-420-BW。烧录本 Demo
> 会替换连接设备上现有的固件，执行烧录命令前请确认设备型号和准确串口。

![RockBase Demo animation preview](main/assets/rockbase_demo.png)

## 项目亮点

- 400 × 300 GYE042A87 黑白墨水屏与 SSD1683 控制器
- 1bpp 全刷与 SSD1683 差分局刷
- 灯塔、六步脚印和 RockBase 晶石局刷动画展示
- Wi-Fi RF、扬声器/麦克风回环、电池和双按键自检
- Flash、PSRAM、MAC 地址、外设与电源状态设备信息页
- 内置 TRMNL16 ASCII 点阵字库，无运行时字体或文件系统依赖
- 长按 USER 3 秒清屏、关闭外设并进入深度睡眠
- 本项目采用 MIT License，保留 Zectrix Lab 原始版权并署名 RockBase-IoT 的修改与贡献

## 构建和烧录

需要 ESP-IDF 5.5.4：

```bash
# 请在仓库根目录执行以下命令。
idf.py set-target esp32s3
idf.py build
idf.py -p /dev/ttyACM0 flash monitor
```

根据实际情况修改串口。退出监视器使用 `Ctrl+]`。第一次构建会下载音频编解码器
组件。详细说明见 [docs/QUICK_START.md](docs/QUICK_START.md)。

RockBase Paper4 测试设备使用独立的 sdkconfig 与构建目录：

```bash
idf.py -D SDKCONFIG=sdkconfig.paper4 \
      -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.rockbase-paper4" \
      set-target esp32s3
idf.py build
idf.py -p <串口> flash monitor
```

该板型的 EPD 复位线在 GPIO43（U0TXD），控制台必须走 USB Serial/JTAG；
选择 UART 控制台时配置阶段会直接报错。

## 目录结构

```text
components/zectrix_epd/       SSD1683 / UC8176 墨水屏公开驱动
components/zectrix_board/     NM-EPD-420-BW 引脚与外设适配层
components/zectrix_demo_ui/   画布、点阵字库与英文演示 UI
components/zectrix_gray4/     四灰阶画布与测试场景（CONFIG_ZECTRIX_EPD_GRAY4 打开时编译）
components/zectrix_self_test/ 硬件自检实现
main/assets/                  内嵌显示素材
tools/                        图片、动画与字库转换工具
docs/                         集成、交互和验收文档
```

## 按键

NM-EPD-420-BW（默认板型）：

| 操作 | 功能 |
| --- | --- |
| 按下 USER | 下一项 |
| 单击 BOOT (OK) | 选择或确认 |
| 长按 BOOT (OK) 1.5 秒 | 返回或取消 |
| 长按 USER 3 秒 | 白色全刷清屏、关闭外设并进入深度睡眠 |

USER 和 BOOT 均为低电平有效。GPIO3 为电池 ADC，GPIO43 为 ADC 使能。

RockBase Paper4 测试设备（`CONFIG_ZECTRIX_BOARD_ROCKBASE_PAPER4`）：

| 操作 | 功能 |
| --- | --- |
| 单击 UP (GPIO45) | 上一项 |
| 单击 DOWN (GPIO48) | 下一项 |
| 单击 / 长按 AI (GPIO0) | 确认 |
| 长按 UP 1.5 秒 | 返回上一级菜单或取消 |
| 长按 DOWN 3 秒 | 白色全刷清屏、关闭外设并进入深度睡眠 |

Paper4 的引脚差异、构建命令与验收步骤见
[docs/rockbase-paper4_zh.md](docs/rockbase-paper4_zh.md)。

## 展示内容

- 自动展示：依次运行 1bpp 全刷灯塔和 1bpp 局刷六步脚印。
- 显示图库：可单独运行灯塔、脚印和 `ROCKBASE DEMO / PARTIAL` 三个场景；
  `RUN ALL SCENES` 依次播放全部三个场景。RockBase 动画为 400×300 纯黑白，
  目标帧间隔 600ms，品牌落版停留 3.6 秒，串口逐帧记录刷新耗时。
- 硬件测试：Wi-Fi RF、扬声器/麦克风声学回环、电池和双按键。
- 设备信息：Flash、PSRAM、MAC、板卡型号和电池电压。
- 关于页面：RockBase-iot 与 MIT License 信息。
- 四灰阶实验室：黑板/深灰/浅灰/白 2bpp 全刷，含对位、色阶、抖动、文字和残影五个测试场景。
  由 `CONFIG_ZECTRIX_EPD_GRAY4` 控制，与面板选择解耦（Paper4 板型默认打开，
  NM-EPD-420-BW 默认关闭），见 [docs/4gray-se8340.md](docs/4gray-se8340.md) 第 10 节。

菜单局刷累计到一定次数后自动做全刷，控制 UI 残影。
RockBase 动画的素材、播放节奏、全刷维护和实机验收步骤见
[docs/rockbase-demo.md](docs/rockbase-demo.md)。

## 量产配置

运行 `idf.py menuconfig`，进入 **RockBase-iot NM-EPD-420 showcase**：

- RF 目标 SSID 留空：扫描到任意 AP 即按展示模式通过。
- 配置目标 SSID：必须连续 3 次找到该 SSID，且 RSSI 达到门限，默认 `-70 dBm`。

## 开源说明

本 Demo 原始版权为 Copyright (c) 2026 Zectrix Lab；RockBase-IoT 对其修改与贡献拥有
Copyright (c) 2026。NM-EPD-420-BW 适配版本采用 [MIT License](LICENSE) 发布。第三方依赖和字库授权见
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。RockBase-iot 名称仅用于标识兼容
硬件，不表示任一方认可另一方。

本工程 fork 自 ZECTRIX NOTE4 墨水屏参考 Demo
[itopinion/zectrix-note4-epd-demo](https://github.com/itopinion/zectrix-note4-epd-demo)
的 `ca285c9` 提交，该仓库由 Zectrix Lab 以 MIT License 发布。本工程不是 Zectrix 官方产品，
也未获 Zectrix Lab 认可；上游来源与商标说明见
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。

本仓库发布在 `RockBase-lab` GitHub 账号下，该账号由 RockBase-IoT 运营。
`RockBase-lab` 是发布账号，不是独立的许可方：RockBase-IoT 对其修改与贡献的
版权仍归 RockBase-IoT。EPD 集成接口见
[docs/EPD_API.md](docs/EPD_API.md)，硬件引脚见
[docs/HARDWARE.md](docs/HARDWARE.md)，测试判定见
[docs/TEST_CRITERIA.md](docs/TEST_CRITERIA.md)。四灰阶实现见
[docs/4gray-se8340.md](docs/4gray-se8340.md)。
欢迎参与改进，提交前请阅读 [CONTRIBUTING.md](CONTRIBUTING.md)。

## 官方链接

- [RockBase-iot NM-EPD-420](https://github.com/RockBase-lab/NM-EPD-420)
- [RockBase IoT Web Flash](https://flash.rockbaseiot.com/)
