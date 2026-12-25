# 硬件与实测记录

> 本页保存详细技术档案；项目首页只保留关键结论。最后更新：2026-12-26。

## 实测基线

| 项目 | 状态 |
| :--- | :--- |
| 机器 | Lenovo ThinkBook 14 G7+ IAH（`21TK`），OEM id `CB-01` |
| CPU | Intel Core Ultra 9 285H，6P + 8E + 2LPE |
| 核显 | Intel Arc 140T，`8086:7D51` |
| 面板 | 天马 `TL160MDMP01-0`，3072 × 1920 @ 120 Hz |
| 系统 | macOS Tahoe 26.0（25A354），正式 `MacBookPro16,2` 三码 |
| 引导 | OpenCore RELEASE 1.0.8，内置 NVMe ESP 主引导 + 外置 U 盘首位救砖 |
| 双系统 | 内置 Win11 原厂引导零改动，外置 U 盘保留首位离线救砖基线 |

## 睡眠与待机

### 68 小时纯电池合盖长睡（2026-12-03 → 12-06）

未接充电器、USB Hub、外置 U 盘或 USB 网卡，板载有线未接网线。Wi-Fi 与蓝牙保持开启，ELAN 指纹与无线接收器在位。全程未重启。

| 指标 | 实测 |
| :--- | :--- |
| 睡眠时长 | **68.08 h**（12-03 23:51 合盖 → 12-06 19:56 开盖） |
| `SLP_S0` 驻留 | **99.6%**（67.81 h） |
| 离电净耗 | **40% / 68 h**（100% → 60%，约 `0.59%/h`，平均约 `0.5 W`） |
| DarkWake | 约 65 次维护唤醒与 1 次 EC 唤醒，均自动复睡，未误亮屏 |
| 开盖唤醒 | **2.516 s** 一次亮屏 |
| 零错误核验 | 无新增 panic，无 GPU 复位 / MMIO 报错，WindowServer 未重启 |

已知观察：醒后 `com.apple.dock.extra` 崩溃过一次，系统已自动拉起；最后一次停机的 PMC 阻塞域为 13 项。两项都在跟踪。

### 7 小时整晚（2026-12-02）

2026-12-02 完成 7 小时整晚睡眠与次日电源键唤醒验收。本轮未连接充电器、USB Hub、外置 U 盘或 USB 网卡，BE200 关闭、蓝牙关闭、指纹模组断开。

| 指标 | 实测 |
| :--- | :--- |
| 整晚 `SLP_S0` | **98.90%**（22:15 → 05:24） |
| 平均 C10 | **99%** |
| 离电休眠净耗 | **6% / 7h**（94% → 88%，约 `0.86%/h`） |
| 唤醒后 EC 响应 | **2.517 s** 一次亮屏 |
| 零错误核验 | 唤醒后 `panics` 与 `appsleepd aborts` 均为 `0` |

### 唤醒链路

`SSDT-ECWAKE-ThinkBook.aml`（`ECWK`）+ `ThinkBookECWake v1.2.2` 在睡前排空 `_Q47`，醒后执行 25 ms EC 响应等待，并配合 `mode=3` S0ix 默认行为。

### 图形 S0ix PM 基石补丁

