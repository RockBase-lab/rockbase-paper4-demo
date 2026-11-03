# KEGM042001M05 / SE8340 四灰阶实现说明

> 适用：清越光电 KEGM042001M05（产品代码 PV420022，规格书 YES-0297-Y01 Y01，2022-06-17）
> 4.2 寸 400×300、驱动 IC **SE8340**、SPI 4 线、FPC 与 NM-EPD-420-BW 同款。
> 分支：`feat/4gray-se8340`

---

## 1. 结论先行

1. **这块屏能出真四灰阶**（黑 / 深灰 / 浅灰 / 白），做法是 2 bit/像素 + 两个图像 RAM 位平面 + 自定义波形 LUT，**不是空间抖动假灰阶**。
2. **换屏不能只换 LUT**：SE8340 走的是 UC8176-V2 命令集（0x11 / 0x44 / 0x45 / 0x3C / 0x22+0x20），原来 SSD1683 那套初始化（0x01 / 0x18 / 0x22=0xD7）在这块屏上完全不适用。分支里已经把两个控制器做成 `zectrix_epd_config_t.controller` 二选一。
3. **真正的风险只有一处：波形**。出厂 OTP 只烧了黑白 LUT，四灰阶必须自己下发 0x32 波形表。分支里内置的是 400×300 / UC8176 类面板的公开波形（Waveshare 4.2" V2，MIT），能出灰阶，但**不是这块屏调过的波形** —— 想要最佳对比度/最低鬼影，得向清越索取该型号的四灰阶 LUT，然后 `zectrix_epd_set_gray4_lut()` 覆盖，不用改代码。

---

## 2. 判定依据：SE8340 = UC8176-V2 命令集

规格书 9.4.1 / 9.4.2 的推荐初始化码逐条对照：

| 规格书命令 | 作用 | UC8176-V2 | SSD1683（旧屏 GYE042A87） |
|---|---|---|---|
| `0x12` | 软复位 | ✅ | ✅ |
| `0x11` `0x01` | RAM 写入模式（厂商用 X−/Y− 反扫） | ✅ | ✅ |
| `0x44` `00 31` | RAM X 起止（0…49 字节 = 400 px） | ✅ | ✅ |
| `0x45` `2B 01 00 00` | RAM Y 起止（299 → 0，反扫） | ✅ | ✅ |
| `0x4E` / `0x4F` | RAM X/Y 计数器 | ✅ | ✅ |
| `0x24` / `0x26` | 两路图像 RAM | ✅ | ✅ |
| `0x3C` `0x80` | 边框波形（仅 partial 表出现） | ✅ | ❌ 无此命令 |
| `0x21` `00 00` | 显示更新控制 | ✅ | ✅ |
| `0x22` `F7` / `FF` + `0x20` | 主激活掩码 + 激活 | ✅ | ✅ |
| `0x01` / `0x18` | MUX / 内置温度传感器 | ❌ 未出现 | ✅（旧驱动在用） |

`0x44/0x45/0x4E/0x4F/0x3C/0x22+0x20` 这一组只存在于 UltraChip UC8176 / UC8151 系列，SSD1683 没有。所以判定：**SE8340 是 UC8176-V2 兼容控制器**，我们按 UC8176 序列驱动它。

### 与厂商样例码的两处有意偏离

| 项 | 厂商样例 | 本实现 | 原因 |
|---|---|---|---|
| 扫描方向 | `0x11=0x01`（X−, Y−），Y 从 299 到 0 | `0x11=0x03`（X+, Y+），Y 从 0 到 299 | 规格书注 1 明确「可按实际扫描模式自定义」。正扫可以让 framebuffer 行序与旧屏完全一致，画布代码不用改。**若实测画面上下翻转，改成 `0x01` + Y 反向即可**（`SetRamArea()` 一处）。 |
| 边框波形 | 未设置（用 OTP 默认） | 全屏刷新 `0x3C=0x05`，partial `0x3C=0x80` | 与 UC8176 参考实现一致，避免边框残影。 |

---

## 3. 四灰阶的硬件原理

### 3.1 像素 → 位平面

