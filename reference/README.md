# 21TK 实机参考文件 / Board reference

联想 ThinkBook 14 G7+ IAH（`21TK`），BIOS `R6CN24WW`，macOS 26.0（`25A354`），OpenCore 1.0.8。这里提供可逐项检查的源码、配置快照和实测摘录。核显依赖安装在 macOS 卷上的定制 XeGfx 与 XeMTL 组件。本目录供源码对照使用，同款实机可以直接从 Release 获取预编译驱动和 EFI 准备工具。[免编译安装指南](../release/START-HERE.md)

These files document one 21TK with BIOS R6CN24WW on Tahoe build 25A354. The graphics stack includes custom components on the macOS volume. The configuration and patches below support source-level reproduction. The release contains prebuilt drivers and a USB preparation tool for matching hardware. [Prebuilt kit instructions](../release/START-HERE.md)

## 文件入口 / Files

| 材料 / Material | 怎么用 / What to compare |
| --- | --- |
| [OpenCore 1.0.8 配置](opencore/config.example.plist) | 对照 ACPI 补丁顺序、内核扩展顺序、CPU 模拟、音频布局和双系统隔离。The four machine identifiers use OpenCore’s sample values. The Bluetooth controller cache was removed. |
| [8 份板级 SSDT 源码与 MADT 转换工具](acpi/) | 比对 BIOS 对象路径、OS 条件和重命名。The eight DSL files compile to the same AML bytes as the project EFI. The converter regenerated the 16-CPU MADT from this machine’s own firmware table. |
| [USB 端口表](board-maps/UTBMap.kext/Contents/Info.plist) · [I2C 控制器匹配](board-maps/ThinkBookI2CArrowLakeH.kext/Contents/Info.plist) | 两个无可执行文件的驱动配置。The USB map covers XHCI `8086:777D` and TXHC `8086:7EC0`. The I2C personality matches `8086:7778` and requires the corresponding VoodooI2C controller class. |
| [核显时钟补丁](patches/graphics/120hz-clock.patch) · [前后日志](evidence/display-120hz.txt) | 复核 120 Hz 模式已经提交但被误判失败的原因。Includes the requested clock, committed clock, lane count, colour depth and DSC state. |
| [I219-V v4 补丁](patches/i219-v/i219-v24-s0ix-v4.patch) | 对照板载千兆链路、PHY 初始化和睡眠电源管理。Combined patch for the board’s `8086:57A1` Ethernet controller. |
| [BE200 的 25A354 补丁和构建脚本](patches/be200/) | 对照前台扫描、IO80211 虚表布局及关联状态修复。The three patches target early Tahoe, with a two-job macOS CLT build helper. |

## 配置对应哪次测试 / Which boot configuration this is

配置取自 12 月 1 日早上实际测试过的 `-s0ixecwake` 快照，未加载 LIDWAKE SSDT。该配置在一次 61 秒短睡中记录到 55.995 秒 SLP_S0 驻留（91.80%），随后同配置的另一次睡眠无法通过电源键、键盘或开盖唤醒，需要强制重启。更早的带 Hub 电池长测在 7.35 小时内从 92% 降到 83%，它属于另一轮实验。比较时请分别记录供电、USB 拓扑、实际睡眠时间和唤醒来源。

The example captures the December 1 EC-wake run, with `-s0ixecwake` and the lid-wake SSDT absent. One 61-second sleep recorded 55.995 seconds in SLP_S0 (91.80%). On a later run with the same setup, the power button, keyboard and lid all failed to wake the machine and a forced restart was required. The earlier 7.35-hour battery test with a USB hub was a separate run. Physical wake reliability remains under test.

本机用外置 USB 引导。对照配置时先检查固件版本、ACPI 路径和 PCI ID。四个 SMBIOS 占位值需换为本机身份。保留原有可回滚的启动介质，在独立副本上比较单项改动。OpenCore 1.0.8 的 `ocvalidate` 已通过此示例；它检查配置结构。此示例中的调试、安全和启动参数记录的是实验环境。

