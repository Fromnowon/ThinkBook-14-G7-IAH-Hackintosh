#!/usr/bin/env python3
"""ThinkBook 14 G7+ IAH (21TK / Core Ultra 9 285H / Arc 140T) 声明式 OpenCore 1.0.8 配置生成器。

本脚本不依赖本机私有路径或外部二进制样本，纯标准库即可确定性生成仓库真源 `config/config.plist`。
- 校验模式（CI / 本地门禁）：python3 config/build_config.py --check
- 生成本地 U 盘测试配置（自动生成随机占位三码）：
    python3 config/build_config.py --random-smbios --output /tmp/config.plist
"""

from __future__ import annotations

import argparse
import copy
import plistlib
import random
import string
import sys
import uuid
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_CONFIG_PATH = Path(__file__).resolve().parent / "config.plist"

SAMPLE_SERIAL = "W00000000001"
SAMPLE_MLB = "M0000000000000001"
SAMPLE_UUID = "00000000-0000-0000-0000-000000000000"
SAMPLE_ROM = bytes.fromhex("112233445566")

OC_108_BASE: dict = {
    "ACPI": {
        "Add": [],
        "Delete": [],
        "Patch": [],
        "Quirks": {
            "FadtEnableReset": False,
            "NormalizeHeaders": False,
            "RebaseRegions": False,
            "ResetHwSig": False,
            "ResetLogoStatus": True,
            "SyncTableIds": False,
        },
    },
    "Booter": {
        "MmioWhitelist": [],
        "Patch": [],
        "Quirks": {
            "AllowRelocationBlock": False,
            "AvoidRuntimeDefrag": True,
            "ClearTaskSwitchBit": False,
            "DevirtualiseMmio": False,
            "DisableSingleUser": False,
            "DisableVariableWrite": False,
            "DiscardHibernateMap": False,
            "EnableSafeModeSlide": True,
            "EnableWriteUnprotector": False,
            "FixupAppleEfiImages": True,
            "ForceBooterSignature": False,
            "ForceExitBootServices": False,
            "ProtectMemoryRegions": False,
            "ProtectSecureBoot": False,
            "ProtectUefiServices": True,
            "ProvideCustomSlide": True,
            "ProvideMaxSlide": 0,
            "RebuildAppleMemoryMap": True,
            "ResizeAppleGpuBars": -1,
            "SetupVirtualMap": True,
            "SignalAppleOS": False,
            "SyncRuntimePermissions": True,
        },
    },
    "DeviceProperties": {
        "Add": {},
        "Delete": {},
    },
    "Kernel": {
        "Add": [],
        "Block": [],
        "Emulate": {
            "Cpuid1Data": b"",
            "Cpuid1Mask": b"",
            "DummyPowerManagement": False,
            "MaxKernel": "",
            "MinKernel": "",
        },
        "Force": [
            {
                "Arch": "Any",
                "BundlePath": "System/Library/Extensions/IONetworkingFamily.kext",
                "Comment": "",
                "Enabled": False,
                "ExecutablePath": "Contents/MacOS/IONetworkingFamily",
                "Identifier": "com.apple.iokit.IONetworkingFamily",
                "MaxKernel": "13.99.99",
                "MinKernel": "",
                "PlistPath": "Contents/Info.plist",
            },
            {
                "Arch": "Any",
                "BundlePath": "System/Library/Extensions/IONetworkingFamily.kext/Contents/PlugIns/AppleIntel8254XEthernet.kext",
                "Comment": "",
                "Enabled": False,
                "ExecutablePath": "Contents/MacOS/AppleIntel8254XEthernet",
                "Identifier": "com.apple.driver.AppleIntel8254XEthernet",
                "MaxKernel": "12.99.99",
                "MinKernel": "",
                "PlistPath": "Contents/Info.plist",
            },
        ],
        "Patch": [],
        "Quirks": {
            "AppleCpuPmCfgLock": False,
            "AppleXcpmCfgLock": True,
            "AppleXcpmExtraMsrs": False,
            "AppleXcpmForceBoost": False,
            "CustomPciSerialDevice": False,
            "CustomSMBIOSGuid": True,
            "DisableIoMapper": True,
            "DisableIoMapperMapping": True,
            "DisableLinkeditJettison": True,
            "DisableRtcChecksum": False,
            "ExtendBTFeatureFlags": False,
            "ExternalDiskIcons": False,
            "ForceAquantiaEthernet": False,
            "ForceSecureBootScheme": False,
            "IncreasePciBarSize": False,
            "LapicKernelPanic": False,
            "LegacyCommpage": False,
            "PanicNoKextDump": True,
            "PowerTimeoutKernelPanic": True,
            "ProvideCurrentCpuInfo": True,
            "SetApfsTrimTimeout": 0,
            "ThirdPartyDrives": False,
            "XhciPortLimit": False,
        },
        "Scheme": {
            "CustomKernel": False,
            "FuzzyMatch": True,
            "KernelArch": "Auto",
            "KernelCache": "Auto",
        },
    },
    "Misc": {
        "BlessOverride": [],
        "Boot": {
            "ConsoleAttributes": 0,
            "HibernateMode": "None",
            "HibernateSkipsPicker": False,
            "HideAuxiliary": False,
            "InstanceIdentifier": "",
            "LauncherOption": "Disabled",
            "LauncherPath": "Default",
            "PickerAttributes": 17,
            "PickerAudioAssist": False,
            "PickerMode": "Builtin",
            "PickerVariant": "Auto",
            "PollAppleHotKeys": True,
            "ShowPicker": True,
            "TakeoffDelay": 0,
            "Timeout": 3,
        },
        "Debug": {
            "AppleDebug": True,
            "ApplePanic": True,
            "DisableWatchDog": True,
            "DisplayDelay": 0,
            "DisplayLevel": 2147483714,
            "LogModules": "*",
            "SysReport": False,
            "Target": 67,
        },
        "Entries": [],
        "Security": {
            "AllowSetDefault": True,
            "ApECID": 0,
            "AuthRestart": False,
            "BlacklistAppleUpdate": True,
            "DmgLoading": "Signed",
            "EnablePassword": False,
            "ExposeSensitiveData": 6,
            "HaltLevel": 2147483648,
            "PasswordHash": b"",
            "PasswordSalt": b"",
            "ScanPolicy": 0,
            "SecureBootModel": "Disabled",
            "Vault": "Optional",
        },
        "Serial": {
            "Init": False,
            "Override": False,
        },
        "Tools": [],
    },
    "NVRAM": {
        "Add": {
            "4D1EDE05-38C7-4A6A-9CC6-4BCCA8B38C14": {
                "DefaultBackgroundColor": b"\x00\x00\x00\x00",
            },
            "4D1FDA02-38C7-4A6A-9CC6-4BCCA8B30102": {
                "rtc-blacklist": b"",
            },
            "7C436110-AB2A-4BBB-A880-FE41995C9F82": {},
        },
        "Delete": {
            "4D1EDE05-38C7-4A6A-9CC6-4BCCA8B38C14": ["DefaultBackgroundColor"],
            "4D1FDA02-38C7-4A6A-9CC6-4BCCA8B30102": ["rtc-blacklist"],
            "7C436110-AB2A-4BBB-A880-FE41995C9F82": ["boot-args", "csr-active-config"],
        },
        "LegacyOverwrite": False,
        "LegacySchema": {
            "7C436110-AB2A-4BBB-A880-FE41995C9F82": [
                "EFILoginHiDPI",
                "EFIBluetoothDelay",
                "LocationServicesEnabled",
                "SystemAudioVolume",
                "SystemAudioVolumeDB",
                "SystemAudioVolumeSaved",
                "bluetoothActiveControllerInfo",
                "bluetoothInternalControllerInfo",
                "flagstate",
                "fmm-computer-name",
                "fmm-mobileme-token-FMM",
                "fmm-mobileme-token-FMM-BridgeHasAccount",
                "nvda_drv",
                "prev-lang:kbd",
                "backlight-level",
                "BootCampHD",
            ],
            "8BE4DF61-93CA-11D2-AA0D-00E098032B8C": [
                "Boot0080",
                "Boot0081",
                "Boot0082",
                "BootNext",
                "BootOrder",
            ],
        },
        "WriteFlash": True,
    },
    "PlatformInfo": {
        "Automatic": True,
        "CustomMemory": False,
        "Generic": {
            "AdviseFeatures": True,
            "MLB": SAMPLE_MLB,
            "MaxBIOSVersion": False,
            "ProcessorType": 0x0F01,
            "ROM": SAMPLE_ROM,
            "SpoofVendor": True,
            "SystemMemoryStatus": "Auto",
            "SystemProductName": "MacBookPro16,2",
            "SystemSerialNumber": SAMPLE_SERIAL,
            "SystemUUID": SAMPLE_UUID,
        },
        "UpdateDataHub": True,
        "UpdateNVRAM": True,
        "UpdateSMBIOS": True,
        "UpdateSMBIOSMode": "Custom",
        "UseRawUuidEncoding": False,
    },
    "UEFI": {
        "APFS": {
            "EnableJumpstart": True,
            "GlobalConnect": False,
            "HideVerbose": False,
            "JumpstartHotPlug": False,
            "MinDate": -1,
            "MinVersion": -1,
        },
        "AppleInput": {
            "AppleEvent": "Builtin",
            "CustomDelays": False,
            "GraphicsInputMirroring": True,
            "KeyInitialDelay": 50,
            "KeySubsequentDelay": 5,
            "PointerDwellClickTimeout": 0,
            "PointerDwellDoubleClickTimeout": 0,
            "PointerDwellRadius": 0,
            "PointerPollMask": -1,
            "PointerPollMax": 80,
            "PointerPollMin": 10,
            "PointerSpeedDiv": 1,
            "PointerSpeedMul": 1,
        },
        "Audio": {
            "AudioCodec": 0,
            "AudioDevice": "PciRoot(0x0)/Pci(0x1b,0x0)",
            "AudioOutMask": 1,
            "AudioSupport": False,
            "DisconnectHda": False,
            "MaximumGain": -15,
            "MinimumAssistGain": -30,
            "MinimumAudibleGain": -55,
            "PlayChime": "Auto",
            "ResetTrafficClass": False,
            "SetupDelay": 0,
        },
        "ConnectDrivers": True,
        "Drivers": [],
        "Input": {
            "KeyFiltering": False,
            "KeyForgetThreshold": 5,
            "KeySupport": True,
            "KeySupportMode": "Auto",
            "KeySwap": False,
            "PointerSupport": False,
            "PointerSupportMode": "ASUS",
            "TimerResolution": 50000,
        },
        "Output": {
            "ClearScreenOnModeSwitch": False,
            "ConsoleFont": "",
            "ConsoleMode": "",
            "DirectGopRendering": False,
            "ForceResolution": False,
            "GopBurstMode": False,
            "GopPassThrough": "Disabled",
            "IgnoreTextInGraphics": False,
            "InitialMode": "Auto",
            "ProvideConsoleGop": True,
            "ReconnectGraphicsOnConnect": False,
            "ReconnectOnResChange": False,
            "ReplaceTabWithSpace": False,
            "Resolution": "Max",
            "SanitiseClearScreen": False,
            "TextRenderer": "BuiltinGraphics",
            "UIScale": 0,
            "UgaPassThrough": False,
        },
        "ProtocolOverrides": {
            "AppleAudio": False,
            "AppleBootPolicy": False,
            "AppleDebugLog": False,
            "AppleEg2Info": False,
            "AppleFramebufferInfo": False,
            "AppleImageConversion": False,
            "AppleImg4Verification": False,
            "AppleKeyMap": False,
            "AppleRtcRam": False,
            "AppleSecureBoot": False,
            "AppleSmcIo": False,
            "AppleUserInterfaceTheme": False,
            "DataHub": False,
            "DeviceProperties": False,
            "FirmwareVolume": True,
            "HashServices": False,
            "OSInfo": False,
            "PciIo": False,
            "UnicodeCollation": False,
        },
        "Quirks": {
            "ActivateHpetSupport": False,
            "DisableSecurityPolicy": False,
            "EnableVectorAcceleration": True,
            "EnableVmx": False,
            "ExitBootServicesDelay": 0,
            "ForceOcWriteFlash": False,
            "ForgeUefiSupport": False,
            "IgnoreInvalidFlexRatio": False,
            "ReleaseUsbOwnership": True,
            "ReloadOptionRoms": False,
            "RequestBootVarRouting": True,
            "ResizeGpuBars": -1,
            "ResizeUsePciRbIo": False,
            "ShimRetainProtocol": False,
            "TscSyncTimeout": 0,
            "UnblockFsConnect": False,
        },
        "ReservedMemory": [
            {
                "Address": 268435456,
                "Comment": "HD3000: IGPU memory corruption errata",
                "Enabled": False,
                "Size": 268435456,
                "Type": "Reserved",
            },
            {
                "Address": 569344,
                "Comment": "Fix black screen on wake from hibernation for Lenovo Thinkpad T490",
                "Enabled": False,
                "Size": 4096,
                "Type": "RuntimeCode",
            },
        ],
        "Unload": [],
    },
}