每个像素 2 bit，两个 RAM bank 各存 1 bit：

| 逻辑等级 | 2 bit 值 | `0x24`（bit0） | `0x26`（bit1） | 屏幕效果 |
|---|---|---|---|---|
| `ZECTRIX_EPD_GRAY4_BLACK` | `00` | 0 | 0 | 黑 |
| `ZECTRIX_EPD_GRAY4_DARK` | `01` | 1 | 0 | 深灰 |
| `ZECTRIX_EPD_GRAY4_LIGHT` | `10` | 0 | 1 | 浅灰 |
| `ZECTRIX_EPD_GRAY4_WHITE` | `11` | 1 | 1 | 白 |

（该映射与 Waveshare `EPD_4IN2_V2_Display_4Gray()` 的两段打包逻辑逐位一致，已用穷举 + 随机 400 像素行比对验证。）

帧缓冲格式：400×300、行优先、4 像素/字节、字节内 MSB 是左边的像素，**30000 字节**。

驱动器不做整帧缓存：`WriteGray4Plane()` 每次把一行 100 字节展开成 50 字节位平面行直接推 SPI，所以四灰阶刷新**不额外占 RAM**（只多 50 字节栈）。

### 3.2 为什么会多出两个灰阶

黑白刷新用的是 OTP 里的 2 张 LUT（黑←白、白←黑）。四灰阶需要 5 张：

```
LUT0 = VCOM 波形
LUT1 = 目标白     (pixel 11)
LUT2 = 目标浅灰   (pixel 10)
LUT3 = 目标深灰   (pixel 01)
LUT4 = 目标黑     (pixel 00)
```

灰阶靠「脉冲宽度/次数」控制带电粒子停在中间位置，所以这 5 张 LUT 必须来自实测调优，不能算出来。下发方式：

```
0x32  <- 227 字节（LUT0..LUT4 主体 + 收尾）
0x3F  <- 1 字节  （LUT end option）
0x03  <- VGH
0x04  <- VSH1, VSH2, VSL
0x2C  <- VCOM
合计 233 字节 = ZECTRIX_EPD_4GRAY_LUT_BYTES
```

### 3.3 命令序列（`zectrix_epd_refresh_full_4gray()` 内部）

```
HW RESET → busy
0x12                         软复位（把 OTP 波形清掉）
0x21 00 00                   更新控制：正常
0x3C 03                      边框由 LUT 驱动
0x0C 8B 9C A4 0F             booster 软启动
0x32 ... 0x3F 0x03 0x04 0x2C 下发四灰阶波形
0x11 03 / 0x44 / 0x45 / 0x4E / 0x4F    RAM 全屏窗口
0x24 <300 行 × 50B>          bit0 平面
0x26 <300 行 × 50B>          bit1 平面
0x22 CF → 0x20 → busy        四灰阶主激活
```

回到黑白时不需要手动还原因子：`zectrix_epd_refresh_full_1bpp()` 检测到当前模式是 `kGray4` 会先重跑 `InitUc8176Bw()`（含 `0x12` 软复位），OTP 波形自动回载。

---

## 4. 代码改动清单

