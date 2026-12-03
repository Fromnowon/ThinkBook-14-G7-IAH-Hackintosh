<h1 align="center">ThinkBook 14 G7+ IAH</h1>

<p align="center"><sub><strong>macOS Tahoe 26.0</strong> · Core Ultra 9 285H · Arc 140T　|　<strong>简体中文</strong> · <a href="README.en.md">English</a></sub></p>

<p>
  <picture>
    <source media="(max-width: 520px)" srcset="assets/wake-milestone-mobile.svg">
    <img src="assets/wake-milestone.svg" width="100%" alt="2026-12-02 最新进展：无 U 盘 NVMe 双系统（零破 Win11）与 ELAN 指纹（锁屏/管理员/sudo + RidgeKeyHUD）实机打通，7 小时 S0ix 整晚过夜 98.9% 驻留 2.5s 秒醒，PSR1+CPUFriend 显著降耗。">
  </picture>
</p>

<p align="center">
  <picture>
    <source media="(max-width: 520px)" srcset="assets/compatibility-snake-mobile.svg">
    <img src="assets/compatibility-snake.svg" width="100%" alt="日用适配矩阵：100 格寄存器像素蛇，91% 已可用（PASS），7% 已知不足（WARN），2% 待验证（TODO）。">
  </picture>
</p>