- `0038`（`XeGfxDisplay` Stage 3d）：注册 `kXeFBPowerStates[3]`、透传 `setPowerState()`、在 `'pwrs'` 显式派发 `WillSleep`/`DidWake` 并以 `fBlanked` 防止睡中背光反弹。
- `0039`（`XeGfx` PM 基石）：六阶段 `i915_pm_ops` 调度与熔断状态机、修复 `PCI_POWERSTATE_D3_HOT=3` 进真硬件 D3hot（睡中直降 ~5 W）、默认常驻 `mode=3` 并嵌入 `mtl_dmc.bin`。
- `0040`（`drm-kmod` `s2idle` 保活 GT RC6）：在 `intel_gt_pm.c` 补齐 `ACPI_STATE_S3` 早退分支，在 `mode=2/3` S0ix 挂起时保活 GT RC6（恢复 `XCPM C2: 99%`，睡中再降 ~1 W）。
- 配合既有增量补丁 `0005`/`0007`/`0008`/`0009`/`0018`/`0019` 构成完整核显 S0ix 睡眠闭环，详情与应用顺序见 [patches/README.md](../patches/README.md)。
- **第二批待补导出项（待测试机联机后补齐独立补丁）**：
  - `linux_idr.c`：`idr_preload()` 在 `sched_pin()` 关抢占临界区调用 `malloc(..., M_WAITOK)` 前后对称执行 `sched_unpin()/sched_pin()` 并重取 `DPCPU_GET(linux_idr_cache)`，根治启动期偶发 `thread_invoke: preemption_level 1` 内核 Panic；
  - `XeGfxAccel` Cand 1 + 阶段 1b：睡前 `drain_flips` 排空与醒后 `15 s` latch 宽限窗防自废加固（`debug.xegfxaccel_iop_xe_latch_ms` 默认 `60 ms` + `nvXeTryRecoverUncertain()` 恢复），防止偶发单次 `25 ms` latch 超时永久自废零拷贝退回线性花屏。

## 桌面流畅度

日常桌面与 Dock 动画由 Arc 140T 硬件加速。主要瓶颈是 Tahoe `Liquid Glass` 的 45-Pass 实时模糊链。

| 场景 | 实测 |
| :--- | :--- |
| 重模糊前台焦点 | 约 `60 fps`；失焦后恢复 `80–90+ fps` |
| Stage Manager | 约 `60 fps` |
| Edge 重毛玻璃滚屏 | 约 `78 fps` |
| 动态壁纸 | 切换 `0.29–0.62 s`，空闲 CPU `0%` |

补丁与逐项验证说明见 [patches/README.md](../patches/README.md)。

## 视频硬件解码（M1 → M2 → M3，2026-12-07）

通过启用独立媒体 GT1（`vcs0`/`vcs1`/`vecs0` + GuC/HuC clear-media/GSC `r102.1.15.1926`）、Mesa ANV Vulkan Video 解码与基于 MIT `videotoolbox`（精简共享版 FFmpeg 9.0.2 + `vtdirect` 零拷贝直写 `IOSurface`）的系统级 VideoToolbox 插件注册，实现 4 路硬件视频解码：

| 编解码器与样本 | 路径 | 吞吐（`vtdec --async`） | 像素级校验 |
| :--- | :--- | :--- | :--- |
| 4K60 H.264 High 8-bit (`420v`) | `path=direct` 零拷贝 | **`245.0 fps`**（`4.08 ms/f`，`cpu 1.09 ms`） | 与 Apple 软解 100% MD5 一致 |
| 4K60 HEVC Main 8-bit (`420v`) | `path=direct` 零拷贝 | **`422.9 fps`**（`2.37 ms/f`，`cpu 1.13 ms`） | 与 Apple 软解 100% MD5 一致 |
| 4K60 HEVC Main10 10-bit (`x420`) | `path=direct` 零拷贝 | **`368.9 fps`**（`2.71 ms/f`，`cpu 1.23 ms`） | 与 Apple 软解 100% MD5 一致 |
| AV1 Main 8-bit / 10-bit | `path=direct` 零拷贝 | **`1684.8` / `1776.4 fps`**（320p 样片） | 与 `libavcodec` 100% MD5 一致 |
| VP9 Profile 0 8-bit | `path=direct` 零拷贝 | **`324.5 fps`**（320p 样片） | 零错误，deferred copy 正常 |