| 文件 | 改动 |
|---|---|
| `components/zectrix_epd/include/zectrix_epd.h` | 新增 `zectrix_epd_controller_t`、`zectrix_epd_gray4_level_t`、`ZECTRIX_EPD_4GRAY_FRAME_BYTES`(30000)、`ZECTRIX_EPD_4GRAY_LUT_BYTES`(233)；新增 `zectrix_epd_get_config()`、`zectrix_epd_supports_gray4()`、`zectrix_epd_refresh_full_4gray()`、`zectrix_epd_set_gray4_lut()`。 |
| `components/zectrix_epd/zectrix_epd.cc` | 控制器分派（`InitSsd1683` / `InitUc8176Bw` / `InitUc8176Gray4`）；模式状态机 `PanelMode`；`WriteGray4Plane()` 位平面展开；四灰阶 LUT 与 `UpdateGray4()`（`0x22=0xCF`）；UC8176 partial（`0x22=0xFF`）与「每 10 次 partial 强制一次 global」；电源关断沿用 `0x22=0x83`。 |
| `components/zectrix_gray4/` | 新组件：`ZectrixGray4Canvas`（2bpp 画布 + 4×4 Bayer 抖动）、5 个测试场景、`zectrix_gray4_render()`。 |
| `main/app_main.cc` | 主菜单新增 `4-GRAY LAB`（第 3 项），子菜单 5 个场景 + RUN ALL；控制器与菜单项都在 `#if ZECTRIX_EPD_GRAY4_ENABLED` 内。 |
| `main/Kconfig.projbuild` | `ZECTRIX_EPD_PANEL_SSD1683`（默认，黑白）/ `ZECTRIX_EPD_PANEL_UC8176`（四灰阶）；后者是唯一的编译开关。 |
| `main/CMakeLists.txt` / `components/zectrix_gray4/CMakeLists.txt` | 只在 UC8176 配置下引入 `zectrix_gray4`；黑白配置下该组件不编译任何源文件。 |
| `THIRD_PARTY_NOTICES.md` | 记录 Waveshare 四灰阶波形表的 MIT 来源。 |

### API 用法

```c
zectrix_epd_config_t config;
zectrix_epd_get_config(ZECTRIX_EPD_CONTROLLER_UC8176, &config);
zectrix_epd_handle_t epd;
zectrix_epd_new(&config, &epd);

zectrix_epd_power_on(epd);
zectrix_epd_refresh_full_4gray(epd, frame_2bpp, 30000);  // 400x300, 4px/byte
zectrix_epd_power_off(epd);
```

---

## 5. 怎么跑

四灰阶是一个**编译期开关**，不是运行时选项：只有选了 UC8176 面板，四灰阶的驱动、
波形表和菜单项才进固件（细节见第 10 节）。

```bash
# 1. 选新屏控制器（二选一）
#    a) menuconfig: ZECTRIX EPD demo -> 4.2-inch panel controller -> SE8340 / UC8176
#    b) 或直接往 sdkconfig 里加一行：
CONFIG_ZECTRIX_EPD_PANEL_UC8176=y

# 2. 编译烧写（本机已装 ESP-IDF v5.5.4）
idf.py build flash monitor
```

菜单路径：`主菜单 → 4-GRAY LAB (2BPP)`。换回原厂黑白屏时把选择改回
`SSD1683`，`4-GRAY LAB` 与整条四灰阶代码一起消失，无需改代码。

每个场景刷完**画面留在屏上**，耗时和结果打到串口（不覆盖画面，方便肉眼判读）：

```
I (12345) gray4_test: scene ALIGNMENT -> 4-level refresh finished in 4213 ms
```

---

## 6. 测试场景与判读标准

| # | 场景 | 屏幕上是什么 | 判读 |
|---|---|---|---|
| 0 | **ALIGNMENT** | 双线边框、四角 36×36 黑方块、对角线、中心十字、`TOP`/`BOTTOM`/`L`/`R`、50% 棋盘、四级小色块 | **先跑这个**。`TOP` 必须在上、`L` 必须在左（否则扫描方向/镜像错）；四角方块必须实心（位序错会变成竖条）；棋盘必须是 1px 交错（位序错会变成 4px 竖条） |
| 1 | **LEVEL BARS** | 4 条 54px 高的纯色横条 `L0..L3` + 右侧反向参照块 | 四条必须能一眼区分；`L3` 与纸白一致、`L0` 不发灰。相邻两级若几乎同色 → 波形幅度不够 |
| 2 | **RAMP + DITHER** | 上半 4 列纯灰阶（各带 2px 竖线），下半 8 列 Bayer 抖动中间色 | 竖线在四个底色上都必须连续不断（断线 = 行对齐错）；下半 8 级应呈现接近线性的亮度阶梯 |
| 3 | **TEXT** | 同一行字在 L0/L1/L2/L3（L3 反白），再各两段正文 | `L1` 正文可读 = 波形可用；`L2` 边缘发糊属正常，若整行发虚说明脉冲不足 |
| 4 | **GHOSTING** | 1px 黑白棋盘带 + 「PRIOR IMAGE RESIDUE?」+ 四条灰阶 | 先用 `RUN ALL` 连刷（每幅停 2.5 s），观察后一幅里有没有前一幅的轮廓残留 |
| — | **RUN ALL** | 依次连刷 0→4 | 同时看残影 + 总耗时 |

