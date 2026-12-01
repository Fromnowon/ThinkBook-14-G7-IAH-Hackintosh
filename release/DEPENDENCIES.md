# 组件来源 / Component provenance

目标为 21TK / 25A354，供非商业实机测试。图形组件由本机定制编译，发布时对照了运行中 AuxKC 的 Mach-O UUID。EFI 基于 OpenCore 1.0.8 与 12 月 1 日的板级配置快照。Release 的 `SHA256SUMS` 覆盖包内静态文件，上传资产的 SHA-256 独立列在 Releases。身份数据在用户本地生成。

| Graphics binary | UUID seen loaded on the test machine |
| --- | --- |
| XeGfx 0.0.44 derivative | 47804DEF-417D-3F6F-A5BF-720C8BA1EE02 |
| XeGfxDisplay 0.5 | 25D70D5E-3752-3C99-B48C-BC711020EE39 |
| XeGfxIntelFB 0.5 | 13C91296-7C89-351E-90B0-1A6B0E295ED2 |
| XeGfxAGDC 0.1 | A4FD5402-FC5A-3B94-A63C-BAAD10EEB1EC |
| XeGfxAccel 0.1 | 5312F715-FEA3-3CA5-A670-A86B1EDF5782 |

The graphics payload includes the Intel DMC and GuC firmware, XeMTLDriver, ANV/Mesa libraries, the AIR runtime and launch helpers. The bootguard uses the bundled x86_64 Python runtime. Copyright (c) 2026 NullMoth Systems. The ArrowWhatever-derived changes follow the upstream PolyForm Noncommercial 1.0.0 notice. Component-specific notices and license texts accompany the release. [ArrowWhatever and source revisions](https://github.com/Mountainatic/ArrowWhatever/blob/555fbb2f3c29a1a1b2c5a298ee2107222d28baf4/NOTICE.md) · [WTLIntelGfx](https://github.com/watchthelight-labs/WTLIntelGfx) · [samwu07 graphics runtime and notices](https://github.com/samwu07/xegfx-thinkbook14plus-mtl/tree/main/release)

### Downloaded automatically from the authors

| Archive | SHA-256 |
| --- | --- |
| [ECEnabler-1.0.6-RELEASE.zip](https://github.com/averycblack/ECEnabler/releases/download/1.0.6/ECEnabler-1.0.6-RELEASE.zip) | `e21149519856308c6c4c06e0917aef9e3423ff3e23b6ea77989099f4f2cf0f0a` |
| [USBToolBox-1.2.0-RELEASE.zip](https://github.com/USBToolBox/kext/releases/download/1.2.0/USBToolBox-1.2.0-RELEASE.zip) | `c315a3a5acfd496dd97d0d19b4fbd1d487103d2fd541c5651583d4c9cebcfe07` |
| [SimpleHDA-Tahoe-v1.0.2-RELEASE.zip](https://github.com/laobamac/SimpleHDA/releases/download/v1.0.2/SimpleHDA-Tahoe-v1.0.2-RELEASE.zip) | `4e24a54ea58bc8196c517bd415b263313512832b6e28c455b97e18490a6230f0` |

SimpleHDA 包含 Apple 原版载荷，准备程序只从作者提供的发行包提取所需 kext。作者另附可选 HAL 安装包。The standard IOAudio path works independently of the optional HAL. [SimpleHDA notice](https://github.com/laobamac/SimpleHDA/blob/main/NOTICE.md)

### Boot, networking and input

Board patches and their upstream source revisions are in the release’s `Sources` directory. The I219-V v4 build derives from IntelMausiEthernet `b50f9d2`, the 25A354 BE200 build from Eric-AirportItlwm `8abe571`. The trackpad uses VoodooI2C 2.9.1, the GPIO board changes and VoodooI2CHID `a478fd6`. The bundle contains the board USB map and controller personality. [Board reference](https://github.com/Fromnowon/ThinkBook-14-G7-IAH-Hackintosh/tree/main/reference) · [IntelMausiEthernet](https://github.com/Mieze/IntelMausiEthernet) · [Eric-AirportItlwm](https://github.com/Ersiter/Eric-AirportItlwm) · [VoodooI2C](https://github.com/VoodooI2C)

Boot components and macserial come from OpenCore 1.0.8. Additional components include Lilu, VirtualSMC, AppleALC, BrightnessKeys, CpuTscSync, NVMeFix, RestrictEvents, BrcmPatchRAM, IntelBluetoothFirmware, ReYogaSMC, S0ixStandby and UEFIGraphicsFB. The two boot profiles retain their dependency order. [OpenCore](https://github.com/acidanthera/OpenCorePkg/releases/tag/1.0.8) · [Acidanthera](https://github.com/acidanthera) · [IntelBluetoothFirmware](https://github.com/OpenIntelWireless/IntelBluetoothFirmware) · [ReYogaSMC](https://github.com/hoaug-tran/ReYogaSMC) · [S0ixStandby](https://github.com/labrouss/S0ixStandby)

The scripting runtimes are CPython 3.12.12 for Intel macOS (python-build-standalone 20251014) and the official CPython 3.12.10 x64 Windows embeddable package. Their bundled license files accompany the distributions. [macOS runtime](https://github.com/astral-sh/python-build-standalone/releases/tag/20251014) · [Windows runtime](https://www.python.org/downloads/release/python-31210/)
