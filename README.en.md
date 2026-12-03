<h1 align="center">ThinkBook 14 G7+ IAH</h1>

<p align="center"><sub><strong>macOS Tahoe 26.0</strong> · Core Ultra 9 285H · Arc 140T　|　<a href="README.md">简体中文</a> · <strong>English</strong></sub></p>

<p>
  <picture>
    <source media="(max-width: 520px)" srcset="assets/wake-milestone-mobile.en.svg">
    <img src="assets/wake-milestone.en.svg" width="100%" alt="Latest 2026-12-02: USB-free NVMe dual-boot (factory Win11 untouched), ELAN fingerprint unlock + RidgeKeyHUD verified, 7h overnight S0ix 98.9% waking in 2.5s, plus dynamic PSR1 & CPUFriend power savings.">
  </picture>
</p>

<p align="center">
  <picture>
    <source media="(max-width: 520px)" srcset="assets/compatibility-snake-mobile.svg">
    <img src="assets/compatibility-snake.svg" width="100%" alt="Daily usability matrix: 100-cell register pixel snake — 91% PASS, 7% WARN, 2% TODO.">
  </picture>
</p>

| Daily usability | Feature breakdown |
| --- | --- |
| 🟩 **91% Usable** | **Display & input**: Arc 140T drives the 3072 × 1920 @ 120 Hz panel with `B1` cross-reboot backlight persistence, `C1` 120 Hz hardware cursor (`1373 us` zero-timeout enable), lossless dynamic PSR1 / `DMC DC5` power gating & `XeMTL` descriptor/Stage Manager/App Sandbox acceleration; Goodix `GXTP5100` (GPIO interrupts, anti-jump fix & `I2C0` LPSS D3 PM wake), internal keyboard, brightness keys & battery work.<br>**Fingerprint & HUD**: ELAN `04F3:0C8C` (`XHCI.HS05`) works out of the box via `RidgeKey 1.1.1` (`libfprint elanmoc`, leaving Windows Hello prints intact) across **lock-screen unlock, 14 macOS admin dialogs, and terminal `sudo`**, paired with our zero-polling always-on-top [RidgeKeyHUD](tools/fingerprint/RidgeKeyHUD/) (zero kernel/EFI changes, zero sleep assertions).<br>**Network & audio**: I219-V v4 GbE (`en0`, `IOBuiltin=Yes`), BE200 Wi-Fi 7 (`en2` association & D3hot reconnect) + Bluetooth `v2.5.3`, `ALC257` (`SimpleHDA + AppleALC`), `UTBMap` (XHCI 11 + TXHC 2).<br>**Boot & sleep**: OpenCore 1.0.8 migrated to **internal NVMe ESP (`\EFI\OC\` + dedicated UEFI `OpenCore` boot entry)** for USB-free 3s dual-boot while leaving factory `\EFI\Microsoft\` and `\EFI\Boot\bootx64.efi` completely untouched (rescue USB remains #1 in `BootOrder`); boots with persistent `mode=3` S0ix suspend, achieving 7h overnight `98.9%` `SLP_S0` with `2.5s` power-button wake (`ECWK + ThinkBookECWake v1.2.2` + `0007`/`0008`/`0009`) and significant idle/active power savings (`PSR1+DC5` + `CPUFriend 1.3.0`). |
| 🟥 **7% Known issues** | **Heavy backdrop blur**: Active focus still drives 45-Pass `Liquid Glass` GPU blur (~`60 fps` under sustained overlapping Dock sweeps, while `XeMTL` + `C1` hardware cursor already decoupled 120 Hz pointer motion and lifted focused Dock flips from `48.65` to `60.43 fps`; unfocusing restores `80–90+ fps`).<br>**Standby drain**: Early overnight run with a USB hub averaged `~1.22%/h`; `11` PMC gating blockers remain to be trimmed. |
| 🟨 **2% Unverified** | **Experimental I/O**: BayHub SD cold-boot card read (`SSDT-O2SD-8621.dsl` + `CtlnaSDXC`).<br>**Overnight retest**: Peripheral-free overnight battery/wake retest after wake fixes. |

<p align="center"><sub><a href="#source-tree-and-contributing">Source &amp; PRs</a>　·　<a href="#hardware-records">Hardware records</a>　·　<a href="#next-steps">Next steps</a></sub></p>

## Source Tree and Contributing

This repository is maintained as an auditable **source-and-patch tree for developers only**. Prebuilt end-user EFI bundles and black-box installer archives have been permanently removed.

| Path / Entrypoint | Role | PR Scope |
| :--- | :--- | :--- |
| [acpi/](acpi/) | 11 production `.dsl` sources, [APIC converter](acpi/x2apic_to_lapic.py) & [experimental tables](acpi/experimental/) | Every table enforces `If (_OSI ("Darwin"))` to protect factory Windows 11; targets S0ix constraints, power gating & `GPRW` wake blocking |
| [config/build_config.py](config/build_config.py) | Declarative OpenCore `1.0.8` generator emitting sanitized [config/config.plist](config/config.plist) | Manages `ACPI.Patch`, `DeviceProperties`, all 39 `Kernel.Add` entries & `boot-args`; run after edits to keep `.plist` in sync |
| [kexts/ThinkBookECWake/](kexts/ThinkBookECWake/) | Full C++ source & portable [build.sh](kexts/ThinkBookECWake/build.sh) for `ECWK` (`TBEC0001`, GPE `0x6E`) & BE200 `ASPM L1` restore, plus codeless [ThinkBookI2CArrowLakeH.kext](kexts/ThinkBookI2CArrowLakeH.kext/Contents/Info.plist), [UTBMap.kext](kexts/UTBMap.kext/Contents/Info.plist) & [CPUFriendDataProvider.kext](kexts/CPUFriendDataProvider.kext/Contents/Info.plist) | Tunes pre-sleep `_Q47` draining, wake promotion (`PowerButton` / `LidOpen` / `Keyboard`), BE200 `ASPM L1` auto-restore & board device/power vectors |
| [patches/](patches/) | Pinned upstream patch stacks (see [upstream.lock.json](patches/upstream.lock.json)) | Covers `i219-v`, `be200`, `voodoo-i2c` (LPSS D3 PM / `INTC105E` / `GXTP5100`) and `graphics/` (incl. graduated `XeMTL` / `C1` cursor / Sandbox `XGDR` / dynamic PSR1+DC5 patches) |
| [tools/s0ix/](tools/s0ix/) | Read-only S0ix, PMC blocker, wake & battery drain scripts + [redact.sh](tools/s0ix/redact.sh) | Collects verifiable before/after A/B metrics when submitting sleep-drain or wake-fix PRs |
| [tools/fingerprint/RidgeKeyHUD/](tools/fingerprint/RidgeKeyHUD/) | Native Cocoa (Objective-C) always-on-top fingerprint prompt HUD for `RidgeKey` | `kqueue` event-driven (`0%` idle CPU, zero sleep assertions), floats above full-screen Spaces without stealing keyboard focus |
| [scripts/verify_repo.py](scripts/verify_repo.py) | Cross-platform repository gate (mirrors [GitHub Actions CI](.github/workflows/ci.yml)) | Validates deterministic config generation, Darwin isolation, dual-boot quirks, lockfiles, local links & privacy |

> Read [**CONTRIBUTING.md**](CONTRIBUTING.md) before opening a PR (priority engineering tracks: **trimming the 11 remaining PMC S0ix blockers**, **further 45-Pass `Liquid Glass` compositing optimizations**, **BayHub SD cold-boot card reads**).

## Hardware records

Tested baseline: `21TK`, BIOS `R6CN24WW`, Tahoe `25A354`, Tianma `TMA2061` internal eDP panel, `MacBookPro16,2` platform identity. The production OpenCore `1.0.8` layout is a zero-orphan `110`-file / `32.64 MiB` tree (`12` Darwin-isolated ACPI tables, `31` enabled out of `39` `Kernel.Add` entries) deployed to the **internal NVMe ESP** in a strictly non-destructive layout: only `\EFI\OC\` (`109` files / `32.62 MiB`, `219 MiB` free) is added alongside a dedicated UEFI firmware entry (`OpenCore -> \EFI\OC\OpenCore.efi`), leaving factory `\EFI\Microsoft\`, `\EFI\Boot\bootx64.efi`, and `Windows Boot Manager` completely untouched. `BootOrder` is kept as **`EFI USB Device` → `OpenCore` → `Windows Boot Manager`** (USB-free 3s default boot to Tahoe, `F12` direct native Windows 11 bypass, and automatic first-priority rescue boot whenever the untouched baseline USB drive is reinserted).

### Sleep and standby

| Test conditions | Measurement |
| :--- | :--- |
| **7h overnight on AC**<br><sub>2026-12-02 production baseline</sub> | `01:33 → 08:34` (`7 h 01 min`) achieved **`6 h 56 min 35 s` (`98.90%`) net hardware `SLP_S0`** residency and `C10: 99%`; **5 silent `DarkWake -> Maintenance Sleep`** cycles re-slept cleanly without waking the display, and a single power-button press restored the desktop in **`2.517 s`** with zero panics / zero `MMIO unreliable` and automatic BE200 `ASPM L1` reapply. |
| **Short sleep power on AC**<br><sub>Full charge, peripherals attached</sub> | With Bluetooth and `ALC257` audio enabled, external USB-C meter power dropped to **1.60–1.61 W**; CPU package C10 residency ~**99%**, platform SLP_S0 residency **91.47%–92.74%**. |
| **Overnight battery reference**<br><sub>Early run w/ USB hub, flash drive, USB NIC & receiver</sub> | With default persistent `mode=3`, **7.35 h drained 92% → 83%** (~**1.22%/h**; `7.93 h` total incl. wake screen-on averaged **1.56 W**); all 5 DarkWakes returned to S0ix without a panic (peripheral-free battery retest pending). |
| **Desktop idle (lit screen)**<br><sub>31% brightness, `120 Hz` zero-degradation</sub> | Adding [0018](patches/graphics/0018-xegfx-dyn-psr1-and-arl-dc5-diag.patch) + [0019](patches/graphics/0019-xkpi-dyn-psr1-ondemand-vblank.patch) dynamic PSR1 / on-demand vblank / Arrow Lake `DMC DC5` (`xegfx.dyn_psr=1`) on top of `ThinkBookECWake v1.2.2` + [0009](patches/graphics/0009-xegfx-irqoff-bootarg-and-pm-diag.patch) lowered full-setup wall meter idle (`120 Hz` + USB 3.1 Hub + `1000 Hz` wireless receiver) from `12.533 W` to **`9.874–10.075 W` (-21.2%)**, with live `dc5` increments and `WindowServer` down to `0.73 ms/s` (`2.39 wakeups/s`). |
| **Daily active workload**<br><sub>4-process bursts + 120 Hz UI</sub> | Pairing `CPUFriend 1.3.0` + QoS-tiered [CPUFriendDataProvider.kext](kexts/CPUFriendDataProvider.kext/Contents/Info.plist) (foreground `REALTIME_SHORT=0x00` / `USER_INTERACTIVE=0x20` / `USER_INITIATED=0x30`, `EPP=0x30`, `perf-bias=5` unlocking AC animation pacing; background kept at `UTILITY=0xB0` / `BACKGROUND=0xC8` and battery `lpm_ratio=28` / `2.8 GHz`): battery Low Power Mode holds **`11.41 W`** (`12.68 W` wall meter, `+18.7%` faster than stock 2.4 GHz LPM) while restoring snappy AC interactive responsiveness. |

With `SSDT-ECWAKE-ThinkBook.aml` (`ECWK`) + `ThinkBookECWake v1.2.2` (pre-sleep `_Q47` draining, `25 ms` wake EC wait + bounded `GPE 0x6E` polling matching both `0x33`/`0x34` power-button queries & read-only ECMM recheck, plus `+45 s` boot / `+10 s` post-wake BE200 `ASPM L1` restoration) alongside [0007-xegfxaccel-dm-dup-willsleep-guard.patch](patches/graphics/0007-xegfxaccel-dm-dup-willsleep-guard.patch) (blocking duplicate `WillSleep` across `DarkWake -> Maintenance Sleep` that previously left the display backlit-black) and [0008-xegfx-darkwake-d3-ioctl-gate.patch](patches/graphics/0008-xegfx-darkwake-d3-ioctl-gate.patch) (two-tier sleep gate for all DRM ioctls/`open`/`close` and `xgGtMin` while GPU is in PCI D3 during `DarkWake`, eliminating `MMIO unreliable` and `GuC reset` timeouts), the full 7-hour overnight test logged `dup_skip=5`, an unchanged `WindowServer` PID, persistent `debug.xegfx_sleep_mode=3`, **zero** `MMIO unreliable` / `GuC reset` / `Display Pipe` errors, and zero new `.panic` / `.ips` crashes.

### Desktop frame pacing

System Settings stayed in front with fixed window coordinates and an identical corner animation. Toggling only whether the underlying test window updated continuously produced these whole-display presentation rates.

| Static background window | Continuously updating background window |
| :---: | :---: |
| **99.4–106.5 frames/s** | **47.5–50.6 frames/s** |

**Root cause isolated & fixes graduated**: Focusing an overlapping window triggers Tahoe `Liquid Glass` live backdrop capture and multi-pass blur (`4–6 Pass / 11–13 Draw` unfocused vs. `43–45 Pass / 147–149 Draw` focused). Applying [0003-xemtl-fast-desc-snapshot.patch](patches/graphics/0003-xemtl-fast-desc-snapshot.patch) (bulk descriptor copies + 8-slot cache, cutting 2 s `desc writes` by `77%–81%`), [0004-xegfx-c1-cursor-legacy-fastpath.patch](patches/graphics/0004-xegfx-c1-cursor-legacy-fastpath.patch) + [0005-xegfx-pm-cursor-reapply.patch](patches/graphics/0005-xegfx-pm-cursor-reapply.patch) (`C1` hardware cursor enabled in `1373 us` with zero timeouts and S0ix `mode=3` resume reapply), and [0006-xemtl-window-anim-pipelining.patch](patches/graphics/0006-xemtl-window-anim-pipelining.patch) (detecting read-only `newBufferWithBytesNoCopy:` buffers to unblock `G-SUB` submit-ahead, isolating `nvmtl_surface_writers` under a dedicated leaf lock to eliminate `objc_sync_enter` stalls, elevating `nvmtl.execution` to `QOS_CLASS_USER_INTERACTIVE`, and memoizing format-pair probes) lifted focused Dock sweeps from `48.65` to **`60.43 frames/s`** and raised `1324×839` Dock `scale`/`genie` minimize/restore animations from `37.68–39.38` (Safari) / `18.96–23.80` (Finder) to **`47.21–66.66`** / **`28.38–39.75 frames/s`** (**+25%–+110%**); 60 s S0ix `mode=3` sleep/wake regression passed with `C10: 99%`, zero timeouts, and instant desktop restore.

**Daily workload, Stage Manager & App-Sandboxed dynamic wallpaper acceleration (2026-12-02)**: Graduated [0010-xemtl-daily-perf-rootfix.patch](patches/graphics/0010-xemtl-daily-perf-rootfix.patch) (`108×108 mips-7` read-only linear aliasing, per-commit `surface_dirty` dedup, `.fcwarm.v1` async background prewarming & cache I/O), [0011-xemtl-stagemgr-lockfree-and-arena.patch](patches/graphics/0011-xemtl-stagemgr-lockfree-and-arena.patch) (Stage Manager lock-free `nvmtl_ahead_lock`, direct pipeline/function ivar caching, `g_fetchLayout`-isolated 1024-entry `VkDescriptorSet` recycle pool, and `128 MiB / 32 MiB` image arena — reducing `ws_main_thread` `objc_sync_enter` `169 → 0`, `cw census wait max` `132.42 → 6.36 ms`, and lifting 2 s composites `223 → 355`), [0015-xemtl-stagemgr-deadlock-and-cmdbuf-reuse.patch](patches/graphics/0015-xemtl-stagemgr-deadlock-and-cmdbuf-reuse.patch) (eliminating the `100 ms` `IOSurfaceLock` self-deadlock on Stage Manager captures, adding `__builtin_ctzll` sparse descriptor lookups + a 32-entry `bindtable` recycle pool, and reusing warm `(VkCommandPool, VkCommandBuffer)` pairs via `vkResetCommandBuffer(cb, 0)` — dropping `surface_gpu_timeouts` to `0`, cutting `anv_batch_bo_create` from `16.4%` to `5.1%`, trimming active frame gap `p95` `68.7 → 41.1 ms` / `max` `169.2 → 106.6 ms`, and lifting active `eq_fps` `29.6 → 35.1`), and [0012](patches/graphics/0012-xegfx-sandbox-xgdr-open-close.patch) / [0013](patches/graphics/0013-xegfxaccel-sandbox-xgdr-open-close.patch) / [0014](patches/graphics/0014-libdrm-sandbox-xgdr-virtual-fd.patch) / [0016](patches/graphics/0016-xemtl-sandbox-xdg-runtime-dir.patch) / [0017](patches/graphics/0017-xemtl-sandbox-shader-cache.patch) (App-Sandboxed virtual DRM minors over `IOServiceOpen('XGDR')` `sel=20/21` with dedicated `xg_vfd_lock`, paired with `XeMTLDriver` auto-redirecting `XDG_RUNTIME_DIR` and the `aircache`/`spvcache`/`MESA_SHADER_CACHE_DIR` shader disk caches to Seatbelt-whitelisted `e5bundlecache` / `TemporaryItems` whenever `/tmp` or `$HOME` writes are denied — unlocking Intel Arc 140T hardware acceleration in `NeptuneOneWallpaper` and **default-sandboxed Microsoft Edge / Chrome / Electron**: cutting dynamic wallpaper switching from ~30 s stalls to **`0.29–0.62 s`** and steady CPU from `56%–84%` to **`0.0%`**, lifting default-sandboxed Edge backdrop-blur page scrolling from `13.9 fps` (`p95 = 174.8 ms`, `19` frames `>100 ms`) to **`78.0 fps` (`p50 = 9.2 ms`, `p95 = 24.8 ms`, `max = 25.9 ms`, zero drops `>33 ms`)**, and cutting Edge cold-launch settle time from `4.5–5.0 s` (`402%` CPU shader recompilation) to **`2.34 s` (`0.95 s` to window, `133%` peak GPU CPU)** with cross-reboot persistence, passing full cold reboot + `m4a2-bootguard` + `cycle=1` S0ix sleep/wake regression with zero crashes or fd leaks).

**Metal→Vulkan translation architecture upgrade & kernel cross-process implicit fences (2026-12-03)**: Graduated [0020](patches/graphics/0020-xegfx-mem-vmpool-and-surfsync-sysctl.patch) / [0021](patches/graphics/0021-xkpi-iosurface-implicit-gpu-fence.patch) / [0022](patches/graphics/0022-xegfxaccel-client-iosurface-ticket.patch) / [0023](patches/graphics/0023-xemtl-shared-cache-hc-lru-xgdr-and-async-surf-flush.patch) (kernel batch-ordered `i915_sw_fence` implicit cross-process `IOSurface` sync, shared read-only shader cache, 512-entry `g_hc` LRU, and sandboxed `XGDR` FIFO detection — eliminating the 14 GB Edge leak & flicker and dropping `[cb commit]` CPU latency to `137.9–205.8 µs`) alongside [0024](patches/graphics/0024-xemtl-resset-hash-dyn-ssbo-and-fast-cache.patch) + [0025](patches/graphics/0025-mesa-anv-dyn-ssbo-push-and-bulk-desc-copy.patch) + QoS-tiered [CPUFriendDataProvider.kext](kexts/CPUFriendDataProvider.kext/Contents/Info.plist) (`XeMTLDriver` v11 + `Mesa ANV` v3.1: inline 128-slot C pointer hash `XeMTLResSet`, fixed-address `nvmtl_sw_tab[512]` & lock-free `nvmtl_surface_barrier`, `pthread_mutex_trylock` eliminating `nvmtl_ahead_lock` thundering herd, O(1) cached `nvk_buffer` device addresses, zero-alloc `XeMTLSurfKey` probe, `STORAGE_BUFFER_DYNAMIC` for buffer slots `0..3`, and the `nvmtl_spirv_bmask` `set>=2` fix eliminating the 192-slot full-copy fallback on 232 Core Animation uber shaders — paired with `Mesa ANV` `0033` dynamic-offset push support, same-layout bulk `memcpy` descriptor copies, zero-syscall parent slab mapping reuse in `anv_device_map_bo/unmap_bo`, and `64 KB` initial command-buffer batch BOs): `WindowServer` descriptor set reuse jumped from `4.9%` to **`93.4%–93.5%` (`19×`)**, 5s descriptor writes fell from `1,209,213` to **`55,447` (`-95.4%`)**, `anv_UpdateDescriptorSets` `_platform_memmove` dropped `123 → 1` (`-99.2%`), `anv_device_map_bo/unmap_bo` dropped `176 → 0` (`-100%`), and `GPU_Act` rose from `34.4%–35.3%` to **`48.0%–57.6%`**; automated `mission_control` sweeps improved from `35.9 avg / 33.7 p50 / 53.6 p90 / 55.0 peak fps` to **`61.4 avg / 58.2 p50 / 95.6 p90 / 120.8 peak fps`**, `stage_switch` climbed from `27.3 avg / 33.7 p90 / 33.8 peak` to **`36.9–37.5 avg / 33.6–40.1 p50 / 49.4–52.8 p90 / 53.0–53.1 peak fps`** (`p90 +56.7%`, `peak +57.1%`), and `bench_surf_commit` reached **`67.0 FPS` (`+21.6%`)**, all verified across cold reboots with green 90 s watchdog logs.

**Stage Manager 60 fps push: offscreen `CCS_E` hardware Fast Clear, Standin BO pooling & ANV/XeMTL hot-path trimming (2026-12-03)**: Built on top of `0024`/`0025` with [0026-xemtl-stagemgr-60fps-ccs-standin-pool-and-zero-arc.patch](patches/graphics/0026-xemtl-stagemgr-60fps-ccs-standin-pool-and-zero-arc.patch) (`XeMTLDriver` v23b: `VkImageFormatListCreateInfo` enabling `CCS_E` + `LOAD_OP_CLEAR` on `WindowServer` 2D offscreen targets, `bpark`/slab BO pooling in `initStandinWithDevice:` for `≤1 MiB` read-only uploads cutting `host imports` `5,719 → 91` (`-98.4%`) and kernel `execbuf val` to `4.8 µs`, per-image `VkFramebuffer` cache (`83.5%` hit rate), pure-C static sampler slot dedup, compact `addr_buf[2][32]` direct `memcpy`, removal of hot-path `LOCK XADD` atomics, and `__unsafe_unretained` annotations across `_vbufAt/_fbufAt` and hot encoder methods cutting `xe_self` **`-30.4%`**) and [0027-mesa-anv-offscreen-fast-clear-and-runtime-state-fastpath.patch](patches/graphics/0027-mesa-anv-offscreen-fast-clear-and-runtime-state-fastpath.patch) (`Mesa ANV` v7: scoping `INTEL_DEBUG=nofc` strictly to `DRM_FORMAT_MODIFIER_EXT || external_handle_types != 0` so compressed scanout and cross-process `IOSurface` buffers remain 100% protected while unlocking zero-cost hardware `CCS_E` fast clears on all private `OPTIMAL` offscreen render targets — speeding up 120×1080p arbitrary-color clears `12.11 → 2.48 ms` (**`4.88×`**) and eliminating `blorp_clear` samples — combined with an inline fast path for `anv_reloc_list_add_bo`, register-cached & range-skipped `vk_dynamic_graphics_state_copy` (`-57.5%`), and clean early-exit in `cmd_buffer_flush_gfx_runtime_state` cutting `anv_self` **`-21.3%`**). Multi-window Stage Manager switching climbed from `46.3` to **`58.9–59.0 active_fps` / `55.5 avg_fps`** (`p50 = 16.5–16.6 ms`, `p90 = 25.0 ms`, `max = 50.8 ms`, only `4` frames `>33 ms`, `b200` **`60 p50 / 95 p90 / 105 peak fps`**, `ws_run_ms = 4.73–5.11 ms`), while the live Weather backdrop scenario jumped from `34.5` to **`48.4–52.4 active_fps` (`+52%`, `50.3 avg_fps`)**, passing on-device visual zero-glitch checks, all offline pixel/concurrency tests, and green bootguard verification.

<details>
<summary>View 120 Hz on-device screenshot</summary>

![ThinkBook internal display running at 120 Hz alongside Tahoe 26.0 System Information](assets/thinkbook-120hz.png)

<sub>Captured 2026-12-01. Internal panel profile `TL145MDXP02` at 120 Hz; `B1` cross-reboot backlight persistence passed both `88%` and `31%` verification cycles.</sub>

</details>

<details>
<summary>View nine hardware components and platform boundaries</summary>

| Hardware | Verified behavior |
| :--- | :--- |
| **Arc 140T graphics** | `XeGfx 0.0.44` and `XeMTL` drive 120 Hz (uncompressed HBR3 ×4); `XeGfxDisplay 0.5-m3d` provides `B1` backlight persistence; dynamic PSR1 + `DMC DC5` and App Sandbox GPU acceleration are graduated. |
| **S0ix sleep & wake** | Persistent `mode=3` S0ix suspend at boot (`7 h` overnight: `98.90%` `SLP_S0`, `C10: 99%`, 5 `DarkWake` auto-resleeps, `2.517 s` button wake); `ECWK` + `ThinkBookECWake v1.2.2` (BE200 `ASPM L1` restore) and `0007`/`0008`/`0009` (`xegfx.irqoff_check=0`). |
| **I219-V Ethernet** | `I219V24-K1Fix v4` negotiates 1GbE on built-in `en0` (`IOBuiltin=Yes`) and gates `GBE` + `PSF4` during sleep. |
| **BE200 Wi-Fi & Bluetooth** | `AirportItlwm-25A354-OUI` (`en2`) + `-s0ixwifipm` reconnects after wake; Bluetooth `v2.5.3 + BlueToolFixup v2.7.5` stops `bluetoothd` 32s crash loops with zero sleep blockers. |
| **Goodix trackpad** | `GXTP5100` uses native GPIO interrupts with single-frame jump correction; `I2C0` enables PCI D3 PM to clear LPSS gating and wake cleanly. |
| **Realtek audio** | `ALC257` runs via `SimpleHDA 1.0.2 + AppleALC 1.9.8` (`layout-id=18`), working I/O and saving ~`0.44 W` in S0ix sleep. |
| **ELAN fingerprint** | `04F3:0C8C` (`XHCI.HS05`, `FW 24`, `79×79`) verified via `RidgeKey 1.1.1` across lock-screen unlock, 14 system admin dialogs, and `sudo` without touching Windows Hello prints; paired with [RidgeKeyHUD](tools/fingerprint/RidgeKeyHUD/) (zero-polling, zero sleep assertions). |
| **Input, USB & identity** | `VoodooPS2Keyboard` + `BrightnessKeys` + `ReYogaSMC`, `CPUFriend 1.3.0`, `UTBMap` (XHCI 11 + TXHC 2), battery, RGB camera and `MacBookPro16,2` identity all operate normally. |
| **Platform boundaries** | Firmware lacks native S3 and S4 hibernation; NPU (`VPU0`), `ISHD` sensor hub, IR camera and Intel SST DMIC array remain unsupported; native Apple SEP Touch ID (Apple Pay / Safari autofill) cannot be emulated. |

<details>
<summary>Expand device IDs and 120 Hz pixel-clock notes</summary>

Arrow Lake-H PCI IDs: Arc 140T `8086:7D51`, I219-V `8086:57A1`, BE200 `8086:272B`, `I2C0` `8086:7778`, Audio `8086:7728` / `10EC:0257`, ELAN Fingerprint `04F3:0C8C` (`XHCI.HS05`).

When the Tianma panel switched to 120 Hz, the actual hardware pixel clock differed from the requested value by just **1 kHz**. The unpatched check demanded exact equality and falsely rejected a successfully applied mode.

</details>

</details>

<sub><a href="patches/README.md">Patch stacks</a> · <a href="evidence/display-120hz.txt">120 Hz modeset log</a> · <a href="patches/graphics/0001-120hz-clock.patch">Clock patch</a> · <a href="patches/graphics/0002-xegfxdisplay-b1-persist.patch">B1 backlight patch</a> · <a href="tools/fingerprint/RidgeKeyHUD/">RidgeKeyHUD source</a> · <a href="licenses/">Licenses</a> · <a href="https://github.com/Fromnowon/ThinkBook-14-G7-IAH-Hackintosh/issues/1">Hardware discussion</a></sub>

## Next steps

- [x] **7-hour overnight S0ix & next-morning wake validation (done 2026-12-02).** Validated `98.90%` net `SLP_S0` residency, 5 silent `DarkWake -> Maintenance Sleep` cycles, `2.517 s` power-button resume, and zero MMIO/GuC/crash errors on `ThinkBookECWake v1.2.2` + `0007`/`0008`/`0009`.
- [x] **USB-free internal NVMe ESP migration (done 2026-12-02).** Deployed `\EFI\OC\` + dedicated UEFI `OpenCore` boot entry on internal ESP with zero changes to factory Windows 11 and rescue USB retained as priority #1; verified USB-free reboot into Tahoe.
- [x] **ELAN `04F3:0C8C` fingerprint unlock & always-on-top HUD (done 2026-12-02).** Verified `RidgeKey 1.1.1` across lock-screen unlock, 14 admin dialogs, and `sudo` (preserving Windows Hello prints) alongside our zero-polling [RidgeKeyHUD](tools/fingerprint/RidgeKeyHUD/).
- [x] **On-device test of frame-pacing & HW cursor patches (done 2026-12-01).** Validated `XeMTLDriver` descriptor acceleration and the `C1` 120 Hz hardware cursor (with S0ix wake reapply) via single-variable A/B testing and a 60 s `mode=3` sleep/wake regression; graduated to [patches/graphics/](patches/graphics/).
- [ ] **Peripheral-free battery drain retest & PMC trimming.** Repeat overnight battery-only drain measurement with USB peripherals detached and trim the remaining `11` PMC blockers (PRs welcome per [CONTRIBUTING.md](CONTRIBUTING.md)).
- [ ] **Validate BayHub SD card reader.** Test BayHub SD cold-boot reads (`SSDT-O2SD-8621.dsl` + `CtlnaSDXC`) and S0ix impact individually via clean patch PRs.

## Upstream projects

| Area | Projects and contributions |
| :--- | :--- |
| Graphics | XeGfx driver, display and rendering patches, and framebuffer/Metal bring-up from another ThinkBook. [WTLIntelGfx](https://github.com/watchthelight-labs/WTLIntelGfx) · [ArrowWhatever](https://github.com/Mountainatic/ArrowWhatever) · [samwu07's ThinkBook 14+](https://github.com/samwu07/xegfx-thinkbook14plus-mtl) |
| Boot and sleep | [OpenCorePkg](https://github.com/acidanthera/OpenCorePkg) · [S0ixStandby](https://github.com/labrouss/S0ixStandby) · [CPUFriend](https://github.com/acidanthera/CPUFriend) |
| Networking | [IntelMausiEthernet](https://github.com/Mieze/IntelMausiEthernet) · [Eric-AirportItlwm](https://github.com/Ersiter/Eric-AirportItlwm) |
| Input, fingerprint & audio | [VoodooI2C](https://github.com/VoodooI2C/VoodooI2C) · [RidgeKey](https://github.com/labrouss/RidgeKey) · [SimpleHDA](https://github.com/laobamac/SimpleHDA) · [AppleALC](https://github.com/acidanthera/AppleALC) |
