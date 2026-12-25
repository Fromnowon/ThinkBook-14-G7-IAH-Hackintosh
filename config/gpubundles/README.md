# 用户态 `/Library/GPUBundles/` 配置模板与图形栈构建契约

本目录提供 `XeMTLDriver` / `Mesa ANV` / M3 VideoToolbox 硬解配套的脱敏配置示例模板与构建补充说明；仓库不随仓启用任何空开关文件，也不包含预编译二进制。

## 1. `.example` 模板部署与 `root:wheel` 权限要求

将模板复制并按需微调后部署至系统路径，所有文件与 `.dylib` 均须保持 **`root:wheel`** 归属且非组/全局可写：

| 模板文件 | 目标部署路径 | 建议权限 | 说明 |
| :--- | :--- | :--- | :--- |
| [xemtl-allow.txt.example](xemtl-allow.txt.example) | `/Library/GPUBundles/xemtl-allow.txt` | `root:wheel` `0644` | 进程白/黑名单示例；`-Name` 排除、`*` 放行其余进程 |
| [intel_icd.json.example](intel_icd.json.example) | `/Library/GPUBundles/xemtl/intel_icd.json` | `root:wheel` `0644` | Mesa ANV Vulkan ICD 清单（`api_version: 1.4.363`） |

- **`0033` 强权限校验**：`patches/graphics/0033-xemtl-intelxe-videotoolbox-registration.patch` 在注册 VideoToolbox 硬件解码器前会调用 `nvmtl_loadable_root_only("/Library/GPUBundles/xemtl/libintelxeav1dec.dylib")` 严格校验文件归属 `root` 且无非安全写权限，同时校验 `XeGfxResident` 的 `XeGfxGt` 属性满足 `gts >= 2 && wedged == 0`（并自动跳过 `WindowServer`）。若权限不符，`dlopen` 会被直接拒绝。
- **安装示例**：
  ```bash
  sudo install -d -o root -g wheel -m 0755 /Library/GPUBundles/xemtl
  sudo install -o root -g wheel -m 0644 xemtl-allow.txt.example /Library/GPUBundles/xemtl-allow.txt
  sudo install -o root -g wheel -m 0644 intel_icd.json.example /Library/GPUBundles/xemtl/intel_icd.json
  ```
- **`xemtl-allow.txt` 避坑红线**：
  - **严禁排除 `iconservicesagent` / `iconservicesd`**：会直接引发 `IconRendering.TextureIOError Code=6`，导致系统设置侧边栏与 Dock 图标序列化大面积退化为纯色块。
  - **切勿排除 WPS Office for Mac**：其 `QtOpenGLKso` 强依赖非空 Metal 设备，排除后会直接 `SIGSEGV`。

## 2. 按需开关文件（默认不随仓启用）

下列三个标志文件均遵循**“空文件存在即生效、删除即回退”**原则，本仓不预置空文件，请按实机验证进度手动创建：

| 开关文件路径 | 作用与前置条件 | 环境变量 / 临时覆盖 | 回退方式 |
| :--- | :--- | :--- | :--- |
| `/Library/GPUBundles/.xemtl-ccs` | 为 `WindowServer` 启用 `MTL_RC_CCS` 压缩扫描（需配套 `0026`/`0027`/`0036`；**严禁绕开本开关强开压缩扫描**，否则显示引擎无法解码 ANV fast-clear 块会花屏） | 单次试测：`/private/tmp/xemtl-ccs`；紧急热停：`/private/tmp/xemtl-no-ccs`；ANV 全量 `nofc` 逃生：`/private/tmp/anv-force-nofc` | `sudo rm -f /Library/GPUBundles/.xemtl-ccs` 后重载 `WindowServer` |
| `/Library/GPUBundles/.xemtl-desc-spare` | 仅在 `WindowServer` 启动且该文件存在时，由后台线程预建第二描述符池备用池，缓解首次重绘/动画扩容卡顿 | 无（仅文件开关） | `sudo rm -f /Library/GPUBundles/.xemtl-desc-spare` 后重载 `WindowServer` |
| `/Library/GPUBundles/xemtl/enable-sandbox-xgdr` | 启用 `0012`–`0014` App Sandbox `'XGDR'` 虚拟 DRM fd，使动态壁纸及沙盒应用启用 Arc 140T 硬件加速 | `XEMTL_SANDBOX_XGDR=0`（强制关闭）或 `XEMTL_SANDBOX_XGDR=1`（强制开启，优先级高于开关文件） | `sudo rm -f /Library/GPUBundles/xemtl/enable-sandbox-xgdr` 后重启目标沙盒进程 |

