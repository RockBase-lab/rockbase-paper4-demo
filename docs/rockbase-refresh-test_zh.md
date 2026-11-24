# RockBase 动画局刷对比测试

测试分支：`test/rockbase-partial-refresh`；版本：`1.2.1-test.1`。
目标屏幕：NM-EPD-420-BW，400×300，工程现有 SE8340 / UC8176 配置。

## 设备操作

进入 `DISPLAY GALLERY`。正常展示选择 `ROCKBASE DEMO / STREAM`；`ROCKBASE / BASELINE TEST` 保留原流程对照。WINDOW 已在实物上出现缺图和明显残影，默认禁用，仅供显式开启后的研究测试。三种策略使用同一份 17 帧素材：

| 入口 | 激活流程 | RAM 传输 | 移动帧目标间隔 |
| --- | --- | --- | --- |
| ROCKBASE / BASELINE TEST | 每帧 C0 → FF | 两个完整帧缓冲 | 600ms |
| ROCKBASE DEMO / STREAM | 首次 C0 → FC，之后 FC | 两个完整帧缓冲 | 400ms |
| ROCKBASE / WINDOW TEST（默认关闭） | 同 STREAM | 仅变化字节的包围矩形，两套 RAM | 400ms |

400ms 是播放调度目标，实际受屏幕 BUSY 耗时限制；不会在 BUSY 时提交下一帧，也不会为追赶进度丢帧。首帧全刷，随后 16 帧局刷，包含最后的品牌页；末帧刷新完成后保持 3600ms。实验模式遇到完全相同的帧只等待，不重复驱动屏幕。

单击按键或长按 OK 退出，长按 DOWN 关机。离开动画会关闭面板、恢复 BASELINE 和默认 10 次局刷维护策略；正常开机默认不执行自动对比。

## 本轮实现与边界

- 不修改 OTP 波形、驱动电压、温度设定和 SPI 时钟。0xFC 保留时钟/振荡器相关状态，仍包含关闭模拟电源的动作，不能解释为模拟电源一直开启。
- WINDOW 只承诺缩减 RAM 写入范围；控制器的实际光学驱动范围和残影表现仍需观察。变化区域按 8 像素列对齐，旧图取自驱动 shadow，新图取自当前帧，避免把下一帧误写到旧图 RAM。
- 逐字节合并代替逐像素复制；修复到达局刷维护上限时全刷旧 shadow、漏掉本次请求的问题。
- 逐帧记录白转黑、黑转白的像素数，供后续评估残影触发条件。当前没有引入未经实测的翻转次数阈值，也未改变其他场景的默认清屏策略。
- 一旦 SPI 失败或 BUSY 超时，旧图基线失效，必须成功全刷后才能再次局刷。

## 自动对比与日志

先在 menuconfig 的 `ZECTRIX EPD demo` 选择 `SE8340 / UC8176` 屏幕，再启用 `Run RockBase comparison once after boot`（`CONFIG_ZECTRIX_EPD_REFRESH_BENCH_AUTORUN=y`），以 `esptool --after no_reset` 烧录后，用下方脚本复位并采集 115200 波特率串口日志（依赖 ESP-IDF Python 环境中的 pyserial）。端口以实际设备为准，本次设备为 COM19。默认 BASELINE/STREAM 各运行一次；只有另行启用 `CONFIG_ZECTRIX_EPD_WINDOW_EXPERIMENT` 才包含 WINDOW。已知该模式在当前屏幕显示不合格，不能用于展示。完成后恢复默认策略并返回主菜单。按键可以中止；日志分析会拒绝不完整或失败的对比。

```powershell
python tools/capture_refresh_benchmark.py --port COM19 --output path/to/serial.log
python tools/analyze_refresh_log.py path/to/serial.log --json path/to/result.json
```

日志按 `profile` 和 `frame` 区分，`total_us` 是驱动调用耗时；`setup_us` 含首次 C0 的 BUSY 等待，`old_us/new_us` 含地址设置和 RAM 传输，`waveform_us` 包含激活命令及随后的 BUSY 等待。它不是相机测得的光学稳定时间。分析分别列出首帧全刷和后续局刷，不把两者混在一起求均值。

测试后关闭 AUTORUN 并重新构建/烧录，设备恢复普通菜单启动。确认残影时重点比较早期小变化帧、黑白面积变化最大的帧和最终品牌文字；至少观察连续三轮，并保持相近环境温度。首次全刷和退出后的菜单全刷不计入动画中途闪烁。

## 可重复验证

```bash
python3 tests/run_host_tests.py
python3 tests/test_refresh_log.py
```

主机测试覆盖 200 组随机变化、17 帧素材还原、变化窗口边界、旧/新 RAM 内容、激活序列、维护全刷不丢帧、传输失败和 BUSY 超时恢复。主机模拟无法判定残影、对比度或光学刷新速度。

17 帧素材的后 16 帧，每套 RAM 的窗口数据为 166272 字节，完整帧为 240000 字节，减少 30.72%；两套 RAM 共 332544 对 480000 字节。这不是刷新加速百分比。

实测 STREAM 平均局刷约 481ms，相比原流程约 685ms，减少约 29.7%；稳态约 475ms，动画实际帧间隔约 500ms。WINDOW 虽然平均约 476ms，但显示不合格，因此默认关闭。完整证据见 [实测记录](refresh-results/README_zh.md)。
