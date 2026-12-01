<h1 align="center">ThinkBook 14 G7+ IAH</h1>

<p align="center"><sub><strong>macOS Tahoe 26.0</strong> · Core Ultra 9 285H · Arc 140T　|　<strong>简体中文</strong> · <a href="README.en.md">English</a></sub></p>

<p>
  <picture>
    <source media="(max-width: 520px)" srcset="assets/wake-milestone-mobile.svg">
    <img src="assets/wake-milestone.svg" width="100%" alt="2026-12-01 最新进展：睡眠唤醒已修复。合盖进入 S0ix，短睡后按电源键或开盖都能恢复桌面。">
  </picture>
</p>

<p>
  <a href="https://github.com/Fromnowon/ThinkBook-14-G7-IAH-Hackintosh/releases/tag/v0.1.0-21tk-25A354"><picture>
    <source media="(max-width: 520px)" srcset="assets/release-mobile.svg">
    <img src="assets/release.svg" width="100%" alt="最新发布：v0.1.0 预发布版。21TK 免编译安装包提供外置 USB 引导准备、Arc 140T 驱动和回滚工具，适用 Tahoe 26.0（25A354）。">
  </picture></a>
</p>

<p align="center">
  <picture>
    <source media="(max-width: 520px)" srcset="assets/compatibility-snake-mobile.svg">
    <img src="assets/compatibility-snake.svg" width="100%" alt="日用适配矩阵：100 格寄存器像素蛇，90% 已可用（PASS），7% 已知不足（WARN），3% 待验证（TODO）。">
  </picture>
</p>

| 日用适配估计 | 包含哪些功能 |
| --- | --- |
| 🟩 **90% 已可用** | **显示与输入**：Arc 140T 驱动 3072 × 1920 @ 120 Hz 内屏并支持 `B1` 跨重启亮度记忆；Goodix `GXTP5100`（GPIO 中断、防跳点与 `I2C0` LPSS D3 PM 唤醒）、内建键盘、亮度键与电池正常。<br>**联网与声音**：I219-V v4 千兆有线（归位内建 `en0`）、BE200 Wi-Fi 7（`en2` 关联与 D3hot 重连）及蓝牙 `v2.5.3`、`ALC257`（`SimpleHDA + AppleALC`）、`UTBMap`（XHCI 11 + TXHC 2）。<br>**引导与睡眠**：外置 U 盘 OpenCore 1.0.8 默认 `3s` 引导并保留原厂 Win11，开机默认常驻 `mode=3` S0ix 挂起，`ECWK + ThinkBookECWake v1.1.0` 已打通电源键与开合盖唤醒。 |
| 🟥 **7% 已知不足** | **流畅度**：前台焦点触发 `Liquid Glass` 实时模糊链叠加软件光标时，Dock 与指针同步掉帧（切走焦点可恢复 `80–90 帧/秒`）。<br>**待机耗电**：早期带 USB Hub 等外设过夜约 `1.22%/h`，仍有剩余 `11` 项 PMC 阻塞域待压降。 |
| 🟨 **3% 待验证** | **外设实验**：ELAN 用户态指纹解锁（`RidgeKey 1.1.1`）、BayHub SD 读卡器冷启动读卡。<br>**长睡与补丁**：修复唤醒并拔除外设后的纯电池整晚续航复测，以及 `XeMTL` 描述符快照加速与 `C1` 硬件光标补丁上机实测。 |

<p align="center"><sub><a href="#同款安装">同款安装</a>　·　<a href="#实机记录">实机记录</a>　·　<a href="#后续验证">后续验证</a></sub></p>

## 同款安装

适用机型为 **21TK**，目标系统为 **Tahoe 26.0（25A354）**。下载 `ThinkBook-21TK-Tahoe-25A354-v0.1.0.zip`，在 Windows 上运行 `Prepare-Windows.cmd` 准备外置引导 U 盘，进入 Tahoe 后运行 `Install.command` 安装图形加速。

<sub><a href="https://github.com/Fromnowon/ThinkBook-14-G7-IAH-Hackintosh/releases/download/v0.1.0-21tk-25A354/ThinkBook-21TK-Tahoe-25A354-v0.1.0.zip">直接下载安装包（116 MiB）</a> · <a href="https://github.com/Fromnowon/ThinkBook-14-G7-IAH-Hackintosh/releases/download/v0.1.0-21tk-25A354/SHA256SUMS.txt">SHA-256 校验文件</a> · <a href="release/START-HERE.md">完整安装与回滚步骤</a> · 注：v0.1.0 发布包范围早于 ThinkBookECWake v1.1.0 物理唤醒与 B1 跨重启背光记忆验收。</sub>

