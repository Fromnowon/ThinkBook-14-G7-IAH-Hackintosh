<h1 align="center">ThinkBook 14 G7+ IAH</h1>

<p align="center"><strong>macOS Tahoe 26.0 · Intel Core Ultra 9 285H · Arc 140T</strong></p>

<p align="center"><strong>简体中文</strong>　/　<a href="README.en.md">English</a></p>

<p align="center">
  <a href="#适配进度">适配进度</a> ·
  <a href="#待机实测">待机实测</a> ·
  <a href="#已知问题">已知问题</a> ·
  <a href="#下一步计划">下一步计划</a> ·
  <a href="https://github.com/Fromnowon/ThinkBook-14-G7-IAH-Hackintosh/issues/1">实机讨论 ↗</a>
</p>

这台 ThinkBook 已能在内屏上运行 **3072 × 1920、120 Hz 的硬件加速桌面**，也能进入 S0ix 低功耗待机。OpenCore 1.0.8 从外置 U 盘启动，内置盘保留原厂 Windows 11 引导。当前重点是桌面掉帧和无外设时的整晚耗电。

**同款 21TK 免编译安装包**　下载 Release 中的 `ThinkBook-21TK-Tahoe-25A354-v0.1.0.zip`。Windows 运行 `Prepare-Windows.cmd` 生成引导 USB 所需的 EFI，进入 Tahoe 后运行 `Install.command` 安装预编译的 Arc 140T 加速驱动。[下载与校验值](https://github.com/Fromnowon/ThinkBook-14-G7-IAH-Hackintosh/releases/tag/v0.1.0-21tk-25A354) · [安装和回滚步骤](release/START-HERE.md)

**实测基线 · 2026-12-01**<br>
机型 `21TK` · BIOS `R6CN24WW` · Tahoe `25A354` · 天马 `TMA2061` eDP 内屏。以下数据均来自这一台机器。

![ThinkBook 实机上内建显示器选择 120 Hz，旁边为 Tahoe 26.0 系统信息](assets/thinkbook-120hz.png)

*2026-12-01 实机截图。内建面板配置为 `TL145MDXP02`，系统设置显示 120 Hz。*

**同机型复核材料**　[OpenCore 配置、ACPI 与网络补丁使用说明](reference/README.md) · [120 Hz 前后日志](reference/evidence/display-120hz.txt) · [对应时钟补丁](reference/patches/graphics/120hz-clock.patch)

## 适配进度

| 硬件 | 已验证的表现 |
| :--- | :--- |
| **Arc 140T 核显** | XeGfx 与 XeMTL 驱动 WindowServer 硬件合成。内屏以 120 Hz 运行，使用 HBR3 ×4 无压缩链路。 |
| **S0ix 睡眠** | 已测得 S0ix 驻留和 GPU 恢复。物理电源键唤醒在重复测试中仍会失败。 |
| **I219-V 有线网卡** | 可协商千兆链路，睡眠时相应硬件单元可以断电。 |
| **BE200 无线与蓝牙** | Wi-Fi 可关联并获得 IP，睡中进入 D3hot，醒后自动重连。板载蓝牙已启用。 |
| **Goodix 触控板** | GXTP5100 使用 GPIO 中断，I2C 控制器与触控板均通过睡醒测试。 |
| **Realtek 音频** | ALC257 通过 SimpleHDA 与 AppleALC 驱动，本机验证的布局为 `layout-id=18`。 |

<details>
<summary>展开查看设备 ID 与 120 Hz 调试记录</summary>

本机使用 Arrow Lake-H 平台。Arc 140T 的 PCI ID 为 `8086:7D51`，I219-V 为 `8086:57A1`，BE200 为 `8086:272B`。

天马面板切换到 120 Hz 时，硬件实际像素时钟与请求值仅差 **1 kHz**。旧驱动要求两者完全相等，因而把硬件已成功应用的模式判为失败。

</details>

## 待机实测

| 测试条件 | 实测结果 |
| :--- | :--- |
| **插电短睡** · 满电、保留外设 | 外置 USB-C 功率计读数 **1.60–1.61 W**。短睡测试中，CPU 封装 C10 驻留约 **99%**，平台 SLP_S0 驻留约 **91–93%**。 |
| **纯电池过夜** · 连接 USB Hub、U 盘、USB 网卡和接收器 | **7.35 小时，电量 92% → 83%**，平均每小时下降约 **1.22 个百分点**。期间发生 5 次后台唤醒（DarkWake），每次都自行回到 S0ix。 |

这次过夜测试结束时需要强制重启。随后启用 EC 唤醒的配置通过了一次 **61 秒短睡**，但同配置再次入睡后，电源键、键盘和开盖均未能唤醒机器。

## 已知问题

### 背景重绘时，120 Hz 桌面的实际翻页率会下降

系统设置位于前台，窗口位置固定，屏幕角落保持同一处动画。仅改变下层测试窗口是否持续重绘，得到以下整屏翻页率。

| 下层窗口静止 | 下层窗口持续重绘 |
| :---: | :---: |
| **99.4–106.5 帧/秒** | **47.5–50.6 帧/秒** |

把 Finder 放在相同位置也能复现。触发条件已明确，合成过程中哪一步占时最多仍在定位。

### 唤醒与外设

- **开盖唤醒。** 盖子和电源键共用一个 EC 事件。单独启用开盖唤醒的实验曾在入睡后 **17 ms** 触发误醒，电源键和开盖唤醒的可靠性仍在测试。
- **仍待实机验收。** BayHub SD 读卡器的冷启动读卡，以及 ELAN 指纹的用户态解锁。

## 下一步计划

- [ ] **复测整晚睡眠。** 固定系统和驱动版本，对比有、无 USB 外设的等长电池测试。记录电量、后台唤醒次数和 SLP_S0 驻留，检查次日电源键能否恢复桌面。
- [ ] **定位合成耗时。** 用上面的窗口布局交替测试静止与更新背景，同步记录翻页间隔、WindowServer 每次提交的绘制次数，以及背景采样和模糊的耗时。
- [ ] **验证外设并整理补丁。** 分别测试 SD 冷启动和指纹解锁。为已验证的改动整理上游版本、板级补丁、测试条件和回滚方法。

## 上游项目

| 领域 | 项目与贡献 |
| :--- | :--- |
| 图形 | XeGfx 驱动、显示与渲染补丁，以及另一台 ThinkBook 的 framebuffer 和 Metal 实测。[WTLIntelGfx](https://github.com/watchthelight-labs/WTLIntelGfx) · [ArrowWhatever](https://github.com/Mountainatic/ArrowWhatever) · [samwu07 的 ThinkBook 14+](https://github.com/samwu07/xegfx-thinkbook14plus-mtl) |
| 引导与待机 | [OpenCorePkg](https://github.com/acidanthera/OpenCorePkg) · [S0ixStandby](https://github.com/labrouss/S0ixStandby) |
| 网络 | [IntelMausiEthernet](https://github.com/Mieze/IntelMausiEthernet) · [Eric-AirportItlwm](https://github.com/Ersiter/Eric-AirportItlwm) |
| 输入与音频 | [VoodooI2C](https://github.com/VoodooI2C/VoodooI2C) · [SimpleHDA](https://github.com/laobamac/SimpleHDA) · [AppleALC](https://github.com/acidanthera/AppleALC) |