Boot testing used an external USB and preserved the factory Windows boot setup. Compare firmware paths before reusing ACPI changes, provide your own platform identity and retain a known-good boot medium. Use the 1.0.8 validator. The debug and security settings reflect the test environment. The stock PLUG-ALT source is available in OpenCore 1.0.8. The MADT converter takes the board’s own `APIC.aml` as input and has been verified on this firmware. [OpenCore 1.0.8](https://github.com/acidanthera/OpenCorePkg/releases/tag/1.0.8) · [S0ixStandby](https://github.com/labrouss/S0ixStandby)

## 核显与网络补丁 / Patch bases and checks

**Arc 140T.** 时钟补丁对应已经整合 ArrowWhatever 显示补丁、可以走无压缩模式的 XeGfx 0.0.44 衍生树。将补丁路径传给该源码树中的 `git apply --check` 可先核对上下文。它只修改成功提交后的时钟比较。原路径强制 DSC 时会先返回 `-22`。本机记录到 **1 kHz** 偏差，本地实验阈值为 **1000 kHz**，其他面板的合适容差仍待验证。

The clock hunk matches the function in upstream patch 0023 and comes from the local before/after diff. It expects the uncompressed modeset to succeed first. An unmodified release has not been validated on this panel. The mode log shows the full before/after sequence. [Pinned ArrowWhatever patch 0023](https://github.com/Mountainatic/ArrowWhatever/blob/555fbb2f3c29a1a1b2c5a298ee2107222d28baf4/patches/0023-core-kms-boot-commit-joiner-cursor.patch#L724-L735) · [Modeset report](https://github.com/Mountainatic/ArrowWhatever/issues/4) · [WTLIntelGfx hardware report](https://github.com/watchthelight-labs/WTLIntelGfx/issues/30)

**I219-V.** 在 IntelMausiEthernet `b50f9d21837874d58592b9fcf7d06b68688c89af` 上一次应用 v4 完整补丁。它已包含早期 PHY 和 K1 修复。The patch was checked against the pinned source files. [IntelMausiEthernet base](https://github.com/Mieze/IntelMausiEthernet/tree/b50f9d21837874d58592b9fcf7d06b68688c89af)

**BE200.** 在 Eric-AirportItlwm `8abe57119878559506af6cddb4bb5416299ffee0` 上按下列顺序应用。已在该提交对应的源文件上逐个检查并应用。构建脚本需在含上游依赖、固件和 MacKernelSDK 的 macOS 源码树根目录运行，使用该工程匹配的开发工具链。 [Eric-AirportItlwm base](https://github.com/Ersiter/Eric-AirportItlwm/tree/8abe57119878559506af6cddb4bb5416299ffee0)

```sh
# Run from the pinned Wi-Fi source checkout. Set REF to this reference directory.
git apply "$REF/patches/be200/25A354-scan.patch"
git apply "$REF/patches/be200/25A354-infra-protocol.patch"
git apply "$REF/patches/be200/25A354-oui-and-assoc-state.patch"
python3 "$REF/patches/be200/build_clt.py" --be200-only --25a354-abi
```

## 来源与许可 / Attribution

XeGfx 衍生补丁沿用上游 PolyForm Noncommercial 1.0.0。Required Notice: Copyright (c) 2026 NullMoth Systems. ArrowWhatever’s original material is credited to Mountainatic. The Ethernet patch includes work by Laura Müller and Intel. Intel’s ich8lan files specify GPL-2.0 and the IntelMausi C++ files specify GPL-2.0-or-later. AirportItlwm and its imported networking sources retain their project and file-level notices. [Upstream licensing notes](licenses/ArrowWhatever-NOTICE.md) · [License texts and notices](licenses/) · [NullMoth Systems](https://nullmothsystems.com)