---

## 7. 已知风险与待办

| 级别 | 项 | 说明 / 处理 |
|---|---|---|
| **高** | 波形不是本屏调优值 | 现用 Waveshare 400×300 UC8176 公开波形。若出现「灰阶层次少」「某级偏黑/偏白」「残影重」，需向清越索取该型号 **4 灰阶 LUT 表**，用 `zectrix_epd_set_gray4_lut()` 直接替换。 |
| **高** | `0x32` 是否被 SE8340 接受 | 规格书 9.3 只写「Refer to SE8340 IC Specification」，没给 LUT 细节。若 `ALIGNMENT` 场景整屏无变化/全白，说明 LUT 没被接受 —— 此时先确认 `0x32` 可用（示波器看 SDA 有 233 字节数据），再找原厂要 SE8340 datasheet。 |
| 中 | 温度补偿 | 四灰阶对温度敏感，规格书只给出 0~50 °C 工作范围；四灰阶 LUT 里没有温度分支，低温/高温灰阶会漂。SE8340 支持 I²C 主口读外部温度传感器（规格书 8.x「I2C Signal Master Interface to read external temperature sensor」），后续可按温度切换多套 LUT。 |
| 中 | Booster 参数 | `0x0C=8B 9C A4 0F` 是参考值，对应 VGH/VSH/VSL 档位。若对比度不足，先调这里再调 LUT。 |
| 低 | Partial 次数限制 | 规格书注 4：每 10 次 partial 必须做 1 次 global。已在驱动里强制（`kUc8176PartialLimit`）。 |
| 低 | 深度睡眠 | 目前电源关断只用 `0x22=0x83`，standby 约 40 µA（规格书 8.1）。要压到 2 µA 需补 `0x07 0xA5` 深睡命令，**未实测，故未合入**。 |
| 低 | 画面方向 | 若 `ALIGNMENT` 显示上下翻转，把 `SetRamArea()` 里 `0x11` 改 `0x01` 并把 `0x45`/`0x4F` 的 Y 起点改成 `kHeight-1`、终点 `0`。 |
| 低 | SPI 时钟 | 现用 10 MHz，30 KB 传输约 24 ms，相对秒级波形时间可忽略；UC8176 上限 20 MHz，暂不动。 |

### 验收指标建议

- **客观**：分光计（Eye-One / i1Pro）测 4 级 L*：白 ≥ 70、黑 ≤ 25、级间 ΔL* ≥ 8，黑白反射比 ≥ 8:1（规格书 8.3 只保证 8:1 对比度，四灰阶会略降）。
- **主观**：`ALIGNMENT` 无镜像/断行；`RAMP` 下半 8 级肉眼可分辨 6 级以上；`RUN ALL` 后残影在 1 m 观察距离不可辨。

---

## 8. 一句话总结

屏是 UC8176 系命令集 + 400×300 双 bank RAM，四灰阶的**代码路径已经完全打通并编译通过**；
剩下的唯一变量是「波形表」——先用内置波形点亮验证通道，再拿原厂 LUT 换上去做画质收尾。

---

## 9. 上机反馈与修复（2026-11-03）

### 9.1 为什么「黑白版固件」直接能点亮这块屏

**结论：不是芯片完全兼容，而是本驱动用的每一条命令恰好落在 SSD1683 与 UC8176 的公共子集里，而黑白波形又恰好在 OTP 里。**

逐条对照 `zectrix_epd.cc` 的 SSD1683 初始化 + 刷新序列：

