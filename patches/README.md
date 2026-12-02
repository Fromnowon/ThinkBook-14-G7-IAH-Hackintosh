# 补丁栈与上游版本基线

本目录统一维护对上游开源驱动的全部板级源码修改，所有基线 Commit / Tag 均锁定在 [upstream.lock.json](upstream.lock.json) 中，供开发者本地复现构建以及提交增量 `.patch` PR。

## 目录索引与状态边界

| 模块目录 | 锁定上游基线 | 补丁列表与状态 |
| :--- | :--- | :--- |
| [i219-v/](i219-v/) | `IntelMausiEthernet` (`b50f9d21837874d58592b9fcf7d06b68688c89af`) | `0001-i219-v24-k1-phy-s0ix-v4.patch` — **已固化生产**：`8086:57A1` I219-V (24) K1 P1 / PLL `0x1D5` / ULP 修复与 S0ix `GBE`/`PSF4` 睡眠门控 |
| [be200/](be200/) | `Eric-AirportItlwm` (`8abe57119878559506af6cddb4bb5416299ffee0`) | `0001-25A354-scan.patch` · `0002-25A354-infra-protocol.patch` · `0003-25A354-oui-and-assoc-state.patch` + [build_clt.py](be200/build_clt.py) — **已固化生产**：BE200 `25A354` ABI、静态 OUI 与关联失败状态复位 |
| [voodoo-i2c/lpss-pm/](voodoo-i2c/lpss-pm/) | `VoodooI2C` (`2.9.1`) | `0001-controller-lpss-d3-pm.patch` — **已固化生产**：`I2C0` (`8086:7778`) LPSS PCI D3 PM 电源门控与上下文恢复，消除睡眠阻塞 |
| [voodoo-i2c/gpio-intc105e/](voodoo-i2c/gpio-intc105e/) | `VoodooGPIO` (`733dc8`) | `0001-voodoogpio-intel.patch` + `VoodooGPIOMeteorLakeP.*` — **已固化生产**：Intel Arrow/Meteor Lake `INTC105E` GPIO 中断与 3-bit PAD_OWN 适配 |
| [voodoo-i2c/goodix-hid/](voodoo-i2c/goodix-hid/) | `VoodooI2CHID` (`a478fd6`) | `0001-device.patch` · `0002-goodix-wake.patch` + [GoodixReportFix.hpp](voodoo-i2c/goodix-hid/GoodixReportFix.hpp) + [replay.cpp](voodoo-i2c/goodix-hid/replay.cpp) — **已固化生产**：`GXTP5100` 单帧坐标跳点纠正与睡眠门控状态复位 |
| [graphics/](graphics/) | `XeGfx` / `ArrowWhatever` (`555fbb2f`) / `XeMTLDriver` | `0001-120hz-clock.patch`（`1 kHz` 像素时钟容差，**已固化生产**）· `0002-xegfxdisplay-b1-persist.patch`（`B1` 跨重启亮度记忆，**已固化生产**）· `0003-xemtl-fast-desc-snapshot.patch`（`XeMTL` 描述符块拷贝与 8 槽缓存，**已实机验收**）· `0004-xegfx-c1-cursor-legacy-fastpath.patch` + `0005-xegfx-pm-cursor-reapply.patch`（`C1` 硬件光标 `1373 us` 免超时快径与 S0ix 唤醒重应用，**已实机验收**）· `0006-xemtl-window-anim-pipelining.patch`（只读缓冲预提交放行 + `nvmtl_surface_writers` 独立叶子锁 + `USER_INTERACTIVE` + 格式配对缓存，**已实机验收**）· `0007-xegfxaccel-dm-dup-willsleep-guard.patch`（拦截 `DarkWake -> Maintenance Sleep` 重复 `WillSleep` 致 `fModeChangeCount` 失配黑屏，**已实机验收**）· `0008-xegfx-darkwake-d3-ioctl-gate.patch`（`DarkWake` PCI D3 态全量 DRM ioctl/open/close 双层门禁与 `xgGtMin` D3 保护，消除 `MMIO unreliable` / `GuC reset` 超时，**已实机验收**）· `0009-xegfx-irqoff-bootarg-and-pm-diag.patch`（接入 `xegfx.irqoff_check=0` 启动参数消除 20 ms 调试定时唤醒并增加只读 `debug.xegfx_pm_diag` / `debug.xegfx_pcie_diag` 功耗与 PCIe 诊断，**已实机验收**）· `0010-xemtl-daily-perf-rootfix.patch`（`WTLIntelGfx #31` `108×108 mips-7` 只读线性别名/越界零填充替身、`nullmoth #566` 每 commit surface mark 去重、`NvGfx#11` 异步缓存写盘 + `nullmoth 2635d4f178` `.fcwarm.v1` 后台双线程预热、非 `WindowServer` 进程 `512` 初始描述符池、以及默认零逐 Draw 计时/非错日志噪音门控，配合 `-O2` 编译，**已实机验收**）· `0011-xemtl-stagemgr-lockfree-and-arena.patch`（台前调度 `nvmtl_ahead_lock` 独立预提交锁与回调移出类锁、管线/函数直接 ivar 缓存、`1024` 槽安全隔离 `g_fetchLayout` 的 `VkDescriptorSet` 回收池、`128 MiB / 32 MiB` 图像 Arena，**已实机验收**）· `0012-xegfx-sandbox-xgdr-open-close.patch` + `0013-xegfxaccel-sandbox-xgdr-open-close.patch` + `0014-libdrm-sandbox-xgdr-virtual-fd.patch`（App Sandbox 经 `IOServiceOpen('XGDR')` `sel=20/21` 分配独立虚拟 DRM minor，根治 `NeptuneOneWallpaper` 动态壁纸与全量沙盒应用退回 CPU 软渲问题，含独立 `xg_vfd_lock` 与动态开关门控，**已实机验收**） |

## 许可与声明

所有上游代码与补丁继续遵守各原项目许可证，详见 [licenses/](../licenses/) 及 [ArrowWhatever-NOTICE.md](../licenses/ArrowWhatever-NOTICE.md)（含 PolyForm Noncommercial 1.0.0 与 NullMoth Systems 版权声明）。
