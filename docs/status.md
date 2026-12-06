# 硬件与实测记录

> 本页保存详细技术档案；项目首页只保留关键结论。最后更新：2026-12-06。

## 实测基线

| 项目 | 状态 |
| :--- | :--- |
| 机器 | Lenovo ThinkBook 14 G7+ IAH（`21TK`），OEM id `CB-01` |
| CPU | Intel Core Ultra 9 285H，6P + 8E + 2LPE |
| 核显 | Intel Arc 140T，`8086:7D51` |
| 面板 | 天马 `TL160MDMP01-0`，3072 × 1920 @ 120 Hz |
| 系统 | macOS Tahoe 26.0（25A354），正式 `MacBookPro16,2` 三码 |
| 引导 | OpenCore RELEASE 1.0.8，独立外置 USB + 内置 NVMe ESP 冷备 |
| 双系统 | 内置 Win11 原厂引导零改动，U 盘保留首位救砖入口 |

## 睡眠与待机

2026-12-02 完成 7 小时整晚睡眠与次日电源键唤醒验收。本轮未连接充电器、USB Hub、外置 U 盘或 USB 网卡，BE200 关闭、蓝牙关闭、指纹模组断开。

| 指标 | 实测 |
| :--- | :--- |
| 整晚 `SLP_S0` | **98.90%**（22:15 → 05:24） |
| 平均 C10 | **99%** |
| 离电休眠净耗 | **6% / 7h**（94% → 88%） |
| 唤醒后 EC 响应 | **2.517 s** 一次亮屏 |
| 零错误核验 | 唤醒后 `panics` 与 `appsleepd aborts` 均为 `0` |

### 唤醒链路

`SSDT-ECWAKE-ThinkBook.aml`（`ECWK`）+ `ThinkBookECWake v1.2.2` 在睡前排空 `_Q47`，醒后执行 25 ms EC 响应等待，并配合 `mode=3` S0ix 默认行为。

## 桌面流畅度

日常桌面与 Dock 动画由 Arc 140T 硬件加速。主要瓶颈是 Tahoe `Liquid Glass` 的 45-Pass 实时模糊链。

| 场景 | 实测 |
| :--- | :--- |
| 重模糊前台焦点 | 约 `60 fps`；失焦后恢复 `80–90+ fps` |
| Stage Manager | 约 `60 fps` |
| Edge 重毛玻璃滚屏 | 约 `78 fps` |
| 动态壁纸 | 切换 `0.29–0.62 s`，空闲 CPU `0%` |

补丁与逐项验证说明见 [patches/README.md](../patches/README.md)。

## 硬件状态

| 状态 | 功能 |
| :--- | :--- |
| ✅ 已可用 | Arc 140T 硬件加速、B1 跨重启亮度记忆、C1 硬件光标、动态 PSR1、DMC DC5 压降 |
| ✅ 已可用 | I219-V 板载有线 S0ix、BE200 Wi-Fi 7、BE200 蓝牙 v2.5.3 |
| ✅ 已可用 | ALC257 声卡（SimpleHDA + AppleALC） |
| ✅ 已可用 | Goodix GXTP5100 GPIO 中断触控板、LPSS D3 PM、唤醒与手势 |
| ✅ 已可用 | UTBMap、ELAN 指纹、RidgeKeyHUD、内置 ESP 双系统 |
| ⚠️ 已知不足 | 极端 `Liquid Glass` 模糊场景约 60 fps；待机耗电仍有优化空间 |
| ⚠️ 待验证 | BayHub SD 读卡器冷启动读卡与睡眠影响 |
| ⬜ 未投入 | 可选 SD / 指纹之外的后期外设实验 |

## 设备 ID

- **Arc 140T**：`8086:7D51`（HDA `8086:7728`）
- **BE200**：Wi-Fi `8086:272B`，蓝牙 `8087:0036`
- **I219-V**：`8086:15F2`
- **Goodix 触控板**：GPIO 中断 + `8086:7778–777B` I2C，ACPI 路径 `\_SB.PC00.I2C0.TP00`
- **ALC257**：HDA codec `0x7071`，AppleALC `alcid=18`（device-id `0x7F50`）
- **ELAN 指纹**：`04F3:0C8C`

## 平台边界

以下器件在 Windows / Linux 可见，但本机 macOS 平台没有可用驱动，不作为阻塞项继续投入：

- NPU
- 传感器集线器（Sensors Hub）
- 红外摄像头
- 原生 SST 阵列麦克风
- 其他无驱动平台芯片组器件