| 命令 | SSD1683 语义 | UC8176 / SE8340 语义 | 实际后果 |
|---|---|---|---|
| `0x12` | SW Reset | SW Reset（规格书 9.4.1 第 3 行） | ✅ 一致 |
| `0x11` | Data Entry Mode | Ram Data Entry Mode | ✅ 一致（参数域也同为 A1/A0） |
| `0x44` / `0x45` | RAM X / Y 起止 | 同（9.4.1 第 6、7 行） | ✅ 一致 |
| `0x4E` / `0x4F` | X / Y 地址计数器 | 同（第 8、9 行） | ✅ 一致 |
| `0x24` / `0x26` | Write RAM BW / RED | Load Global Image（第 10、11 行） | ✅ 一致 |
| `0x3C` | Border Waveform | Border Waveform（9.4.2 第 3 行） | ⚠️ 参数含义不同，但都不影响成像 |
| `0x21` | Display Update Control 1 | Display Update Control 1 | ⚠️ `0x40` 的「RED 旁路」位在 UC8176 上无对应语义，被忽略 |
| `0x22` | Display Update Control 2 | Display Update Control 2 | ✅ **位定义逐位相同** |
| `0x20` | Master Activation | Master Activation | ✅ 一致 |
| `0x01` | Driver Output Control（MUX=300） | **Power Setting（1 字节）** | ⚠️ 多出的 2 字节被丢弃；电源轨没按 UC8176 规范配置 |
| `0x18` | 内置温度传感器选择 | 温度寄存器读命令 | ⚠️ 无副作用，但**温度补偿失效** |
| `0x32` | Write LUT | Write LUT | 关键差异：黑白路径不用它，直接用 OTP |

`0x22` 是决定性的一条。两片 IC 的位定义都是：

```
b7 Enable clock   b3 Display with DISPLAY Mode 2
b6 Enable Analog  b2 Disable Analog
b5 Load temp      b1 Disable OSC
b4 Load LUT(mode1) b0 Disable clock
```

所以 SSD1683 的「全刷快速模式」`0xD7` 在 UC8176 上等价于「载入 OTP LUT(Mode1) → 刷一次 → 关模拟/振荡/时钟」——**一条合法的全局刷新**；
局部刷新用的 `0xFC` 在 UC8176 上等价于「载入 Mode2 LUT → 刷 → 保持上电」——也是合法组合。
再加上这块屏 OTP 里烧的就是黑白波形，于是黑白路径「歪打正着」全通。

代价（能用 ≠ 用对）：

- `0x01` 没按 UC8176 配电源轨 → VGH/VSH/VSL 走默认档，对比度和刷新时间不在最佳点；
- `0x18` 写温度寄存器在 UC8176 上无效 → **整条黑白路径没有温度补偿**，高低温下刷新会发灰；
- 没有 `0x04`(Power ON) / `0x06`(Booster) 的正确时序，长批次可靠性未知。

这也是为什么**四灰阶不能靠「复用旧初始化」实现**：四灰阶必须自己下发 `0x32`，而 OTP 里没有对应波形。

### 9.2 局部刷新「只刷一半」的根因与修法

**根因：丢掉了 OLD 平面（`0x26`）。** 旧实现只把窗口数据写进 `0x24`，并假设「控制器会自己保留上一帧」。
这个假设没有任何依据——规格书 9.4.1 的全局刷新是**两路都写 15000 字节**（`0x24` + `0x26`），
9.4.2 的局部刷新只写 `0x24`，前提是**刚刚做过一次全局刷新**、`0x26` 里就是屏上那幅图。
而本驱动的调用链是 `power_off → power_on → InitBw() → SWRESET`，
每帧 partial 前都会 SWRESET：一旦 SWRESET 不保证 RAM 内容，`0x26` 里就是上一帧的残值/脏值，
差分波形拿到错误的 OLD 平面，于是「这次刷一半，下次刷另一半」。

**修法（`RefreshPartialUc8176()`，不再依赖控制器保留任何东西）：**

```
0x3C 0x80                     边框跟 VCOM
0x21 0x00 0x00                DISPLAY Mode 2
0x22 0xC0 + 0x20 → BUSY       按 9.4.2 先给模拟块上电
0x44/0x45/0x4E/0x4F（全屏）   0..49 字节 / 0..299
0x26 ← shadow（屏上当前这幅） 显式写 OLD 平面，15000 B
   ↓ 把 rect 合并进 shadow
0x24 ← shadow（含新窗口）      显式写 NEW 平面，15000 B
0x22 0xFF + 0x20 → BUSY       局部刷新
```