其余常用进程级环境变量覆写：
- `XEMTL_NO_VIDEODEC=1`：在当前进程禁用 `0033` IntelXe VideoToolbox 硬件解码器注册。
- `XEMTL_MEM_TIER=full|compact`：覆写 `0037` 分级显存池策略（默认仅 `WindowServer` 为 `full`，其余客户端为 `compact`）。

## 3. 图形栈构建补充契约

完整补丁索引与应用顺序见 [../../patches/README.md](../../patches/README.md)，本地编译时需特别注意以下四项跨树/链接约定：

1. **`0039`（`XeGfx` `shim/src/i915/xg_i915_pm.c` 编译归属）**：`0039-xegfx-s0ix-pm-framework-d3hot-and-persist-mode3.patch` 新增的 `shim/src/i915/xg_i915_pm.c` 依赖 `i915` 内核对象头文件与宏环境，必须按 `i915` obj 编译参数独立编译并链接进 `XeGfx.kext`（勿使用普通 XNU C++ 编目参数）。
2. **`0040`（`drm-kmod` `intel_gt_pm.c` 独立仓库目标）**：`0040-drm-kmod-intel-gt-pm-s2idle-keep-rc6.patch` 面向 FreeBSD `drm-kmod`（锁定 commit `c16de0f9fa`）的 `drivers/gpu/drm/i915/gt/intel_gt_pm.c`，需在该独立上游树内应用后再作为 `XeGfx` 的 `i915` 核心编译，在 `mode=2/3` S0ix 挂起时保活 GT RC6。
3. **`0030`（`xkpi` 跨 `drm-kmod` 覆盖预备）**：`0030-xegfx-media-gt1-huc-gsc-wc-and-slpc-clflush.patch` 的末两段 diff 将 `drm-kmod/drivers/gpu/drm/i915/gt/intel_gt.c` 与 `drm-kmod/drivers/gpu/drm/i915/gt/uc/intel_guc_slpc.c` 覆盖至 `xkpi/src/i915/` 并登记进 `xkpi/exclude.txt`。应用前须确保同根目录下 `drm-kmod/` 源文件就位（或先将两份原始 `.c` 复制到 `xkpi/src/i915/` 再调整路径应用），并在 `XEGFX_FW` 固件目录备齐 `mtl_huc_gsc.bin` 与 `mtl_gsc_1.bin`（搭配 `mtl_guc_70.bin`、`mtl_dmc.bin`），随后接着应用 `0045-xkpi-media-gt-status.patch`。
4. **`Mesa ANV` 消除弱符号 `FLAT_LOOKUP` 与 M3 VideoToolbox 编译**：
   - 在 macOS 链接 `libvulkan_intel.dylib` 时，若保留 `-Wl,-undefined,dynamic_lookup` 链接 Mesa 生成的 4 个 entrypoint 表（`anv_entrypoints.c`、`vk_cmd_enqueue_entrypoints.c`、`vk_common_entrypoints.c`、`wsi_common_entrypoints.c`），会生成上万条 `BIND_SPECIAL_DYLIB_FLAT_LOOKUP`（`lib_ord = -2`）并退化为 `LC_DYLD_INFO_ONLY`，使每次 `dlopen` 阻塞约 `1.23 s`。构建时应将未实现的弱符号表项置为 `NULL`、移除 `-Wl,-undefined,dynamic_lookup` 并严格解析外部符号，使产物启用 `LC_DYLD_CHAINED_FIXUPS` 与 `LC_DYLD_EXPORTS_TRIE`（实测 `dlopen` 降至约 `7 ms`）。
   - M3 VideoToolbox 精简共享库与 `libintelxeav1dec.dylib` 编译见 [../../tools/graphics/build_m3_vt.sh](../../tools/graphics/build_m3_vt.sh)（需先对 `videotoolbox-ref` 应用 `0032`）。

## 4. 卸载与回退

- **单项特性回退**：按第 2 节删除对应开关文件后重载 `WindowServer` 或重启应用；若仅回退 M3 视频硬解，删除 `/Library/GPUBundles/xemtl/libintelxeav1dec.dylib`（或设置 `XEMTL_NO_VIDEODEC=1`）。
- **白名单回退**：将 `/Library/GPUBundles/xemtl-allow.txt` 恢复为单行 `*`（`root:wheel` `0644`）。
- **全量回退**：移除 `/Library/GPUBundles/XeMTLDriver.bundle`、`/Library/GPUBundles/xemtl/`、`/Library/GPUBundles/xemtl-allow.txt` 及上述隐藏开关文件，重启后系统回到无第三方 Metal 插件状态。