## 实机记录

实测基线：`21TK`，BIOS `R6CN24WW`，Tahoe `25A354`，天马 `TMA2061` 内屏，`MacBookPro16,2` 机型身份。OpenCore `1.0.8` 从外置 U 盘默认 `3s` 引导 Tahoe（内置盘原厂 Win11 零改动），生产 `EFI/` 已收敛为 `107` 项 / `32.56 MiB` 零孤儿树（`12` 张 Darwin 隔离 ACPI 表、`29` 项启用 Kext），与启动 U 盘 SHA-256 逐文件一致。

### 睡眠与待机

| 测试条件 | 实测结果 |
| :--- | :--- |
| **插电短睡**<br><sub>满电、保留外设</sub> | 蓝牙与 `ALC257` 声卡全启用后，外置 USB-C 功率计读数降至 **1.60–1.61 W**；CPU 封装 C10 驻留约 **99%**，平台 SLP_S0 驻留 **91.47%–92.74%**。 |
| **纯电池过夜**<br><sub>连接 USB Hub、U 盘、USB 网卡与接收器</sub> | 在开机默认常驻 `mode=3` 下 **7.35 小时电量 92% → 83%**（约 **1.22%/h**；含强启亮屏共 `7.93 h` 均功 **1.56 W**），期间 5 次 DarkWake 均自主回睡零崩溃。 |

过夜测试沿用早期唤醒配置，结束时需要强制重启。随后在 `SSDT-ECWAKE-ThinkBook.aml`（`ECWK`）+ `ThinkBookECWake v1.1.0`（睡前排空 `_Q47`）及 `XeGfx` 自旋锁与常驻 `mode=3` 加固下，两次人工测试分别通过电源键（`3.374 s`）和开盖（`3.481 s`）稳定唤醒并保持 `mode=3`；去外设纯电池整晚复测待执行。

### 桌面流畅度

系统设置位于前台，窗口位置固定，屏幕角落保持同一处动画。仅改变下层测试窗口是否持续重绘，得到以下整屏翻页率。

| 下层窗口静止 | 下层窗口持续重绘 |
| :---: | :---: |
| **99.4–106.5 帧/秒** | **47.5–50.6 帧/秒** |

**根因已定位**：前台焦点激活 Tahoe `Liquid Glass` 实时背景捕获与模糊链时，`WindowServer` 主合成缓冲从失焦 `4–6 Pass / 11–13 Draw` 升至 `43–45 Pass / 147–149 Draw`（单次提交绘制量约 `5.6×`），叠加软件光标（`swcursor=1`）导致 Dock 与指针同步掉帧；将焦点切离（窗口仍可见）即可恢复至 `80–90 帧/秒`。`XeMTLDriver` 描述符快照优化与 `XeGfx` `C1` 硬件光标快径补丁已完成离线单测，待上机验证。

<details>
<summary>查看 120 Hz 实机截图</summary>

![ThinkBook 实机上内建显示器选择 120 Hz，旁边为 Tahoe 26.0 系统信息](assets/thinkbook-120hz.png)

<sub>2026-12-01 实机截图。内建面板配置为 `TL145MDXP02`，系统设置显示 120 Hz；`B1` 跨重启亮度记忆已通过 `88%` / `31%` 双闭环验收。</sub>

</details>

<details>
<summary>查看八项硬件与平台边界的实测信息</summary>