| 日用适配估计 | 包含哪些功能 |
| --- | --- |
| 🟩 **91% 已可用** | **显示与输入**：Arc 140T 驱动 3072 × 1920 @ 120 Hz 内屏并支持 `B1` 跨重启亮度记忆、`C1` 120 Hz 硬件光标（`1373 us` 零超时启用）、无损动态 PSR1 / `DMC DC5` 省电与 `XeMTL` 描述符快照/台前调度/App Sandbox 硬件加速；Goodix `GXTP5100`（GPIO 中断、防跳点与 `I2C0` LPSS D3 PM 唤醒）、内建键盘、亮度键与电池正常。<br>**指纹与交互**：ELAN `04F3:0C8C`（`XHCI.HS05`）经 `RidgeKey 1.1.1`（`libfprint elanmoc` 免补丁握手，保留 Win11 指纹）已实机打通**锁屏指纹解锁、14 项系统管理员弹窗与终端 `sudo`**，配套自研零轮询全局置顶提示窗 [RidgeKeyHUD](tools/fingerprint/RidgeKeyHUD/)（零内核/EFI 改动、零睡眠断言）。<br>**联网与声音**：I219-V v4 千兆有线（归位内建 `en0`）、BE200 Wi-Fi 7（`en2` 关联与 D3hot 重连）及蓝牙 `v2.5.3`、`ALC257`（`SimpleHDA + AppleALC`）、`UTBMap`（XHCI 11 + TXHC 2）。<br>**引导与睡眠**：OpenCore 1.0.8 已迁移至**内置 NVMe ESP（`\EFI\OC\` + 独立 UEFI 启动项）实现无 U 盘 3s 双系统引导**，原厂 `\EFI\Microsoft\` 与 `\EFI\Boot\bootx64.efi` 零改动，外置 U 盘保留首位作为救砖基线；开机默认常驻 `mode=3` S0ix 挂起，`ECWK + ThinkBookECWake v1.2.2` 与 `0007`/`0008`/`0009` 补丁实现 7 小时过夜 `98.9%` `SLP_S0` 与电源键/开合盖 `2.5s` 稳态亮屏，配合 `CPUFriend 1.3.0` + 动态 PSR1 显著压降桌面与办公功耗。 |
| 🟥 **7% 已知不足** | **极限模糊负荷**：Tahoe 前台焦点触发 45-Pass `Liquid Glass` 实时模糊链时，GPU 重采样自身仍使极端合成场景停在 ~`60 帧/秒`（`XeMTL` 加速与 `C1` 硬件光标已将指针独立解耦并将 Dock 滑动由 `48.65` 提至 `60.43 帧/秒`，切走焦点可恢复 `80–90+ 帧/秒`）。<br>**待机耗电**：早期带 USB Hub 等外设过夜约 `1.22%/h`，仍有剩余 `11` 项 PMC 阻塞域待压降。 |
| 🟨 **2% 待验证** | **外设实验**：BayHub SD 读卡器冷启动读卡（`SSDT-O2SD-8621.dsl` + `CtlnaSDXC`）。<br>**纯电池长睡复测**：修复唤醒并拔除外设后的纯电池整晚续航复测。 |

<p align="center"><sub><a href="#源码构建与开发者协作">源码协作</a>　·　<a href="#实机记录">实机记录</a>　·　<a href="#后续验证">后续验证</a></sub></p>

## 源码构建与开发者协作

本仓库**仅面向具备独立编译与内核/ACPI 排障能力的开发者协作**，已彻底移除面向终端用户的免编译分发包与一键安装包。全部平台适配成果均以可审计的真源形式维护：

| 目录 / 入口 | 定位与职责 | PR 协作边界 |
| :--- | :--- | :--- |
| [acpi/](acpi/) | 11 张生产启用 `.dsl` 源码、[APIC 转换工具](acpi/x2apic_to_lapic.py)与 [实验表](acpi/experimental/) | 全部表强制 `If (_OSI ("Darwin"))` 隔离以保护原厂 Windows 11；用于修复 S0ix 约束、设备电源或 `GPRW` |
| [config/build_config.py](config/build_config.py) | 声明式 OpenCore `1.0.8` 生成脚本（产出占位于 [config/config.plist](config/config.plist)） | 统一管理 `ACPI.Patch`、`DeviceProperties`、39 项 `Kernel.Add` 与 `boot-args`；PR 改脚本后必须同步导出 `.plist` |
| [kexts/ThinkBookECWake/](kexts/ThinkBookECWake/) | `ECWK`（`TBEC0001`）GPE `0x6E` EC 唤醒协同与 BE200 `ASPM L1` 恢复驱动 C++ 源码与 [build.sh](kexts/ThinkBookECWake/build.sh) | 睡前排空 `_Q47`、唤醒源提权与 BE200 `ASPM L1` 自动恢复；另附机型 Codeless [ThinkBookI2CArrowLakeH.kext](kexts/ThinkBookI2CArrowLakeH.kext/Contents/Info.plist)、[UTBMap.kext](kexts/UTBMap.kext/Contents/Info.plist) 与 [CPUFriendDataProvider.kext](kexts/CPUFriendDataProvider.kext/Contents/Info.plist) |
| [patches/](patches/) | 锁定上游 Commit 的补丁栈（见 [upstream.lock.json](patches/upstream.lock.json)） | 涵盖 `i219-v`、`be200`、`voodoo-i2c`（LPSS D3 PM / `INTC105E` / `GXTP5100`）及 `graphics/`（含已转正的 `XeMTL` / `C1` 光标 / 沙盒 `XGDR` / 动态 PSR1+DC5 补丁） |
| [tools/s0ix/](tools/s0ix/) | 只读 S0ix、PMC 阻塞域、唤醒源与纯电池功耗采集脚本 + [脱敏脚本](tools/s0ix/redact.sh) | 用于提交睡眠耗电修复或图形优化 PR 前采集可复核的 A/B 实测对比 |
| [tools/fingerprint/RidgeKeyHUD/](tools/fingerprint/RidgeKeyHUD/) | 原生 Cocoa（Objective-C）全局置顶指纹验证提示悬浮窗（配套 `RidgeKey`） | `kqueue` 事件驱动零轮询（空载 `0% CPU`、零睡眠断言），全屏应用上方置顶且不抢键盘焦点 |
| [scripts/verify_repo.py](scripts/verify_repo.py) | 零依赖跨平台门禁脚本，与 [GitHub Actions CI](.github/workflows/ci.yml) 同源运行 | 自动检查配置确定性、Darwin 隔离、双系统红线、补丁完整性、断链与隐私脱敏 |

> 提交 PR 前请先阅读 [**开发者协作与 PR 指南**](CONTRIBUTING.md)（重点开放攻关：**剩余 11 项 PMC 阻塞域压降**、**45-Pass `Liquid Glass` 渲染进一步调优**、**BayHub SD 冷启动读卡**）。

## 实机记录

实测基线：`21TK`，BIOS `R6CN24WW`，Tahoe `25A354`，天马 `TMA2061` 内屏，`MacBookPro16,2` 机型身份。OpenCore `1.0.8` 生产树为 `110` 项 / `32.64 MiB` 零孤儿结构（`12` 张 Darwin 隔离 ACPI 表、`39` 条 `Kernel.Add` 中启用 `31` 项），已采用**内置 NVMe ESP 零破坏独立引导**方案落地：仅向内置硬盘 ESP 新增 `\EFI\OC\`（109 文件，占 32.62 MiB / 剩余 219 MiB）并注册独立 UEFI 固件项 `OpenCore`（`\EFI\OC\OpenCore.efi`），原厂 `\EFI\Microsoft\`、`\EFI\Boot\bootx64.efi` 与 `Windows Boot Manager` 保持零改动；固件启动顺序固定为 **`EFI USB Device` → `OpenCore` → `Windows Boot Manager`**（无 U 盘自动进硬盘 OpenCore 3s 双启，按 `F12` 可绕过 OpenCore 原厂直启 Win11，极端情况插回未改动 U 盘即可自动首位救砖）。

### 睡眠与待机

| 测试条件 | 实测结果 |
| :--- | :--- |
| **7 小时插电过夜**<br><sub>2026-12-02 现行生产基线</sub> | `01:33 → 08:34`（`7 h 01 min`）净硬件 `SLP_S0` 驻留 **`6 h 56 min 35 s`（`98.90%`）**、`C10: 99%`；期间 **5 轮静默 `DarkWake -> Maintenance Sleep`** 全部自动复睡零误亮屏，次晨单按电源键 **`2.517 s`** 一次亮屏，零崩溃 / 零 `MMIO unreliable`，醒后自动恢复 BE200 `ASPM L1`。 |
| **插电短睡功耗**<br><sub>满电、保留外设</sub> | 蓝牙与 `ALC257` 声卡全启用后，外置 USB-C 功率计读数降至 **1.60–1.61 W**；CPU 封装 C10 驻留约 **99%**，平台 SLP_S0 驻留 **91.47%–92.74%**。 |
| **纯电池过夜参考**<br><sub>早期带 USB Hub、U 盘、网卡与接收器</sub> | 在开机默认常驻 `mode=3` 下 **7.35 小时电量 92% → 83%**（约 **1.22%/h**；含醒后亮屏共 `7.93 h` 均功 **1.56 W**），期间 5 次 DarkWake 均自主回睡零崩溃（去外设纯电池续航复测待补）。 |
| **桌面亮屏空载**<br><sub>31% 亮度、`120 Hz` 同工况</sub> | 在 `ThinkBookECWake v1.2.2` + [0009](patches/graphics/0009-xegfx-irqoff-bootarg-and-pm-diag.patch) 基础上叠加 [0018](patches/graphics/0018-xegfx-dyn-psr1-and-arl-dc5-diag.patch) + [0019](patches/graphics/0019-xkpi-dyn-psr1-ondemand-vblank.patch) 无损动态 PSR1 / 按需 vblank / Arrow Lake `DMC DC5`（`xegfx.dyn_psr=1`）：保留 `120 Hz` + USB 3.1 Hub + `1000 Hz` 无线接收器同工况下，外置 USB-C 实表空载由 `12.533 W` 降至 **`9.874–10.075 W`（-21.2%）**，`dc5` 硬件计数持续递增、`WindowServer` 唤醒降至 `0.73 ms/s`（`2.39 /s`）。 |
| **日常办公轻中载**<br><sub>4 进程突发 + 120 Hz UI</sub> | 配合 `CPUFriend 1.3.0` + 分档定制 [CPUFriendDataProvider.kext](kexts/CPUFriendDataProvider.kext/Contents/Info.plist)（前台 `REALTIME_SHORT=0x00` / `USER_INTERACTIVE=0x20` / `USER_INITIATED=0x30`、`EPP=0x30`、`perf-bias=5` 解锁 AC 态交互动画帧率；后台保持 `UTILITY=0xB0` / `BACKGROUND=0xC8` 与电池 `lpm_ratio=28` 即 `2.8 GHz` 甜点）：电池自动低电量模式压至 **`11.41 W`**（实表 `12.68 W`，算力较原生 2.4 GHz 提升 `+18.7%`），AC 态兼顾高交互响应与后台省电。 |

在 `SSDT-ECWAKE-ThinkBook.aml`（`ECWK`）+ `ThinkBookECWake v1.2.2`（睡前排空 `_Q47`、醒后 `25 ms` EC 响应等待 + `GPE 0x6E` 有界轮询识别 `0x33`/`0x34` 电源键码与只读 ECMM 复核，并于开机 `+45 s` / 睡醒 `+10 s` 自动恢复 BE200 `ASPM L1`）以及 [0007-xegfxaccel-dm-dup-willsleep-guard.patch](patches/graphics/0007-xegfxaccel-dm-dup-willsleep-guard.patch)（拦截 `DarkWake -> Maintenance Sleep` 重复 `WillSleep` 导致的背光亮但纯黑屏）和 [0008-xegfx-darkwake-d3-ioctl-gate.patch](patches/graphics/0008-xegfx-darkwake-d3-ioctl-gate.patch)（`DarkWake` PCI D3 态全量 DRM ioctl/open/close 双层门禁与 `xgGtMin` 保护，消除 `MMIO unreliable` / `GuC reset` 报错）联合加固下，整晚 7 小时过夜验证命中 `dup_skip=5`、`WindowServer` PID 始终保持不变、`debug.xegfx_sleep_mode=3` 未熔断、全程 **0 条** `MMIO unreliable` / `GuC reset` / `Display Pipe` 报错且零新增 `.panic` / `.ips`，长睡唤醒可靠性已完全闭环。

### 桌面流畅度

系统设置位于前台，窗口位置固定，屏幕角落保持同一处动画。仅改变下层测试窗口是否持续重绘，得到以下整屏翻页率。

| 下层窗口静止 | 下层窗口持续重绘 |
| :---: | :---: |
| **99.4–106.5 帧/秒** | **47.5–50.6 帧/秒** |

**根因已定位与双端转正验收**：前台焦点激活 Tahoe `Liquid Glass` 实时背景捕获与模糊链时，`WindowServer` 主合成缓冲从失焦 `4–6 Pass / 11–13 Draw` 升至 `43–45 Pass / 147–149 Draw`。通过合并 [0003-xemtl-fast-desc-snapshot.patch](patches/graphics/0003-xemtl-fast-desc-snapshot.patch)（描述符块拷贝与 8 槽缓存，2 s `desc writes` 下降 `77%–81%`）、[0004-xegfx-c1-cursor-legacy-fastpath.patch](patches/graphics/0004-xegfx-c1-cursor-legacy-fastpath.patch) + [0005-xegfx-pm-cursor-reapply.patch](patches/graphics/0005-xegfx-pm-cursor-reapply.patch)（`C1` 硬件光标 `1373 us` 零超时启用并兼容 S0ix `mode=3` 唤醒重应用）以及 [0006-xemtl-window-anim-pipelining.patch](patches/graphics/0006-xemtl-window-anim-pipelining.patch)（识别只读 `newBufferWithBytesNoCopy:` 解除 `G-SUB` 预提交阻断、拆出 `nvmtl_surface_writers` 独立叶子锁将上屏类锁等待降至 `0`、提升执行队列 QoS 与缓存格式查询），系统设置获焦时 Dock 滑动由 `48.65` 提至 **`60.43 帧/秒`**，同坐标 `1324×839` 窗口 Dock `scale`/`genie` 缩放分别由 Safari `37.68–39.38` / Finder `18.96–23.80` 提至 **`47.21–66.66`** / **`28.38–39.75 帧/秒`**（**+25%–+110%**），60 s S0ix `mode=3` 睡眠/唤醒回归确认 `C10: 99%`、零超时且 `panics` 零新增。

**日常重负载、台前调度与动态壁纸硬件加速闭环（2026-12-02）**：进一步合并 [0010-xemtl-daily-perf-rootfix.patch](patches/graphics/0010-xemtl-daily-perf-rootfix.patch)（`108×108 mips-7` 只读线性别名、每 commit `surface_dirty` 去重、`.fcwarm.v1` 后台双线程预热与异步缓存写盘）、[0011-xemtl-stagemgr-lockfree-and-arena.patch](patches/graphics/0011-xemtl-stagemgr-lockfree-and-arena.patch)（台前调度 `nvmtl_ahead_lock` 去类锁、直接 ivar 缓存、隔离 `g_fetchLayout` 的 `1024` 槽描述符回收池与 `128 MiB / 32 MiB` 图像 Arena，将 `ws_main_thread` `objc_sync_enter` `169 → 0`、`cw census wait max` `132.42 → 6.36 ms`、2 s 合成吞吐 `223 → 355` 帧）、[0015-xemtl-stagemgr-deadlock-and-cmdbuf-reuse.patch](patches/graphics/0015-xemtl-stagemgr-deadlock-and-cmdbuf-reuse.patch)（消除台前调度 `100 ms` `IOSurfaceLock` 自锁超时、`__builtin_ctzll` 稀疏描述符匹配 + 32 槽 `bindtable` 复用池与 `vkResetCommandBuffer(cb, 0)` 热命令缓冲复用，将 `surface_gpu_timeouts` 清零、`anv_batch_bo_create` 占比从 `16.4%` 压至 `5.1%`、切换帧间隔 `p95` `68.7 → 41.1 ms`、`max` `169.2 → 106.6 ms`、活跃等效帧率 `29.6 → 35.1 fps`）以及 [0012](patches/graphics/0012-xegfx-sandbox-xgdr-open-close.patch) / [0013](patches/graphics/0013-xegfxaccel-sandbox-xgdr-open-close.patch) / [0014](patches/graphics/0014-libdrm-sandbox-xgdr-virtual-fd.patch) / [0016](patches/graphics/0016-xemtl-sandbox-xdg-runtime-dir.patch) / [0017](patches/graphics/0017-xemtl-sandbox-shader-cache.patch)（App Sandbox 经 `IOServiceOpen('XGDR')` `sel=20/21` 分配每进程独立虚拟 DRM minor 与专用 `xg_vfd_lock`，配合 `XeMTLDriver` 自动将沙盒进程 `XDG_RUNTIME_DIR` 及 `aircache`/`spvcache`/`MESA_SHADER_CACHE_DIR` 三套着色器磁盘缓存重定向至沙盒放行的 `e5bundlecache` / `TemporaryItems`，完整打通 `NeptuneOneWallpaper` 动态壁纸及 **Microsoft Edge / Chrome / Electron** 等全量默认沙盒应用的 Intel Arc 140T 硬件加速：动态壁纸切换由近半分钟卡顿降至 **`0.29–0.62 s`**、稳态 CPU 由 `56%–84%` 降至 **`0.0%`**，默认沙盒 Edge 重毛玻璃网页滚屏由 `13.9 fps`（`p95 = 174.8 ms`、`>100 ms: 19` 帧）跃升至 **`78.0 fps`（`p50 = 9.2 ms`、`p95 = 24.8 ms`、`max = 25.9 ms`、零掉帧）**、冷启动就绪耗时由 `4.5–5.0 s`（`402%` CPU 重编）缩短至 **`2.34 s`（窗口 `0.95 s` 可见、GPU 峰值 `133%`）**，冷重启与完整 `cycle=1` S0ix 睡醒回归零崩溃、零泄漏）。

**Metal→Vulkan 转译架构升级与内核跨进程隐式栅栏（2026-12-03）**：进一步合入 [0020](patches/graphics/0020-xegfx-mem-vmpool-and-surfsync-sysctl.patch) / [0021](patches/graphics/0021-xkpi-iosurface-implicit-gpu-fence.patch) / [0022](patches/graphics/0022-xegfxaccel-client-iosurface-ticket.patch) / [0023](patches/graphics/0023-xemtl-shared-cache-hc-lru-xgdr-and-async-surf-flush.patch)（内核态跨进程 `IOSurface` 批级全序 `i915_sw_fence` 隐式 GPU 栅栏 + 共享只读着色器缓存 + `g_hc=512` LRU + 沙盒 XGDR 句柄识别，消除 Edge 14 GB 泄漏与闪屏，将 `[cb commit]` CPU 耗时压至 `137.9–205.8 µs`）以及 [0024](patches/graphics/0024-xemtl-resset-hash-dyn-ssbo-and-fast-cache.patch) + [0025](patches/graphics/0025-mesa-anv-dyn-ssbo-push-and-bulk-desc-copy.patch) + 分档 [CPUFriendDataProvider.kext](kexts/CPUFriendDataProvider.kext/Contents/Info.plist)（`XeMTLDriver` v11 + `Mesa ANV` v3.1：内联 128 槽 C 指针哈希 `XeMTLResSet`、定址 `nvmtl_sw_tab[512]` 与无锁 `nvmtl_surface_barrier`、`pthread_mutex_trylock` 消除 `nvmtl_ahead_lock` 惊群、`nvk_buffer` 设备地址 O(1) 缓存、`XeMTLSurfKey` 零分配探针键、buffer 槽 `0..3` 升级 `STORAGE_BUFFER_DYNAMIC`、`nvmtl_spirv_bmask` `set>=2` 修复消除 232 份 Core Animation uber 着色器 192 槽全量拷贝退化，配合 `Mesa ANV` `0033` 动态偏移推流、整块 `memcpy` 描述符拷贝、`anv_slab_bo` 零 syscall 父映射复用及 `64 KB` 初始 batch BO）：`WindowServer` 描述符集复用率由 `4.9%` 跃升至 **`93.4%–93.5%`（`19×`）**，5s 描述符写入由 `1,209,213` 降至 **`55,447`（`-95.4%`）**，`anv_UpdateDescriptorSets` `_platform_memmove` 由 `123 → 1`（`-99.2%`），`anv_device_map_bo`/`unmap_bo` 由 `176 → 0`（`-100%`），`GPU_Act` 从 `34.4%–35.3%` 提升至 **`48.0%–57.6%`**；`mission_control` 压测由 `35.9 avg / 33.7 p50 / 53.6 p90 / 55.0 peak fps` 提至 **`61.4 avg / 58.2 p50 / 95.6 p90 / 120.8 peak fps`**，`stage_switch` 由 `27.3 avg / 33.7 p90 / 33.8 peak` 提至 **`36.9–37.5 avg / 33.6–40.1 p50 / 49.4–52.8 p90 / 53.0–53.1 peak fps`**（p90 `+56.7%`，peak `+57.1%`），`bench_surf_commit` 达 **`67.0 FPS`（`+21.6%`）**，全量冷重启通过 90 s 看门狗零崩溃验收。

**台前调度 60 fps 攻坚：离屏 `CCS_E` 硬件 Fast Clear、Standin BO 池化与 ANV/XeMTL 深度瘦身（2026-12-03）**：在 `0024`/`0025` 基础上继续合入 [0026-xemtl-stagemgr-60fps-ccs-standin-pool-and-zero-arc.patch](patches/graphics/0026-xemtl-stagemgr-60fps-ccs-standin-pool-and-zero-arc.patch)（`XeMTLDriver` v23b：为 `WindowServer` 2D 离屏目标启用 `CCS_E` 格式列表与 `LOAD_OP_CLEAR` 替代全屏清屏、`initStandinWithDevice:` 对 `≤1 MiB` 只读上传复用 `bpark`/slab 池将 `host imports` 从 `5,719` 压至 `91`（`-98.4%`）并使内核 `execbuf val` 降至 `4.8 µs`、`nvk_image` `VkFramebuffer` 缓存（`83.5%` 命中）、纯 C 静态采样器槽位去重、`addr_buf[2][32]` 紧凑地址表直接 `memcpy`、移除热路径 `LOCK XADD` 与 `_vbufAt/_fbufAt` 及热编码方法 `__unsafe_unretained` 消除冗余 ARC，将 `xe_self` 压降 **`-30.4%`**）与 [0027-mesa-anv-offscreen-fast-clear-and-runtime-state-fastpath.patch](patches/graphics/0027-mesa-anv-offscreen-fast-clear-and-runtime-state-fastpath.patch)（`Mesa ANV` v7：将 `INTEL_DEBUG=nofc` 精确收敛至 `DRM_FORMAT_MODIFIER_EXT || external_handle_types != 0`，在 100% 保护压缩扫描输出与跨进程 `IOSurface` 的前提下为全部私有 `OPTIMAL` 离屏目标解锁硬件 0 成本 `CCS_E` Fast Clear（120×1080p 任意色清屏 `12.11 → 2.48 ms`，**`4.88×` 加速**，`blorp_clear` 采样归零），叠加 `anv_reloc_list_add_bo` 5 行内联快径、`vk_dynamic_graphics_state_copy` 寄存器化位图与分组快跳（`-57.5%`）以及 `cmd_buffer_flush_gfx_runtime_state` 零脏早退，使 `anv_self` 压降 **`-21.3%`**）。台前调度多窗口切换实测由 `46.3 active_fps` 跃升至 **`58.9–59.0 active_fps` / `55.5 avg_fps`**（`p50 = 16.5–16.6 ms`、`p90 = 25.0 ms`、`max = 50.8 ms`、`gt33ms` 仅 `4` 帧、`b200` 达 **`60 p50 / 95 p90 / 105 peak fps`**、`ws_run_ms = 4.73–5.11 ms`），叠加天气动态壁纸场景由 `34.5` 提升至 **`48.4–52.4 active_fps`（`+52%`、满负荷 `avg_fps = 50.3`）**，实拍零花屏、全套离线单测与看门狗全绿通过。

**全场景日常压测稳定性根治：百万单页碎片释放雪崩与 Witness 绕回崩溃修复（2026-12-03）**：在 30 项全场景日常操作摸底中捕获并单变量根治了两处 P0 死机根因——合并 [0028-xegfx-shmem-contiguous-multipage-runs.patch](patches/graphics/0028-xegfx-shmem-contiguous-multipage-runs.patch)（`XeGfx` `xg_vm_shmem_grab_batch()` 新增最高 `64` 页 / `256 KB` 连续多页 shmem 运行块分配、幂次降级与运行时 `sysctl debug.xegfx_shmem_contig`，将稳态活跃 `vm runs` 对象数从 `1,067,631` 压降 **`56.5×`** 至 **`18,901`**、`gp:shmem` 分配耗时由 `11.33` 提速 **`6.4×`** 至 **`1.77 µs/page`**，彻底消除 `WindowServer` 退出 `>120 s` 看门狗 panic 与 `164–228 s` 关机超时 panic，连续两次优雅重启均在 **`30–33 s`** 内零异常完成）与 [0029-xemtl-xres-pool-guard-and-witness-wraparound.patch](patches/graphics/0029-xemtl-xres-pool-guard-and-witness-wraparound.patch)（`XeMTLDriver` v26：全量 6 处 `nvmtl_vk_xres_mark_mem()` 增加 `!pool` 防护防止误标共享 `g_pool` slab、`nvmtl_wit_record()` 显式声明 `g_wit.mem`、`NVMTL_WIT_SLOTS` 由 `4096` 扩至 `65536`，并新增 `nvmtl_wit_is_overtaken()` 识别延迟命令缓冲在 fence 已信号后被后续批次合法整圈覆写的情形，安全回收单池而不误杀 `WindowServer`）。17 项重压终验（含原必现死机的 Maps / Music、12+ 应用同开 Mission Control `114.5 fps`、`Cmd+Tab` `116.2 fps`、窗口拖曳缩放 `115.2 fps` 与 Edge B 站弹幕实播 `116.4 fps`）达成 **17/17 零崩溃、零 `WindowServer` 重启、零 witness 错与零新增 `.panic`/`.ips`**。

<details>
<summary>查看 120 Hz 实机截图</summary>

![ThinkBook 实机上内建显示器选择 120 Hz，旁边为 Tahoe 26.0 系统信息](assets/thinkbook-120hz.png)

<sub>2026-12-01 实机截图。内建面板配置为 `TL145MDXP02`，系统设置显示 120 Hz；`B1` 跨重启亮度记忆已通过 `88%` / `31%` 双闭环验收。</sub>

</details>

<details>
<summary>查看九项硬件与平台边界的实测信息</summary>

| 硬件 | 已验证的表现 |
| :--- | :--- |
| **Arc 140T 核显** | `XeGfx 0.0.44` 与 `XeMTL` 驱动 120 Hz（HBR3 ×4 无压缩）合成；`XeGfxDisplay 0.5-m3d` 实现 `B1` 跨重启亮度记忆；动态 PSR1 + `DMC DC5` 与全量 App Sandbox 硬件加速均已转正。 |
| **S0ix 睡眠与唤醒** | 开机默认常驻 `mode=3` S0ix 挂起，实测 7 小时过夜 `98.90%` `SLP_S0`、`C10: 99%`、5 轮 `DarkWake` 自动复睡、电源键 `2.517 s` 秒醒；`ECWK` + `ThinkBookECWake v1.2.2`（开机/睡醒自动恢复 BE200 `ASPM L1`）与 `0007`/`0008`/`0009`（`xegfx.irqoff_check=0`）兼顾稳态亮屏与低功耗。 |
| **I219-V 有线网卡** | `I219V24-K1Fix v4` 协商千兆链路并归位内建 `en0`（`IOBuiltin=Yes`），睡中协同门控 `GBE` 与 `PSF4`。 |
| **BE200 无线与蓝牙** | `AirportItlwm-25A354-OUI`（`en2`）+ `-s0ixwifipm` 睡后自动重连；蓝牙 `v2.5.3 + BlueToolFixup v2.7.5` 根治 `bluetoothd` 32s 崩溃且零睡眠阻塞。 |
| **Goodix 触控板** | `GXTP5100` 使用原生 GPIO 中断并修正单帧跳点，`I2C0` 启用 PCI D3 PM 消除 LPSS 睡眠阻塞且唤醒正常。 |
| **Realtek 音频** | `ALC257` 通过 `SimpleHDA 1.0.2 + AppleALC 1.9.8`（`layout-id=18`）驱动，输入输出正常且睡中降低约 `0.44 W`。 |
| **ELAN 指纹识别** | `04F3:0C8C`（`XHCI.HS05`，`FW 24`、`79×79`）经 `RidgeKey 1.1.1` 免补丁打通锁屏解锁、14 项系统管理员弹窗与终端 `sudo`（保留 Win11 原有指纹，非 SEP Touch ID）；配套自研 [RidgeKeyHUD](tools/fingerprint/RidgeKeyHUD/) 全局置顶提示窗（零轮询、零睡眠断言）。 |
| **键盘、USB 与身份** | `VoodooPS2Keyboard` + `BrightnessKeys` + `ReYogaSMC`、`CPUFriend 1.3.0`、`UTBMap`（XHCI 11 + TXHC 2）、电池、RGB 摄像头与 `MacBookPro16,2` 机型身份均正常。 |
| **已知平台边界** | 固件无原生 S3 且不支持 S4 写盘休眠；NPU（`VPU0`）、`ISHD` 传感器集线器、红外摄像头与 SST 阵列麦克风无驱动；原生 SEP Touch ID（Apple Pay / 钥匙串自动填充）平台不可模拟。 |

<details>
<summary>展开查看设备 ID 与 120 Hz 调试记录</summary>

本机使用 Arrow Lake-H 平台。Arc 140T 的 PCI ID 为 `8086:7D51`，I219-V 为 `8086:57A1`，BE200 为 `8086:272B`，`I2C0` 为 `8086:7778`，声卡为 `8086:7728` / `10EC:0257`，指纹传感器为 `04F3:0C8C`（`XHCI.HS05`）。

天马面板切换到 120 Hz 时，硬件实际像素时钟与请求值仅差 **1 kHz**。旧驱动要求两者完全相等，因而把硬件已成功应用的模式判为失败。

</details>

</details>

<sub><a href="patches/README.md">补丁栈总览</a> · <a href="evidence/display-120hz.txt">120 Hz 前后日志</a> · <a href="patches/graphics/0001-120hz-clock.patch">时钟补丁</a> · <a href="patches/graphics/0002-xegfxdisplay-b1-persist.patch">B1 亮度记忆补丁</a> · <a href="tools/fingerprint/RidgeKeyHUD/">RidgeKeyHUD 源码</a> · <a href="licenses/">许可证清单</a> · <a href="https://github.com/Fromnowon/ThinkBook-14-G7-IAH-Hackintosh/issues/1">同机型讨论</a></sub>

## 后续验证

- [x] **7 小时整晚睡眠与次日电源键唤醒验收（2026-12-02 已完成）。** 在 `ThinkBookECWake v1.2.2` + `0007`/`0008`/`0009` 生产基线下实测整晚 `98.90%` `SLP_S0`、5 轮 `DarkWake` 自动复睡、次晨 `2.517 s` 电源键一次亮屏且零报错。
- [x] **内置 NVMe ESP 无 U 盘双系统迁移（2026-12-02 已完成）。** 向内置 ESP 仅新增 `\EFI\OC\` 并注册独立 UEFI 启动项 `OpenCore`，原厂 Win11 零改动、救砖 U 盘保留首位，无 U 盘重启验收通过。
- [x] **ELAN `04F3:0C8C` 用户态指纹与全局提示窗验收（2026-12-02 已完成）。** `RidgeKey 1.1.1` 免补丁打通锁屏解锁、14 项系统管理员弹窗与终端 `sudo`（保留 Win11 指纹），并配套发布自研零轮询置顶悬浮窗 [RidgeKeyHUD](tools/fingerprint/RidgeKeyHUD/)。
- [x] **上机实测掉帧与硬件光标补丁（2026-12-01 已完成）。** `XeMTLDriver` 描述符加速与 `C1` 120 Hz 硬件光标（含 S0ix 唤醒重应用）已通过单变量实机 A/B 验收与 60 s `mode=3` 睡眠唤醒回归，并转正合入 [patches/graphics/](patches/graphics/)。
- [ ] **去外设纯电池续航复测与 PMC 压降。** 拔除 USB 外设复测整晚纯电池掉电速率，并排查剩余 `11` 项 PMC 阻塞域（欢迎开发者通过 `CONTRIBUTING.md` 认领并提交 PR）。
- [ ] **单变量验证 BayHub SD 读卡器。** 实机测试 BayHub SD 冷启动读卡（`SSDT-O2SD-8621.dsl` + `CtlnaSDXC`）及对 S0ix 睡眠的影响，通过后按源码 PR 规范合入。

## 上游项目

| 领域 | 项目与贡献 |
| :--- | :--- |
| 图形 | XeGfx 驱动、显示与渲染补丁，以及另一台 ThinkBook 的 framebuffer 和 Metal 实测。[WTLIntelGfx](https://github.com/watchthelight-labs/WTLIntelGfx) · [ArrowWhatever](https://github.com/Mountainatic/ArrowWhatever) · [samwu07 的 ThinkBook 14+](https://github.com/samwu07/xegfx-thinkbook14plus-mtl) |
| 引导与待机 | [OpenCorePkg](https://github.com/acidanthera/OpenCorePkg) · [S0ixStandby](https://github.com/labrouss/S0ixStandby) · [CPUFriend](https://github.com/acidanthera/CPUFriend) |
| 网络 | [IntelMausiEthernet](https://github.com/Mieze/IntelMausiEthernet) · [Eric-AirportItlwm](https://github.com/Ersiter/Eric-AirportItlwm) |
| 输入、指纹与音频 | [VoodooI2C](https://github.com/VoodooI2C/VoodooI2C) · [RidgeKey](https://github.com/labrouss/RidgeKey) · [SimpleHDA](https://github.com/laobamac/SimpleHDA) · [AppleALC](https://github.com/acidanthera/AppleALC) |