- **应用与浏览器端到端实测**：
  - **QuickTime Player**：播放 4K60 HEVC 10-bit 自动走 `Vulkan Video direct` 零拷贝硬解。
  - **Microsoft Edge（默认沙盒）**：GPU 进程与 `VTDecoderXPCService` 零拦截加载全部解码库；4K60 H.264（`59.37 fps / 0 丢帧`）较软解整机实拍功耗直降 **`-5.30 W`**（`39.28 W → 33.98 W`），用户态 CPU 占用由 `10.4%–13.2%` 降至 `4.5%–6.5%`（`idle 91.5%`）。
  - **亮屏待机与 S0ix 零退化**：开启 GT1 后空载 **GT0 RC6 `99.8%`**、**Media GT1 MC6 `100%`**、`PSR1 + DMC DC5`（`dc_en=0x2 dc_st=0x2 idle=1`）正常工作，日常满载外设（含 USB 3.1 Hub + USB 千兆网卡 + 无线接收器）亮屏空载回稳至 **`11.66 W`**；75 s S0ix 回归维持 `C10: 99%`、`SLP_S0` 零新增阻塞域。
  - **已知沙盒边界**：Safari `com.apple.WebKit.GPU` 受 macOS 系统沙盒硬性限制，禁止映射 `/Library/GPUBundles/` 下第三方 GPU 插件；Chrome / Edge / QuickTime / IINA / mpv / FFmpeg 均无此限制。PXP/HDCP 因 macOS 无 MEI 不支持。

## 稳定性与显存内存优化（2026-12-07）

在完成 4 路视频硬解后，针对长时日常使用暴露的 4 项问题完成根治并经重启看门狗验收（`0034`–`0037`）：

| 优化项 | 补丁 | 实机验收结果 |
| :--- | :--- | :--- |
| 开机亮度条同步 | `0034` | `XeGfxDisplay` 补齐 `brightness-probe` / `linear-brightness-probe` 双向换算，消除开机后控制中心滑块回退满格 |
| 长时碎片化卡死根治 | `0035` | `XeGfx` 默认连续多页 shmem 下调至 `16` 页并引入无锁自适应退避与 `60 s` 冷却，根治运行约 1 h 后因 `vm_page_find_contiguous(num=64)` + `zone_gc()` 导致的 `9–44 s` 整屏卡死（稳态 `vm_page_find_contiguous=0`、`pop 1.33 µs/page`） |
| 局部 Tile4 棋盘格花屏根治 | `0036` | `XeMTLDriver` 将扫描面/内容表升级为互斥锁保护的 `(id, w, h, row)` 四元组门禁并前移 `nvmtl_keep_verdict`，彻底消除内核回收 `IOSurfaceID` 引发的 Electron/Chromium 局部花屏与 `Tile4 ... refused` 刷屏 |
| 分级显存池降 Wired 内存 | `0037` | `WindowServer` 保留满规格池、非 `WindowServer` 客户端改用紧凑池（支持 `XEMTL_MEM_TIER=full\|compact`）；36 进程重度场景下 Kernel Wired 由 `11.10 GiB` 降至 **`7.96 GiB`（`-28.3%`）**、`XeGfx vm live` 由 `5.53–6.22 GiB` 降至 **`3.04 GiB`（`-45% ~ -51%`）**、活跃 `xg_vm_run` 由 `101,147` 降至 **`57,981`（`-42.7%`）** |

## 内建 PDM 阵列麦克风（ArlDmic v1.0.0，2026-12-09）

通过自研三层全双工驱动栈 `ArlDmic v1.0.0`（[kexts/ArlDmic/](../kexts/ArlDmic/)：`ArlDmic.kext` 伴生内核扩展 + `arldmicd` 守护进程 + `ArlDmic.driver` CoreAudio HAL 插件，搭配 Intel 官方签名 SOF IPC4 固件 `thesofproject/sof-bin v2026.09.2`），彻底打通 Arrow Lake-H ACE 1.5（`8086:7728`）直连双麦 PDM DMIC0 阵列并与 `ALC257` 扬声器真全双工共存：