| 硬件 | 已验证的表现 |
| :--- | :--- |
| **Arc 140T 核显** | `XeGfx 0.0.44` 与 `XeMTL` 驱动 120 Hz（HBR3 ×4 无压缩）合成；`XeGfxDisplay 0.5-m3d` 实现 `B1` 跨重启亮度记忆；已修复启动期 `idr_preload` 关抢占 Panic。 |
| **S0ix 睡眠与唤醒** | 开机默认常驻 `mode=3` S0ix 挂起，`C10: 99%`、`91%–93%` `SLP_S0`；`ECWK` + `ThinkBookECWake v1.1.0` 已打通电源键与开合盖唤醒。 |
| **I219-V 有线网卡** | `I219V24-K1Fix v4` 协商千兆链路并归位内建 `en0`（`IOBuiltin=Yes`），睡中协同门控 `GBE` 与 `PSF4`。 |
| **BE200 无线与蓝牙** | `AirportItlwm-25A354-OUI`（`en2`）+ `-s0ixwifipm` 睡后自动重连；蓝牙 `v2.5.3 + BlueToolFixup v2.7.5` 根治 `bluetoothd` 32s 崩溃且零睡眠阻塞。 |
| **Goodix 触控板** | `GXTP5100` 使用原生 GPIO 中断并修正单帧跳点，`I2C0` 启用 PCI D3 PM 消除 LPSS 睡眠阻塞且唤醒正常。 |
| **Realtek 音频** | `ALC257` 通过 `SimpleHDA 1.0.2 + AppleALC 1.9.8`（`layout-id=18`）驱动，输入输出正常且睡中降低约 `0.44 W`。 |
| **键盘、USB 与身份** | `VoodooPS2Keyboard` + `BrightnessKeys` + `ReYogaSMC`、`UTBMap`（XHCI 11 + TXHC 2）、电池、RGB 摄像头与 `MacBookPro16,2` 机型身份均正常。 |
| **已知平台边界** | 固件无原生 S3 且不支持 S4 写盘休眠；NPU（`VPU0`）、`ISHD` 传感器集线器、红外摄像头与 SST 阵列麦克风无驱动。 |

<details>
<summary>展开查看设备 ID 与 120 Hz 调试记录</summary>

本机使用 Arrow Lake-H 平台。Arc 140T 的 PCI ID 为 `8086:7D51`，I219-V 为 `8086:57A1`，BE200 为 `8086:272B`，`I2C0` 为 `8086:7778`，声卡为 `8086:7728` / `10EC:0257`。

天马面板切换到 120 Hz 时，硬件实际像素时钟与请求值仅差 **1 kHz**。旧驱动要求两者完全相等，因而把硬件已成功应用的模式判为失败。

</details>

</details>

<sub><a href="reference/README.md">板级配置与网络补丁</a> · <a href="reference/evidence/display-120hz.txt">120 Hz 前后日志</a> · <a href="reference/patches/graphics/120hz-clock.patch">时钟补丁</a> · <a href="https://github.com/Fromnowon/ThinkBook-14-G7-IAH-Hackintosh/issues/1">同机型讨论</a></sub>

## 后续验证

- [ ] **去外设纯电池长睡与 PMC 压降。** 拔除 USB 外设复测整晚 `mode=3` 电池消耗、DarkWake 次数与次日电源键唤醒，并排查剩余 `11` 项 PMC 阻塞域。
- [ ] **上机实测掉帧与硬件光标补丁。** 在最新 `XeGfx`/`XeMTL` 基线上实机验证描述符快照加速补丁与 `C1` 硬件光标快径，对比前台设置获焦帧率改善。
- [ ] **验证实验外设并同步公开仓快照。** 单变量实测 BayHub SD 冷启动读卡（`CtlnaSDXC`）与 ELAN 指纹（`RidgeKey 1.1.1`），并将 `12` 张 SSDT、`ThinkBookECWake v1.1.0` 与 `B1` 补丁同步至公开参考目录与下一版安装包。

## 上游项目

| 领域 | 项目与贡献 |
| :--- | :--- |
| 图形 | XeGfx 驱动、显示与渲染补丁，以及另一台 ThinkBook 的 framebuffer 和 Metal 实测。[WTLIntelGfx](https://github.com/watchthelight-labs/WTLIntelGfx) · [ArrowWhatever](https://github.com/Mountainatic/ArrowWhatever) · [samwu07 的 ThinkBook 14+](https://github.com/samwu07/xegfx-thinkbook14plus-mtl) |
| 引导与待机 | [OpenCorePkg](https://github.com/acidanthera/OpenCorePkg) · [S0ixStandby](https://github.com/labrouss/S0ixStandby) |
| 网络 | [IntelMausiEthernet](https://github.com/Mieze/IntelMausiEthernet) · [Eric-AirportItlwm](https://github.com/Ersiter/Eric-AirportItlwm) |
| 输入与音频 | [VoodooI2C](https://github.com/VoodooI2C/VoodooI2C) · [SimpleHDA](https://github.com/laobamac/SimpleHDA) · [AppleALC](https://github.com/acidanthera/AppleALC) |
