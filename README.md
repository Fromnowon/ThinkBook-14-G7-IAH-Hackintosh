# ThinkBook 14 G7+ IAH 上的 macOS Tahoe

**简体中文** · [English](README.en.md)

这台联想 ThinkBook 14 G7+ IAH 已在 macOS Tahoe 26.0 上用 Arc 140T 驱动 **3072 × 1920、120 Hz 的加速桌面**，并能进入 S0ix 低功耗待机。OpenCore 1.0.8 从独立 USB 启动，内置盘保留原厂 Windows 11 引导。本仓库记录这台机器上哪些功能经过验证、怎样测量，以及哪些问题仍能复现。[首份实机报告与讨论](https://github.com/Fromnowon/ThinkBook-14-G7-IAH-Hackintosh/issues/1)

**测试配置（2026-12-01）**　联想机型 `21TK`，BIOS `R6CN24WW`，Core Ultra 9 285H（Arrow Lake-H），Arc 140T（`8086:7D51`），天马 `TMA2061` eDP 内屏，macOS 26.0（`25A354`）。下文数据均来自这一台机器。

## 已验证的进度

| 项目 | 实机结果 |
| --- | --- |
| 核显与内屏 | XeGfx 和 XeMTL 支持 WindowServer 硬件合成。内屏在 120 Hz 下使用 HBR3 ×4 无压缩链路。调试时发现请求与实际像素时钟仅差 1 kHz，旧的精确相等检查却会拒绝已成功切换的模式。 |
| 睡眠与唤醒 | GPU 能随系统挂起并恢复。短睡测得 CPU 封装处于 C10 的时间约占 99%，平台处于 SLP_S0 的时间约占 91–93%。启用嵌入式控制器的唤醒事件后，已验证短按物理电源键可唤醒。 |
| 有线与无线 | 板载 I219-V（`8086:57A1`）可协商千兆，睡眠时能关闭相应硬件单元。BE200（`8086:272B`）可关联 Wi-Fi、获得 IP，睡中进入 D3hot，醒后自动重连。板载蓝牙已启用。 |
| 触控板与音频 | Goodix GXTP5100 使用 GPIO 中断，I2C 控制器和触控板均通过睡醒测试。Realtek ALC257 在 SimpleHDA 与 AppleALC `layout-id=18` 下通过音频测试。 |

### 待机功耗是怎样测的

| 工况 | 读数 |
| --- | --- |
| 满电、接交流电、保留外设，短时睡眠 | 外置 USB-C 功率计读数为 **1.60–1.61 W**。 |
| 纯电池过夜，连接 USB Hub、U 盘、USB 网卡和接收器 | **7.35 小时内从 92% 降至 83%**，平均每小时下降约 **1.22 个百分点**。其间 5 次后台唤醒（DarkWake）后均自行回到 S0ix。这次长测早于电源键唤醒修复，结束时需要强制开机。 |

## 当前问题

- **持续更新的背景会拖慢桌面合成。** 固定窗口位置，在系统设置前台保留同一处角落动画。其下测试窗口静止时，面板每秒翻页 **99.4–106.5 次**。背景持续更新时降至 **47.5–50.6 次**。相同布局下 Finder 也能复现。触发条件已可重复，具体哪一步绘制最耗时仍在排查。
- **无外设的整晚耗电和长睡后的手动唤醒仍待验证。** 电源键修复已通过 61 秒短睡。单独尝试开盖唤醒时，盖子与电源键共用的 EC 事件曾在入睡后 17 ms 触发误醒，因此当前配置采用电源键唤醒。
- **两项外设仍在实验阶段。** BayHub SD 读卡器与 ELAN 指纹的用户态解锁方案均待实机验收。

## 下一步计划

1. **复测整晚睡眠。** 固定系统和驱动版本，比较接入与拔除 USB 外设的等长电池测试。记录电量起止值、后台唤醒次数、SLP_S0 驻留，并验证长睡后能用电源键恢复桌面。
2. **定位掉帧开销。** 沿用可以复现的窗口布局，交替使用静止和持续更新的背景，同步记录翻页间隔、WindowServer 每次提交的绘制次数，以及背景采样和模糊的耗时。
3. **逐项验证外设，整理可复现材料。** 分别测试 SD 冷启动读卡、指纹用户态解锁。为已验证的改动整理上游版本、板级补丁、测试条件和回滚方法，方便同机型用户与上游作者复核。

## 上游项目

图形适配建立在 XeGfx、ArrowWhatever 的显示与渲染补丁，以及社区公开的 ThinkBook framebuffer 与 Metal 实测之上。[WTLIntelGfx](https://github.com/watchthelight-labs/WTLIntelGfx) · [ArrowWhatever](https://github.com/Mountainatic/ArrowWhatever) · [samwu07 的 ThinkBook 14+](https://github.com/samwu07/xegfx-thinkbook14plus-mtl)

引导与待机使用 OpenCore 和 S0ixStandby。网络、输入和音频得益于以下项目作者公开的驱动与调试记录。[OpenCorePkg](https://github.com/acidanthera/OpenCorePkg) · [S0ixStandby](https://github.com/labrouss/S0ixStandby) · [IntelMausiEthernet](https://github.com/Mieze/IntelMausiEthernet) · [Eric-AirportItlwm](https://github.com/Ersiter/Eric-AirportItlwm) · [VoodooI2C](https://github.com/VoodooI2C/VoodooI2C) · [SimpleHDA](https://github.com/laobamac/SimpleHDA) · [AppleALC](https://github.com/acidanthera/AppleALC)