代价：每帧多 30 KB SPI（10 MHz 下约 24 ms），相对 ~1 s 的波形时间可忽略；换来的是**每一帧都自洽**，
不受 SWRESET、掉电、10 次上限触发全局刷新的影响。

> 原实现的「亚窗口写入」本身不算错（Waveshare 的 `EPD_4IN2_V2_PartialDisplay()` 也是这么干的），
> 但它同时依赖「控制器保留旧帧」这个未经验证的前提。现在两个前提都不需要了。

### 9.3 菜单：滚轮滚动 + 干扰消除

原来 6 个菜单项 × 42 px = 252 px，从 y=46 起画到 y=298，**越过 y=269 的分隔线、压到状态栏上**；
而局部刷新区域又是 `{0, 36, 400, 234}`（只到 y=269），第 6 行被裁掉一半，
剩下的部分要等下一次全刷才出现——这就是「显示有干扰」的来源。

现在的实现：

- 列表区固定 5 行（46…248），超出部分滚动，**光标始终留在窗口内**（到顶/到底才翻页，滚轮手感）；
- 右侧 y=46…248 画滚动条，滑块位置 = 当前窗口在全表里的位置；
- 刷新区域改成 `{0, 44, 400, 216}`，正好覆盖列表区；
- `RefreshPartial()` 遇到 `ESP_ERR_INVALID_STATE`（例如刚从四灰阶返回、基线失效）自动降级为全刷，
  不再出现「按了没反应」的假死。

### 9.4 上机验证顺序

1. `4-GRAY LAB → ALIGNMENT`：四角方块 / TOP-L-R 方向 / 1px 棋盘 —— 判位序与方向；
2. `DISPLAY GALLERY → PARTIAL / FOOTPRINTS`：6 步脚印必须**每步一次刷完**，不再出现半幅；
3. 主页按住 UP/DOWN 连续移动 8 次以上：菜单滚动应平滑、第 6 项完整可见、无残影；
4. 串口确认 `partial refresh finished in ... ms: ESP_OK` 连续出现，第 10 次后出现一次 `full refresh`。

### 9.5 耗时：四灰阶 5703 ms vs 黑白全刷 2069 ms 是否正常

**正常，而且账算得平。** 时间全部花在波形上，不是软件。

规格书 8.1 / 8.3 给出的面板指标是 **`Image update time` = 5 sec typ @ 23 °C**。
实测 5703 ms 与之相差 14%，差值来自波形相位数的差别：

| 项 | 数值 | 来源 |
|---|---|---|
| 四灰阶 LUT 相位帧数 | **116 帧**（5 个 LUT 各 6 个 phase，帧数 57 / 24 / 19 / 12 / 2 / 2） | 本文件第 53 行的 `kDefaultGray4Lut`，`b & 0x3F` 即帧数 |
| 反推帧周期 | 5703 ms ÷ 116 ≈ **47 ms/帧**（300 行 → 155 µs/行） | 实测 |
| 规格书 5 s 折算 | 5000 ms ÷ 47 ms ≈ 106 帧 | 规格书 8.3 |
| 黑白全刷 | 2069 ms ≈ 44 帧 × 47 ms | 实测 + OTP 波形 |

也就是说：**四灰阶比黑白慢的倍数 = 波形帧数比 116 : 44 ≈ 2.6×，实测 2.76×，吻合。**
这跟数据量无关（30 KB 走 SPI 只要 24 ms，占比 0.4%）。

软件侧可回收的部分很小：