- **全双工硬件根因与解决**：实测定位到 ACE 1.5 Core 0 释放复位（`BAR4+0x178D04 bit 0`）会冻结传统耦合态 `SD10` 扬声器输出流。`arldmicd` 在 DSP 激活期间监听 `SD10.RUN`，2 ms 内动态解耦 `SD10`（`PPCTL[10]=1`）并通过 SOF IPC4 Pipeline 1（`HDA_HOST_OUT -> HDA_LINK_OUT -> PPLC[10]`）直通发声；停止录音后自动复耦 `SD10`、彻底关闭 DSP 电源域（`HFDSSCS=00000000`）并异步刷新 `AppleHDAEngineOutput` 回 `48 kHz`。
- **硬件采样与音频质量**：硬件 PDM 升级至 ACE 1.5 高性能 **`3.84 MHz / OSR=80 / 195-tap FIR`**（原始静默底噪 `-82.1 dBFS`），HAL 侧执行双麦相干平均 `0.5*(L+R)`、二阶 Butterworth `110 Hz` 高通 + `10 kHz` 低通滤波、默认 `+30.0 dB` 校准增益与软限幅。语音备忘录实测人声清晰、零削波（峰值 `-13.1 dBFS`、语音 RMS `-24.4..-28.5 dBFS`、安静段 `-46.9 dBFS`）。
- **S0ix 零退化验收**：`ArlDmic.kext` 在 `setPowerState(0)` 睡前自动停流并下电 DSP；实机 S0ix 短睡验证维持 `IOPMSystemSleepType=7`、`Last SLP_S0 blockers at halt` 精确保持原有 11 项（零新增阻塞域），唤醒后内建扬声器与全双工 DMIC 均直接正常工作。

## CPU 电源管理与能效调优（ThinkBookHWPFix v1.1.1 + CPUFriend v1.0.4）

针对 Core Ultra 9 285H（Arrow Lake-H）在原版 XCPM（按 `100 MHz/unit` 写 `max=54`）下因 `IA32_HWP_CAPABILITIES (MSR 0x771)` 异构非线性刻度（P-core `hi=87` ≈ `62.1 MHz/unit`、E-core `hi=63` ≈ `71.4 MHz/unit`、LP-E `hi=25` `100 MHz/unit`）导致 P-core 被锁死在 `3.23–3.25 GHz`、E-core 被锁死在 `3.78 GHz` 的问题，采用自研 Lilu 插件 `ThinkBookHWPFix v1.1.1` 配合 `CPUFriend v1.3.0 + CPUFriendDataProvider v1.0.4`（M3 平衡分档）无损修正（详见 [kexts/ThinkBookHWPFix/README.md](../kexts/ThinkBookHWPFix/README.md)）：

- **无损机制**：通过 5 字节 `routeFunctionShort` 挂接 `xcpm_set_pstate`，引入 `lastRawReq / gLastRawPkg` 原始 XCPM 值幂等缓存根除 `lowpowermode=1` 二次缩放；默认固化 M3 平衡策略（`per_core=1` 清零 `MSR 0x774` bit 42 并继承包级上限、`desired_zero=1` 硬件自主选频、`epp_override=-1` 保留 `CPUFriendDataProvider v1.0.4` 全局 `EPP=0x68`、`PB=6`、`KERNEL=0x38`、`THRU_TIER2=0x48`、`BACKGROUND=0xC0`、`lpm_ratio=28`），支持 `sysctl debug.arlhwp.*` 在线观测/切换及 `-arlhwpoff` 紧急回退。
- **285H 实测能效**：满载解锁 P-core `3.25 → 4.88–4.99 GHz`（16 核 `83.28 W`）、E-core `3.78 → 4.45–4.48 GHz`；M3 平衡定版常规桌面均频 **`1392–1622 MHz @ 16.37–16.70 W`**（4 进程突发 `11.80M ops`，达满血 `M1` 95.9%）；`lowpowermode=1` 严格钳位 `HWP_PKG=45` / P-core `45` / E-core `39` 且零二次放大，开机看门狗（`elapsed_s=126`）一次通过、零新增 `.panic`。
- **型号边界**：Core Ultra 5 225H 等不同批次型号的 HWP 刻度与功率曲线不同，切勿直接盲目套用，须结合 `sysctl debug.arlhwp.status` 实机核验。

## 硬件状态

