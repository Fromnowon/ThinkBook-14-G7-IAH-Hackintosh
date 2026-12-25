# ThinkBookHWPFix（v1.1.1）与 CPUFriend M3 能效协同

本目录维护面向 Lenovo ThinkBook 14 G7+ IAH（Arrow Lake-H / Core Ultra 9 285H）的轻量 Lilu `1.7.2` 内核插件 [ThinkBookHWPFix.cpp](ThinkBookHWPFix.cpp)，与 `CPUFriend v1.3.0` + [CPUFriendDataProvider.kext](../CPUFriendDataProvider.kext/Contents/Info.plist)（`v1.0.4` M3 平衡分档）协同工作。

## 1. 背景与无损修复原理

- **根因**：在原版 macOS XCPM（Ice Lake 仿冒）下，XCPM 按传统 `1 unit = 100 MHz` 刻度向 `MSR 0x774 (IA32_HWP_REQUEST)` 与 `MSR 0x772 (IA32_HWP_REQUEST_PKG)` 写入 `max=54, desired=54`。实测 Core Ultra 9 285H 的 `IA32_HWP_CAPABILITIES (MSR 0x771)` 为异构非线性刻度——**P-core `hi=87`（约 `62.1 MHz/unit`）、E-core `hi=63`（约 `71.4 MHz/unit`）、LP-E-core `hi=25`（`100 MHz/unit`）**，导致 6 个 P-core 被锁死在 `3.23–3.25 GHz`、8 个 E-core 被锁死在 `3.78 GHz`。
- **`ThinkBookHWPFix v1.1.1` 机制**：
  - 启动时经双符号 RIP 反向锚定定位 `xcpm_set_pstate`，仅使用 Lilu `routeFunctionShort` 覆写前 5 字节 PIC 序言；完整保留原生 `_xcpm_hwp_enabled`、零额外定时器、零破坏 S0ix 深度睡眠。
  - 引入 `lastRawReq / gLastRawPkg` 原始 XCPM 写入值幂等缓存，消除 `lowpowermode=1` 下 `pkgMax=45 <= 54` 导致的二次缩放缺陷。
  - 默认固化 **M3 平衡模式**：`per_core=1`（清零 `MSR 0x774` bit 42 `Package_Control`，使 P/E/LP-E 核独立按真实刻度控频，同时以包级原始上限钳位单核 `max` 确保低电量/热限频严格生效，且 `HWP_PKG` `des=0` 防止 P 核刻度污染小核）+ `desired_zero=1`（单核硬件自主选频）+ `epp_override=-1`（原生遵循 `CPUFriend` 分档 EPP）。
- **`CPUFriend v1.3.0 + CPUFriendDataProvider v1.0.4`（M3 平衡分档）**：
  - 基于 `MacBookPro16,2` 频率向量定制：全局 `EPP=0x68`、`perf-bias=6`、`lpm_ratio=28`（`2.8 GHz`），分档 QoS 为 `REALTIME_SHORT=0x00`、`KERNEL=0x38`、`THRU_TIER2=0x48`、`THRU_TIER3=0x68`、`THRU_TIER4=0xA8`、`THRU_TIER5=0xC8`、`BACKGROUND=0xC0`。
  - OpenCore `Kernel.Add` 加载顺序须满足：`Lilu.kext` → `CPUFriend.kext` → `CPUFriendDataProvider.kext` → `ThinkBookHWPFix.kext`。

## 2. 编译构建

依赖 `MacKernelSDK`（锁定 `a2ba595`）与 `Lilu 1.7.2` 源码头文件，执行 [build.sh](build.sh)（启用 `-Wall -Wextra -Werror -Wframe-larger-than=1024` 零警告编译）：

```bash
MAC_KERNEL_SDK=/path/to/MacKernelSDK \
LILU_DIR=/path/to/Lilu/Lilu \
./build.sh
```

若本地尚未准备 SDK/Lilu，可传入 `--fetch-sdk` 自动拉取至 `/tmp`：

```bash
./build.sh --fetch-sdk
```

构建产物输出至 `build/ThinkBookHWPFix.kext`（可通过 `OUT_DIR` 覆盖）。

## 3. 运行时 `sysctl` 诊断与启动参数

| 接口 / 启动参数 | 默认值 | 说明 |
| :--- | :--- | :--- |
| `sysctl debug.arlhwp.status` | 只读 | 输出每核 `cap(hi,g,e,lo,r100)`、实时 `MSR 0x774/0x772`、`MSR 0x610 PL1/PL2` 与 hook 统计 |
| `debug.arlhwp.enable` | `1` | `1` 启用 Arrow Lake 刻度缩放；`0` 透明直通原版 XCPM 并恢复缓存的原始 MSR 值 |
| `debug.arlhwp.desired_zero` | `1` | `1` 单核硬件自主选频（`Desired=0`，默认 M3）；`0` 按真实刻度缩放每核 `desired` |
| `debug.arlhwp.per_core` | `1` | `1` 清零 `MSR 0x774` bit 42 实现 P/E/LP-E 独立控频；`0` 保留原版 `Package_Control` 位 |
| `debug.arlhwp.epp_override` | `-1` | `-1` 保留 `CPUFriend`/XCPM 分档 EPP；`0..255` 在线标定覆写 EPP |
| `-arlhwpoff` | 启动参数 | 紧急禁用 `ThinkBookHWPFix` 插件，回退至原版 XCPM |
| `-arlhwpdbg` / `-arlhwpbeta` | 启动参数 | 开启调试日志 / 放宽内核版本范围限制（默认允许 Sonoma–Tahoe） |

## 4. Core Ultra 9 285H 实测能效

- **满载频率解锁（`lowpowermode=0`）**：P-core 由 `3.25 GHz` 恢复至 **`4.88–4.99 GHz`**（16 核满载释放 **`83.28 W`**），E-core 由 `3.78 GHz` 恢复至 **`4.45–4.48 GHz`**。
- **M3 平衡档日常能效（v1.1.1 + `CPUFriendDataProvider v1.0.4`）**：开机看门狗一次通过（`elapsed_s=126`，零新增 `.panic`）；常规桌面均频 **`1392–1622 MHz @ 16.37–16.70 W`**，4 进程突发吞吐 **`11.80M ops`**（达满血 `M1` 档的 `95.9%`）。
- **低电量模式校验（`lowpowermode=1`, `lpm_ratio=28`）**：严格钳位至 `HWP_PKG=45` / P-core `45` / E-core `39` 且零二次放大，退出低电量模式后即时恢复 `max=87/63/255`。

更多整机实测档案见 [../../docs/status.md](../../docs/status.md)。

## 5. Core Ultra 5 225H 及其他型号适配提醒

> **切勿在 225H 或其他 Arrow Lake-H 子型号上盲目套用当前参数。**
> 尽管插件会按核动态读取 `MSR 0x771` 与 `CPUID 0x16/0x1A`，但 LP-E 核 `2500 MHz` 识别阈值（`coreType == 0x20 && nativeModel == 0x2 && highest <= 42`）以及 `CPUFriendDataProvider v1.0.4` 的 M3 曲线均基于 **Core Ultra 9 285H** 实机标定。225H 用户首次接入时请保留 `-arlhwpoff` 兜底，先通过 `sysctl debug.arlhwp.status` 核对各核真实 `cap(hi, g, e, lo, r100)` 与 `PL1/PL2`，再按本机实测独立验证频点、功耗与低电量模式行为。