def make_patch_entry(comment: str, find_hex: str, replace_hex: str, count: int = 0) -> dict:
    find_b = bytes.fromhex(find_hex)
    repl_b = bytes.fromhex(replace_hex)
    if len(find_b) != len(repl_b):
        raise ValueError(f"ACPI 补丁长度不一致: {comment}")
    return {
        "Base": "",
        "BaseSkip": 0,
        "Comment": comment,
        "Count": count,
        "Enabled": True,
        "Find": find_b,
        "Limit": 0,
        "Mask": b"",
        "OemTableId": b"",
        "Replace": repl_b,
        "ReplaceMask": b"",
        "Skip": 0,
        "TableLength": 0,
        "TableSignature": b"DSDT",
    }


def make_kext_entry(
    bundle_path: str,
    enabled: bool,
    comment: str,
    executable_path: str,
    overrides: dict | None = None,
) -> dict:
    entry = {
        "Arch": "Any",
        "BundlePath": bundle_path,
        "Comment": comment,
        "Enabled": enabled,
        "ExecutablePath": executable_path,
        "MaxKernel": "",
        "MinKernel": "",
        "PlistPath": "Contents/Info.plist",
    }
    if overrides:
        entry.update(overrides)
    return entry


def gen_random_smbios_placeholder() -> tuple[str, str, str, bytes]:
    rng = random.SystemRandom()
    chars = string.ascii_uppercase + string.digits
    serial = "W00" + "".join(rng.choice(chars) for _ in range(9))
    mlb = "M00" + "".join(rng.choice(chars) for _ in range(14))
    sys_uuid = str(uuid.uuid4()).upper()
    b0 = (rng.randrange(0, 256) & 0xFE) | 0x02
    rom = bytes([b0] + [rng.randrange(0, 256) for _ in range(5)])
    return serial, mlb, sys_uuid, rom