| 状态 | 功能 |
| :--- | :--- |
| ✅ 已可用 | Arc 140T 硬件加速、B1 跨重启亮度记忆、C1 硬件光标、动态 PSR1、DMC DC5 压降（用户态模板与开关见 [config/gpubundles/](../config/gpubundles/README.md)） |
| ✅ 已可用 | 独立媒体 GT1 + Vulkan Video + VideoToolbox 硬件解码（H.264 / HEVC 8&10-bit / AV1 / VP9） |
| ✅ 已可用 | CPU HWP 异构刻度修正与 M3 平衡能效分档（[ThinkBookHWPFix v1.1.1](../kexts/ThinkBookHWPFix/README.md) + `CPUFriend v1.3.0` / `CPUFriendDataProvider v1.0.4`） |
| ✅ 已可用 | I219-V 板载有线 S0ix、BE200 Wi-Fi 7、BE200 蓝牙 v2.5.3 |
| ✅ 已可用 | ALC257 声卡（SimpleHDA + AppleALC）与内建 PDM 阵列麦克风（ArlDmic v1.0.0 全双工） |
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
- 其他无驱动平台芯片组器件

## 同模具不同配置社区实测对照（Core Ultra 5 225H / macOS Tahoe 26.7.3）

在同模具 ThinkBook 14 G7+ IAH（`21TK`，BIOS `R6CN27WW`）低配子型号上的实机复现与对照结果（仓库参考：[SorasakiHinaHusband/ThinkBook-14-G7-IAH-225H-Hackintosh](https://github.com/SorasakiHinaHusband/ThinkBook-14-G7-IAH-225H-Hackintosh)）：

| 项目 | 差异 / 实测结果 |
| :--- | :--- |
| CPU / 核显 | Core Ultra 5 225H / Intel Arc 130T（`8086:7D51`，rev `0x03`） |
| 屏幕面板 | 京东方 `BOE0D32`（`NS145F8M-N62`，`3072×1920 @ 60/120 Hz`，非 DSC 4-lane HBR3） |
| 触控板 / 指纹 | ELAN `ELAN06FA`（`-vi2c-force-polling`）；本批次无 USB 指纹模组 |
| 系统版本 | macOS Tahoe `26.7.3 (25G342)`（BE200 按 `MinKernel`/`MaxKernel` 切换 `AirportItlwm-Tahoe-BE200.kext`） |
| `ArlDmic v1.0.0` | 在 `26.7.3` + `225H` 上零警告编译并通过实测，内建双麦全双工与 ALC257 扬声器直通播放正常 |
| BayHub SD 读卡器 (`1217:8621`) | PCI 路径 `PciRoot(0x0)/Pci(0x1C,0x1)/Pci(0x0,0x0)`（`/RP02@1C,1/PXSX@0`）；仅注 `compatible=pci14e4,16bc` 时原生 `AppleSDXC 3.5.4` 卡在 `Card Present=Yes / Card Configured=No`，叠加 `CtlnaSDXC.kext` v1.9.0 后在 `26.7.3` 上正常识别读卡 |
| 联想 EC (`YogaSMC`) | `YogaSMC.kext` v1.5.3 正常匹配原生 ACPI `VPC0` (`VPC2004`)，电池 80% 养护阈值与模式控制可用 |
| `0036` (`Tile4` 四元组守卫) | 在 `26.7.3` 实测消除音量 HUD、弹窗、微信 / QQ 单窗口局部花屏 |
| 办公软件渲染对照 | **Microsoft Office 365 for Mac 实测完全正常**；**WPS Office for Mac** 因定制 `QtOpenGLKso` 强依赖非空 Metal 设备（排除出 `xemtl-allow.txt` 会 `SIGSEGV`）且内容区走苹果 OpenGL-over-Metal → `NVMTLGL` 桥接（关 `XEMTL_NO_GL_BRIDGE=1` 变纯白页），卡片圆角阴影与部分控件存在黑点锯齿/斜切条纹，供上游 `NVMTLGL` 排查参考 |