| 可优化项 | 量级 | 说明 |
|---|---|---|
| 每帧做了两次初始化 | ~100 ms | `power_on()` 先跑 `InitUc8176Bw()`，紧接着 `refresh_full_4gray()` 又跑 `InitUc8176Gray4()`（两次 HW reset + SWRESET + LUT 上传）。可合并，省 2%。 |
| 逐行 50 B 的 SPI 事务 | ~150 ms | `WriteGray4Plane()` 每行一次 `SendBytes()`，两平面共 600 次事务。改成 15 KB 整平面一张 DMA 可省一半。 |
| 换原厂 LUT | **可达 -700 ms** | 原厂按本屏调的四灰阶波形大概率相位更短（规格书 5 s 折 106 帧 vs 现在 116 帧）。这是唯一有意义的优化方向。 |

> 结论：5.7 s 是这块屏四灰阶的物理下限附近。想快只有三条路：① 原厂 LUT；
> ② 非必要不用四灰阶，交互界面走黑白局部刷新（约 1 s）；③ 接受残影用 Mode2 局部波形跑四灰阶
> （规格书允许，但每 10 次必须回一次 global）。
>
> 串口每次会打印 `4-level breakdown: init X ms, plane0 Y ms, plane1 Z ms, waveform W ms`，
> 四段之和即总耗时，可直接确认是不是波形吃掉全部时间。

---

## 10. 构建结构：四灰阶只在四灰阶屏配置下编译（2026-11-03）

### 10.1 一个开关贯穿 Kconfig → 头文件 → CMake

```
main/Kconfig.projbuild  choice ZECTRIX_EPD_PANEL
        ├── ZECTRIX_EPD_PANEL_SSD1683  (default)  ──►  CONFIG_ZECTRIX_EPD_PANEL_SSD1683=y
        └── ZECTRIX_EPD_PANEL_UC8176              ──►  CONFIG_ZECTRIX_EPD_PANEL_UC8176=y
                                   │
                                   ▼
zectrix_epd.h   ZECTRIX_EPD_UC8176_ENABLED  = 1 / 0
                ZECTRIX_EPD_GRAY4_ENABLED   = ZECTRIX_EPD_UC8176_ENABLED
                                   │
        ┌──────────────────────────┼──────────────────────────┐
        ▼                          ▼                          ▼
zectrix_epd.cc               zectrix_gray4/CMakeLists   main/CMakeLists + app_main.cc
驱动侧条件编译                 未启用则 register 空组件、   未启用则不 REQUIRES
                                不编译任何 .cc              该组件、菜单无 4-GRAY LAB
```

### 10.2 两种配置下固件里到底有什么

| 内容 | SSD1683（默认，黑白） | SE8340 / UC8176（四灰阶） |
|---|---|---|
| `kDefaultGray4Lut`（233 B 波形表） | **不链接** | 链接 |
| 2bpp 位平面展开 `ExtractGray4Nibble` / `BuildGray4PlaneByte` / `WriteGray4Plane` | **不编译** | 编译 |
| `InitUc8176Bw` / `InitUc8176Gray4` / `UpdateGray4` / `RefreshPartialUc8176` | **不编译** | 编译 |
| `zectrix_gray4` 组件（画布 + 5 个场景） | **0 个编译单元** | 2 个编译单元 |
| 主菜单 `4-GRAY LAB` | **不出现**（菜单 5 项） | 出现（菜单 6 项） |
| `UpdateFull` / `UpdatePartial` 的 `0x22` 掩码 | 固定 `0xD7` / `0xFC` | 运行期按控制器选 `0xF7`/`0xD7`、`0xFF`/`0xFC` |
| `zectrix_epd_new(UC8176)` | 返回 `ESP_ERR_INVALID_ARG` | 正常 |
| 四条四灰阶 API | 保留符号，返回 `ESP_ERR_NOT_SUPPORTED` | 实实现 |

保留符号而不是整段删除，是为了让上层代码（含外部集成方）用同一份源码在两个配置下都能编译通过，
只是运行时拿到 `ESP_ERR_NOT_SUPPORTED`。

### 10.3 为什么用 CMake 里的组件判断、而不是只在 C++ 里 `#if`

