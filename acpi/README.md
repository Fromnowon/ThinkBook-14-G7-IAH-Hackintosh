# ACPI 源码与转换工具（21TK / BIOS R6CN24WW）

本目录保存联想 ThinkBook 14 G7+ IAH（`21TK`）在 macOS Tahoe 26.0 下全部自定义的 ACPI 表源码。所有热补丁与 SSDT 注入均通过 `If (_OSI ("Darwin"))` 条件严格隔离，**不修改原厂 Windows 11 的 ACPI 行为**。

## 生产启用列表（与 `config/build_config.py` 一一对应）

| 序号 | 表名 | 作用说明 | 源码状态 |
| :-: | :--- | :--- | :--- |
| 1 | `APIC-legacy.aml` | 屏蔽固件仅含 x2APIC 的原生 MADT 后，重生 16 核 Classic LAPIC（Type 0）表 | 由本机固件 `APIC.aml` 经 [x2apic_to_lapic.py](x2apic_to_lapic.py) 转换 |
| 2 | [SSDT-PLUG-ALT.dsl](SSDT-PLUG-ALT.dsl) | 通过 `Processor` 对象为 Arrow Lake-H 注入 Darwin XCPM 电源管理 | 已包含完整源码 |
| 3 | [SSDT-EC-USBX-LAPTOP.dsl](SSDT-EC-USBX-LAPTOP.dsl) | 在 `PC00.LPCB` 下暴露虚拟 `EC` 与笔记本 `USBX` 供电属性（仅 Darwin） | 已包含完整源码 |
| 4 | [SSDT-RTCAWAC.dsl](SSDT-RTCAWAC.dsl) | 设 `STAS=1` 禁用 `AWAC` 并启用兼容 `PNP0B00` `RTC`（仅 Darwin） | 已包含完整源码 |
| 5 | [SSDT-PC02-OFF.dsl](SSDT-PC02-OFF.dsl) | 关闭 Arrow Lake-H 虚构次级根桥 `PC02`（仅 Darwin） | 已包含完整源码 |
| 6 | [SSDT-PNLF.dsl](SSDT-PNLF.dsl) | 在 `PC00.GFX0` 下声明 `PNLF` 背光控制设备（仅 Darwin） | 已包含完整源码 |
| 7 | [SSDT-XOSI.dsl](SSDT-XOSI.dsl) | 配合 `DSDT: _OSI -> XOSI` 补丁在 Darwin 下模拟 Windows `_OSI` 字符串 | 已包含完整源码 |
| 8 | [SSDT-FIXSHUTDOWN.dsl](SSDT-FIXSHUTDOWN.dsl) | 配合 `_PTS -> ZPTS` 补丁在 S5 关机前清除 `PC00.XHCI` / `TXHC` 的 `PMEE` | 已包含完整源码 |
| 9 | [SSDT-DEEPIDLE.dsl](SSDT-DEEPIDLE.dsl) | `S0ixStandby` 用 `_SB.LPS0` 与 `_GPE.LXEN` 声明 Deep Idle Type 7（仅 Darwin） | 已包含完整源码 |
| 10 | [SSDT-GPRW-ThinkBook.dsl](SSDT-GPRW-ThinkBook.dsl) | 配合 `GPRW -> XPRW` 屏蔽 `XHCI/TXHC/GLAN/HDAS/XDCI/0x6D` 瞬醒（仅 Darwin） | 已包含完整源码 |
| 11 | [SSDT-BATFULL-ThinkBook.dsl](SSDT-BATFULL-ThinkBook.dsl) | 配合 `_BST -> XBST` 修正 `BAT1` 满电容量回读（仅 Darwin） | 已包含完整源码 |
| 12 | [SSDT-ECWAKE-ThinkBook.dsl](SSDT-ECWAKE-ThinkBook.dsl) | 暴露 `ECWK`（`TBEC0001`）DarkWake 载体与 GPE `0x6E` 通道，配对 `ThinkBookECWake v1.1.0` | 已包含完整源码 |

> 实验性目录 [experimental/](experimental/) 包含当前未默认启用的硬件测试表（如 BayHub SD 读卡器 `SSDT-O2SD-8621.dsl`），仅作为单变量测试参考。

## 编译与校验

```bash
# macOS / Linux (安装 acpica-tools 后)
mkdir -p build/acpi
for f in acpi/*.dsl; do
  iasl -ve -p "build/acpi/$(basename "${f%.dsl}.aml")" "$f"
done

# 若需为同固件重生成 APIC-legacy.aml（先从 EFI/OC/ACPI 或固件提取原始 APIC.aml）
python3 acpi/x2apic_to_lapic.py /path/to/APIC.aml build/acpi/APIC-legacy.aml
```