def assemble_config(random_smbios: bool = False) -> dict:
    cfg = copy.deepcopy(OC_108_BASE)

    # 1. ACPI: 12 张 Darwin 隔离表 + 删原厂 x2APIC APIC + 16 条 DSDT 二进制补丁
    aml_order = [
        ("APIC-legacy.aml", True, "Rewrite x2APIC-only MADT to classic Type-0 LAPIC (16 cores)"),
        ("SSDT-PLUG-ALT.aml", True, "XCPM power management via Processor objects for Darwin"),
        ("SSDT-EC-USBX-LAPTOP.aml", True, "Fake EC under PC00.LPCB + laptop USBX power (Darwin only)"),
        ("SSDT-RTCAWAC.aml", True, "Set STAS=1 under Darwin to disable AWAC and enable PNP0B00 RTC"),
        ("SSDT-PC02-OFF.aml", True, "Disable phantom root bridge PC02 under Darwin"),
        ("SSDT-PNLF.aml", True, "Declarative PNLF backlight device under PC00.GFX0 (Darwin only)"),
        ("SSDT-XOSI.aml", True, "Simulate Windows _OSI strings under Darwin only; pass through otherwise"),
        ("SSDT-FIXSHUTDOWN.aml", True, "Clear PC00.XHCI/TXHC PMEE on S5 shutdown under Darwin"),
        ("SSDT-DEEPIDLE.aml", True, "S0ixStandby: expose _SB.LPS0 & _GPE.LXEN for Deep Idle Type 7 (Darwin only)"),
        ("SSDT-GPRW-ThinkBook.aml", True, "ThinkBook 14 G7+ IAH: block XHCI/TXHC/GLAN/HDAS/XDCI/0x6D instant wake (Darwin only)"),
        ("SSDT-BATFULL-ThinkBook.aml", True, "ThinkBook 14 G7+ IAH: BAT1 full capacity compensation (Darwin only)"),
        ("SSDT-ECWAKE-ThinkBook.aml", True, "ThinkBook 14 G7+ IAH: ECWK (TBEC0001) GPE 0x6E DarkWake carrier (paired with ThinkBookECWake v1.2.2, Darwin only)"),
    ]
    cfg["ACPI"]["Add"] = [
        {"Comment": desc, "Enabled": en, "Path": name}
        for name, en, desc in aml_order
    ]
    cfg["ACPI"]["Delete"] = [
        {
            "All": True,
            "Comment": "Delete firmware x2APIC-only APIC/MADT table",
            "Enabled": True,
            "OemTableId": b"",
            "TableLength": 0,
            "TableSignature": b"APIC",
        }
    ]
    cfg["ACPI"]["Patch"] = [
        make_patch_entry(
            "DSDT: If (PCHA != 0) Device (PC02) -> Scope (_SB)",
            "A04E2F929350434841005B82432F50433032",
            "104E2F5C5F53425FA3A35B82432F50433032",
            count=1,
        ),
        make_patch_entry(
            "DSDT: If (PCHA != 0) MNVB / Scope (_SB.PC02) -> Scope (\\)",
            "A0869C1692935043484100084D4E5642",
            "10869C165C00A3A3A3A3A3084D4E5642",
            count=1,
        ),
        make_patch_entry(
            "DSDT: If (PCHS != 4) Scope (_SB.PC00) XDCI/XHCI/HDAS -> Scope (\\)",
            "A08219029293504348530A04108A16022E5F53425F50433030",
            "108219025C00A3A3A3A3A3A3108A16022E5F53425F50433030",
            count=1,
        ),
        make_patch_entry(
            "DSDT: If (PCHS != 4) Scope (_SB.PC00) SOD3/I2C0 -> Scope (\\)",
            "A0843E029293504348530A041041552E5F53425F50433030",
            "10843E025C00A3A3A3A3A3A31041552E5F53425F50433030",
            count=1,
        ),
        make_patch_entry(
            "DSDT: If (PCHA == 0) Method (IICB) -> Scope (^PC00)",
            "A04A2993504348410014412949494342",
            "104A295E50433030A314412949494342",
            count=1,
        ),
        make_patch_entry(
            "DSDT: If (PCHA == 0) Scope (_SB.PC00) HDA1/I2SE -> Scope (\\)",
            "A08B600A9350434841001088CB092E5F53425F50433030",
            "108B600A5C00A3A3A3A31088CB092E5F53425F50433030",
            count=1,
        ),
        make_patch_entry(
            "DSDT: If (PCHA == 0) Scope (_SB.PC00) HIDG -> Scope (\\)",
            "A08F1301935043484100104B872E5F53425F50433030",
            "108F13015C00A3A3A3A3104B872E5F53425F50433030",
            count=1,
        ),
        make_patch_entry(
            "DSDT: PC00.SBSC SBRG Store -> Method (SBRG)",
            "085342524700705C5342524753425247",
            "140F5342524700A45C53425247A3A3A3",
            count=1,
        ),
        make_patch_entry(
            "DSDT: PC02.SBPC SBRG Store -> Method (SBRG)",
            "085342524700705E5342524753425247",
            "140F5342524700A45E5E53425247A3A3",
            count=1,
        ),
        make_patch_entry(
            "DSDT: PC00.XHCI Name(DUWS/PU2C/PU3C) -> Method (DUWS) + Noop",
            "08445557530008505532430008505533430008414857410108505049440A3A",
            "140C4455575300A45C44555753A3A3A3A3A308414857410108505049440A3A",
            count=1,
        ),
        make_patch_entry(
            "DSDT: PC00.XHCI Store(DUWS/PU2C/PU3C) -> Method (PU2C/PU3C) + Noop",
            "705C4455575344555753705C5055324350553243705C5055334350553343",
            "140C5055324300A45C50553243140C5055334300A45C50553343A3A3A3A3",
            count=1,
        ),
        make_patch_entry(
            "DSDT: PC02.XHCI DUWS/PU2C/PU3C Stores -> Methods",
            "08445557530008505532430008505533430008414857410108505049440A4F705C4455575344555753705E5055324350553243705E5055334350553343",
            "08414857410108505049440A4F140C4455575300A45C44555753140D5055324300A45E5E5055324314145055334300A45E5E50553343A3A3A3A3A3A3A3",
            count=1,
        ),
        make_patch_entry(
            "DSDT: Method (_PTS, 1) -> ZPTS (for SSDT-FIXSHUTDOWN)",
            "5F50545301",
            "5A50545301",
            count=1,
        ),
        make_patch_entry(
            "DSDT: _OSI -> XOSI (paired with SSDT-XOSI)",
            "5F4F5349",
            "584F5349",
            count=0,
        ),
        make_patch_entry(
            "DSDT: Method (GPRW, 2) -> XPRW (paired with SSDT-GPRW-ThinkBook)",
            "1440064750525702",
            "1440065850525702",
            count=1,
        ),
        make_patch_entry(
            "DSDT: BAT1 Method (_BST, 0) -> XBST (paired with SSDT-BATFULL-ThinkBook)",
            "14450E5F42535400",
            "14450E5842535400",
            count=1,
        ),
    ]

    # 2. DeviceProperties: 原生 GFX0/I2C0，仅保留 ALC257 HDEF 仿冒 0x7F50 + layout-id=18
    cfg["DeviceProperties"]["Add"] = {
        "PciRoot(0x0)/Pci(0x1F,0x3)": {
            "device-id": bytes.fromhex("507F0000"),
            "layout-id": bytes.fromhex("12000000"),
        }
    }

    # 3. Kernel.Add: 41 项显式声明（33 启用 + 8 禁用），杜绝隐式目录猜想
    kext_specs = [
        ("Lilu.kext", True, "Core patcher", "Contents/MacOS/Lilu", None),
        ("CPUFriend.kext", True, "CPUFriend 1.3.0 - X86PlatformPlugin HWP EPP/LPM tuning", "Contents/MacOS/CPUFriend", None),
        ("CPUFriendDataProvider.kext", True, "ThinkBook 14 G7+ IAH v1.0.4 M3 balanced FrequencyVectors (EPP 0x68, PB 6, BG 0xC0, LPM 2.8GHz)", "", None),
        ("ThinkBookHWPFix.kext", True, "ThinkBook 14 G7+ IAH: v1.1.1 per-core Arrow Lake-H XCPM HWP scaling fix (M3 default: per_core=1, desired_zero=1, LPM safe)", "Contents/MacOS/ThinkBookHWPFix", None),
        ("AppleALC.kext", True, "AppleALC 1.9.8 (must load AFTER Lilu.kext and BEFORE SimpleHDA.kext)", "Contents/MacOS/AppleALC", {"Arch": "x86_64"}),
        ("SimpleHDA.kext", True, "SimpleHDA 1.0.2 restores AppleHDA in memory on Tahoe (must load AFTER AppleALC.kext)", "Contents/MacOS/SimpleHDA", {"Arch": "x86_64", "MinKernel": "25.0.0"}),
        ("ArlDmic.kext", True, "ThinkBook 14 G7+ IAH: ArlDmic v1.0.0 Intel ACE 1.5 PDM DMIC DSP & full-duplex SOF speaker bridge (must load AFTER SimpleHDA.kext)", "Contents/MacOS/ArlDmic", {"Arch": "x86_64", "MinKernel": "25.0.0"}),
        ("CpuTscSync.kext", True, "TSC synchronization across hybrid cores", "Contents/MacOS/CpuTscSync", None),
        ("VirtualSMC.kext", True, "SMC emulator", "Contents/MacOS/VirtualSMC", None),
        ("SMCBatteryManager.kext", True, "Laptop battery readout", "Contents/MacOS/SMCBatteryManager", None),
        ("SMCProcessor.kext", True, "CPU thermal sensors", "Contents/MacOS/SMCProcessor", None),
        ("ECEnabler.kext", True, "Read >8-bit EC battery fields", "Contents/MacOS/ECEnabler", None),
        ("RestrictEvents.kext", True, "SMBIOS/CPU name & VMM updates", "Contents/MacOS/RestrictEvents", None),
        ("NVMeFix.kext", True, "NVMe power & stability", "Contents/MacOS/NVMeFix", None),
        ("BrightnessKeys.kext", True, "Acidanthera BrightnessKeys 1.0.3 (EC brightness Fn keys without WhateverGreen)", "Contents/MacOS/BrightnessKeys", None),
        ("ReYogaSMC.kext", True, "ReYogaSMC v2.2.1 (Lenovo VPC2004 battery/power/Fn keys)", "Contents/MacOS/ReYogaSMC", None),
        ("S0ixStandby.kext", True, "S0ixStandby v0.5.15 (Modern Standby LPS0 _DSM, Stage 1)", "Contents/MacOS/S0ixStandby", None),
        ("ThinkBookECWake.kext", True, "ThinkBook 14 G7+ IAH: v1.2.2 filter background EC queries (_Q47), promote PowerButton/LidOpen/Kbd wake & restore BE200 PCIe ASPM L1", "Contents/MacOS/ThinkBookECWake", None),
        ("WhateverGreen.kext", False, "Disabled for XeGfx native i915 stack", "Contents/MacOS/WhateverGreen", None),
        ("UEFIGraphicsFB.kext", False, "Disabled so XeGfxIntelFB/XeGfxDisplay drives GFX0", "Contents/MacOS/UEFIGraphicsFB", None),
        ("CpuTopologyRebuild.kext", False, "Optional experimental Arrow Lake topology helper", "Contents/MacOS/CpuTopologyRebuild", None),
        ("VoodooPS2Controller.kext", True, "PS/2 keyboard controller", "Contents/MacOS/VoodooPS2Controller", None),
        ("VoodooPS2Controller.kext/Contents/PlugIns/VoodooPS2Keyboard.kext", True, "Internal keyboard", "Contents/MacOS/VoodooPS2Keyboard", None),
        ("VoodooPS2Controller.kext/Contents/PlugIns/VoodooInput.kext", True, "Single active VoodooInput", "Contents/MacOS/VoodooInput", None),
        ("VoodooI2C.kext/Contents/PlugIns/VoodooGPIO.kext", True, "I2C GPIO dependency", "Contents/MacOS/VoodooGPIO", None),
        ("VoodooI2C.kext/Contents/PlugIns/VoodooI2CServices.kext", True, "I2C services dependency", "Contents/MacOS/VoodooI2CServices", None),
        ("VoodooI2C.kext", True, "I2C bus driver", "Contents/MacOS/VoodooI2C", None),
        ("ThinkBookI2CArrowLakeH.kext", True, "Arrow Lake-H I2C0-I2C3 (7778-777B) codeless personality for VoodooI2C 2.9.1", "", None),
        ("VoodooI2CHID.kext", True, "Goodix GXTP5100 I2C HID touchpad", "Contents/MacOS/VoodooI2CHID", None),
        ("USBToolBox.kext", True, "USB port mapper core", "Contents/MacOS/USBToolBox", None),
        ("UTBDefault.kext", False, "Disabled when custom UTBMap.kext is active", "", None),
        ("UTBMap.kext", True, "ThinkBook 14 G7+ IAH precise USB port map (XHCI 11 + TXHC 2, HS09/HS10=255)", "", None),
        ("IntelBluetoothFirmware.kext", True, "Intel BE200 (8087:0036) BT firmware loader v2.5.3 (DO NOT enable IntelBluetoothInjector.kext)", "Contents/MacOS/IntelBluetoothFirmware", None),
        ("IntelBTPatcher.kext", True, "Intel BT stack patcher v2.5.3 (Tahoe LE Data Length fix, must load after Lilu)", "Contents/MacOS/IntelBTPatcher", None),
        ("BlueToolFixup.kext", True, "Eric-BlueToolFixup 2.7.5 for macOS 26 Tahoe (must load AFTER IntelBluetoothFirmware and IntelBTPatcher)", "Contents/MacOS/BlueToolFixup", None),
        ("IntelMausi.kext", False, "Disabled for IntelMausiEthernet", "Contents/MacOS/IntelMausi", None),
        ("I219V24-LinkProbe.kext", False, "Intel I219-V (24) 8086:57A1 - Mieze 3.1.002 link probe", "Contents/MacOS/IntelMausiEthernet", {"Arch": "x86_64", "MinKernel": "25.0.0", "MaxKernel": "25.0.0"}),
        ("AirportItlwm-25A354-WCL.kext", False, "Intel BE200 8086:272B - 25A354 WCL scan and join ABI", "Contents/MacOS/AirportItlwm", {"Arch": "x86_64", "MinKernel": "25.0.0", "MaxKernel": "25.0.0"}),
        ("VoodooHDA_BL.kext", False, "Disabled on first boot due to IOAudioControl collision with Tahoe IOAudioFamily", "Contents/MacOS/VoodooHDA_BL", None),
        ("I219V24-K1Fix.kext", True, "Intel I219-V (24) 8086:57A1 - Mieze 3.1.002 K1 P1 + PLL 0x1D5 + ULP fix", "Contents/MacOS/IntelMausiEthernet", {"Arch": "x86_64", "MinKernel": "25.0.0", "MaxKernel": "25.0.0"}),
        ("AirportItlwm-25A354-OUI.kext", True, "Intel BE200 8086:272B - 25A354 WCL with static OUI and assoc-fail SCAN state fix", "Contents/MacOS/AirportItlwm", {"Arch": "x86_64", "MinKernel": "25.0.0", "MaxKernel": "25.0.0"}),
    ]
    cfg["Kernel"]["Add"] = [make_kext_entry(*spec) for spec in kext_specs]
    cfg["Kernel"]["Emulate"] = {
        "Cpuid1Data": bytes.fromhex("E5060700000000000000000000000000"),
        "Cpuid1Mask": bytes.fromhex("FFFFFFFF000000000000000000000000"),
        "DummyPowerManagement": False,
        "MaxKernel": "",
        "MinKernel": "",
    }

    # 4. Misc.Tools
    cfg["Misc"]["Tools"] = [
        {
            "Arguments": "",
            "Auxiliary": True,
            "Comment": "OpenShell emergency UEFI shell",
            "Enabled": True,
            "Flavour": "OpenShell:UEFIShell:Shell",
            "FullNvramAccess": False,
            "Name": "UEFI Shell",
            "Path": "OpenShell.efi",
            "RealPath": False,
            "TextMode": False,
        }
    ]

    # 5. NVRAM
    nv_guid = "7C436110-AB2A-4BBB-A880-FE41995C9F82"
    cfg["NVRAM"]["Add"][nv_guid] = {
        "ForceDisplayRotationInEFI": 0,
        "SystemAudioVolume": b"\x46",
        "bluetoothExternalDongleFailed": b"\x00",
        "bluetoothInternalControllerInfo": b"\x00" * 14,
        "boot-args": "-v keepsyms=1 debug=0x100 revpatch=sbvmm,cpuname revcpu=1 amfi_get_out_of_my_way=0x1 ipc_control_port_options=0 -ibtcompatbeta xegfx.nvram_trace=0 xegfx.irqoff_check=0 -xedisp=1 -s0ixd3 -s0ixnogpureset -s0ixdbg -s0ixwifipm xegfx.dyn_psr=1 -cpufbeta",
        "csr-active-config": bytes.fromhex("430A0000"),
        "prev-lang:kbd": b"zh-Hans:252",
        "run-efi-updater": "No",
    }

    # 6. PlatformInfo
    if random_smbios:
        serial, mlb, sys_uuid, rom = gen_random_smbios_placeholder()
        cfg["PlatformInfo"]["Generic"].update(
            {
                "SystemSerialNumber": serial,
                "MLB": mlb,
                "SystemUUID": sys_uuid,
                "ROM": rom,
            }
        )

    # 7. UEFI.Drivers
    def make_drv(path: str, enabled: bool, comment: str) -> dict:
        return {
            "Arguments": "",
            "Comment": comment,
            "Enabled": enabled,
            "HideVerbose": False,
            "LoadEarly": False,
            "Path": path,
        }

    cfg["UEFI"]["Drivers"] = [
        make_drv("OpenRuntime.efi", True, "OpenCore runtime services"),
        make_drv("OpenHfsPlus.efi", True, "HFS+ filesystem driver"),
        make_drv("ResetNvramEntry.efi", True, "NVRAM reset picker entry"),
        make_drv("ToggleSipEntry.efi", True, "SIP toggle picker entry"),
        make_drv("LegionCbmrFix.efi", True, "Lenovo CBMR unload driver (fixes 0x180000000 pmap_recycle_page panic)"),
    ]
    return cfg


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="构建或校验 ThinkBook 14 G7+ IAH OpenCore config.plist")
    parser.add_argument(
        "--output",
        type=Path,
        default=DEFAULT_CONFIG_PATH,
        help="输出 plist 路径（默认 config/config.plist）",
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="检查磁盘上的目标 plist 与脚本确定性输出是否逐字节一致（供 CI 门禁）",
    )
    parser.add_argument(
        "--random-smbios",
        action="store_true",
        help="生成随机测试三码（仅用于本地 U 盘测试，切勿带入 --check 或 PR）",
    )
    args = parser.parse_args(argv)

    if args.check and args.random_smbios:
        print("错误：--check 不能与 --random-smbios 同时使用", file=sys.stderr)
        return 2

    cfg = assemble_config(random_smbios=args.random_smbios)
    rendered = plistlib.dumps(cfg, sort_keys=False)

    if args.check:
        if not args.output.is_file():
            print(f"缺失目标文件: {args.output}", file=sys.stderr)
            return 1
        actual = args.output.read_bytes()
        if actual != rendered:
            print(
                f"不一致：{args.output} 与 config/build_config.py 生成结果不匹配，请先运行 python3 config/build_config.py",
                file=sys.stderr,
            )
            return 1
        print(f"OK: {args.output} matches build_config.py deterministically ({len(actual)} bytes)")
        return 0

    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(rendered)
    print(f"Generated: {args.output} ({len(rendered)} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