ESP-IDF 会把 `components/` 下**所有**组件都参与构建，不管有没有被别的组件 `REQUIRES`。
所以仅靠 `app_main.cc` 里的 `#if` 只能让菜单项消失，`zectrix_gray4_canvas.cc` /
`zectrix_gray4_test.cc` 依旧会被编译进镜像（代码虽然被链接器回收，编译时间和警告噪音照旧）。
`components/zectrix_gray4/CMakeLists.txt` 开头直接短路，才是真正“不编译”。

### 10.3.1 ⚠ 两个 CMake 坑，都实测踩过

**坑一：组件 CMakeLists 里读不到 `CONFIG_*`。**
第一次写的是 `if(NOT CONFIG_ZECTRIX_EPD_PANEL_UC8176)`，**两种配置下都取到假值**。
`if(CONFIG_X)` 对未定义变量恒假、`if(NOT CONFIG_X)` 恒真，**不报错、静默走错分支**。
结果 UC8176 配置里 `zectrix_gray4` 被注册成空组件，紧接着编译报：

```
fatal error: zectrix_epd.h: No such file or directory
Compilation failed because zectrix_gray4_test.h (in "zectrix_gray4" component)
includes zectrix_epd.h ... not in the requirements list of "zectrix_gray4"
```

**坑二：`idf_build_get_config()` 也不能用。**
它是正解的样子，但 ESP-IDF 会用 `tools/cmake/scripts/component_get_requirements.cmake`
以 **script 模式先把每个组件 CMakeLists 跑一遍**来收集 `REQUIRES`，那一遍里只有
`idf_build_get_property()`，没有 `idf_build_get_config()`，直接报
`Unknown CMake command "idf_build_get_config"`。

**最终写法**：script 模式和正式配置 pass 唯一都有的东西是 build 属性 `SDKCONFIG`
（sdkconfig 的文件路径），所以开关从**文件内容**取。逻辑放在
`cmake/zectrix_panel_switch.cmake`，两个 CMakeLists 各自 `include` 一次：

```cmake
# cmake/zectrix_panel_switch.cmake
idf_build_get_property(zectrix_sdkconfig SDKCONFIG)
file(STRINGS "${zectrix_sdkconfig}" zectrix_panel_switch_line
     REGEX "^CONFIG_ZECTRIX_EPD_PANEL_UC8176=")
if(zectrix_panel_switch_line)
    set(zectrix_panel_uc8176 TRUE)
else()
    set(zectrix_panel_uc8176 FALSE)
endif()
```

```cmake
# components/zectrix_gray4/CMakeLists.txt
include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/zectrix_panel_switch.cmake")
if(NOT zectrix_panel_uc8176)
    idf_component_register()   # 空组件：不编译、不导出 include
    return()
endif()
```

Kconfig 只会写出 `CONFIG_...=y` 或 `# CONFIG_... is not set` 两种形式，
所以对赋值行做 REGEX 匹配就够了，`=n` 时匹配不到、变量为空即关闭。

### 10.4 验证方法

编译日志里 `zectrix_gray4` 一定会出现（组件列表、空组件的安装目标），
所以判据要看 **ninja 的编译规则** 和 **map 里的符号**，不是 grep 日志：

```bash
# 黑白配置（SSD1683）
grep -n "CONFIG_ZECTRIX_EPD_PANEL" build/config/sdkconfig.h
grep -c "zectrix_gray4_.*\.cc\.obj" build/build.ninja      # 期望 0
grep -c "zectrix_gray4_render\|InitUc8176Gray4\|RefreshPartialUc8176" \
     build/zectrix_epd_demo.map                             # 期望 0

# 四灰阶配置（UC8176）
grep -c "zectrix_gray4_.*\.cc\.obj" build/build.ninja      # 期望 2
grep -c "zectrix_gray4_render\|InitUc8176Gray4" build/zectrix_epd_demo.map  # >0
```

实测两种配置均 `Project build complete`（ESP-IDF v5.5.4）：

| 配置 | bin 大小 | gray4 obj 规则 | 4 灰阶符号 |
|---|---|---|---|
| SSD1683 | `0xe37c0` | 0 | 全部不存在 |
| UC8176 | `0xe50c0` | 2 | 都在 |

差 6.3 KB，就是四灰阶波形表 + 2bpp 展开 + 画布和测试场景。

