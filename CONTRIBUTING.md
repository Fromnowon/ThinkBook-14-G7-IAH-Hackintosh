# 开发者协作与 PR 提交指南

本项目采用**纯源码与补丁真源（Source-of-Truth）**模式维护，**不再提供面向终端用户的免编译 EFI 压缩包**。所有代码、ACPI 表、OpenCore 配置逻辑与实机调优成果均通过 Git 提交与 GitHub Pull Request 协同演进。

## 仓库目录结构

| 目录 / 文件 | 用途 | 可提 PR 修改内容 |
| :--- | :--- | :--- |
| [acpi/](acpi/) | 11 张生产启用 `.dsl`（与实验表）及 `x2apic_to_lapic.py` | 修复 S0ix 电源约束、补充设备 `_DSM`/`_STA` 或修正 `GPRW` 唤醒屏蔽 |
| [config/build_config.py](config/build_config.py) | 声明式 OpenCore `1.0.8` 配置生成器（直接输出 `config/config.plist`） | 调整 `boot-args`、Quirks、`ACPI.Patch`、`DeviceProperties` 或 Kext 加载顺序 |
| [kexts/ThinkBookECWake/](kexts/ThinkBookECWake/) | `TBEC0001` GPE `0x6E` EC 唤醒协同驱动完整 C++ 源码与 `build.sh` | 优化睡前 `_Q47` 排空、唤醒源判别及暗屏/亮屏控制 |
| [kexts/ArlDmic/](kexts/ArlDmic/) | Intel ACE 1.5 内建 PDM 阵列麦克风全双工驱动栈源码（`ArlDmic.kext` / `arldmicd` / `ArlDmic.driver`） | 优化 SOF IPC4 流水线、音频滤波与电源管理 |
| [kexts/](kexts/) | 机型专属 Codeless Kext（`ThinkBookI2CArrowLakeH.kext`、`UTBMap.kext`） | 修正 I2C/USB 端口属性映射 |
| [patches/](patches/) | 锁定在 [upstream.lock.json](patches/upstream.lock.json) 的分类驱动补丁栈 | `i219-v` / `be200` / `voodoo-i2c` / `graphics` 补丁增量修复与候选补丁转正 |
| [tools/s0ix/](tools/s0ix/) | 只读 S0ix / PMC 阻塞域 / 唤醒 / 纯电池掉电测量脚本 | 完善日志分析、阻塞 IP 解码与隐私脱敏逻辑 |
| [tools/fingerprint/RidgeKeyHUD/](tools/fingerprint/RidgeKeyHUD/) | 原生 Cocoa 全局置顶指纹提示悬浮窗（配套 RidgeKey） | 优化非抢焦点提示交互、锁屏/管理员授权状态机与视觉主题 |
| [scripts/verify_repo.py](scripts/verify_repo.py) | 本地与 CI 自动运行的统一结构/红线/链接/脱敏门禁脚本 | — |

---

## README 内容约束

README 是项目首页，不是技术文档、测试台账或提交日志。首页只保留以下内容：

1. **项目定位**：这是什么机器、什么系统、解决什么问题。
2. **关键状态**：当前可用能力、已知限制与待验证项，使用简短表格。
3. **源码入口**：仓库目录、补丁栈、协作文档与讨论入口。
4. **下一步**：当前最重要的 3 项工作。
5. **上游**：项目依赖或借鉴的主要上游项目。

以下内容不得写入 README：

- 逐补丁实现细节、参数名、设备 ID 清单与内核调用链
- 测试过程、A/B 指标、性能基线、日志摘录与排障流水账
- 临时实验记录、未定版结论与提交级 changelog

详细内容按用途归档：硬件与实测记录放 [docs/status.md](docs/status.md)，补丁与验证说明放 [patches/README.md](patches/README.md)，协作流程放本文件。新增首页内容前先判断：**它是在帮助读者 30 秒判断项目价值，还是只记录我们做过什么？** 后者放入 `docs/`。

---

## 三类常见 PR 的标准提交流程

### 1. S0ix 睡眠耗电 / PMC 阻塞域修复 PR（最常见）

例如：你定位并压降了当前剩余的 11 项 PMC 阻塞 IP 之一（或修复某一设备未进入 D3）。

1. **ACPI 或配置侧修改**：
   - 编辑 `acpi/*.dsl`（必须包在 `If (_OSI ("Darwin"))` 内，**禁止影响 Windows 11**）。
   - 若涉及新增 SSDT、`DSDT` 二进制补丁或 `boot-args`，必须修改 [config/build_config.py](config/build_config.py) 并运行下方命令同步生成 `config/config.plist`（切勿只手改 `.plist`）：
     ```bash
     python3 config/build_config.py
     ```
2. **Kext / 补丁侧修改**：
   - 若修改 `ThinkBookECWake`，请使用本地 `MacKernelSDK` 验证 `-Werror` 零警告编译：
     ```bash
     MAC_KERNEL_SDK=/path/to/MacKernelSDK bash kexts/ThinkBookECWake/build.sh
     ```
   - 若修改上游驱动（如 `IntelMausiEthernet`、`Eric-AirportItlwm`、`VoodooI2C`、`XeGfx`），必须基于 [patches/upstream.lock.json](patches/upstream.lock.json) 中锁定的上游 Commit 生成干净的 `.patch` 文件并放入对应 `patches/<component>/` 子目录，同时更新 `upstream.lock.json`。
3. **在 PR 描述中附上 A/B 实测对比**：
   - 使用 [tools/s0ix/s0ix-status.sh](tools/s0ix/s0ix-status.sh) 与纯电池测试脚本 [tools/s0ix/sleep-power-test.sh](tools/s0ix/sleep-power-test.sh) 采集修改前后数据：
     - `SLP_S0` 驻留率（%）、CPU `Package C10` 占比（%）
     - `Last SLP_S0 blockers at halt` 变化对照（指明消除了哪些阻塞域）
     - 纯电池挂起平均功耗（`W`）及电池百分比/小时掉电率
     - 唤醒源、唤醒耗时与是否稳定保持 `mode=3`

### 2. 核显与帧率优化 PR（`XeGfx` / `XeMTLDriver` / `XeGfxDisplay`）

1. 将经过单测的新补丁放入 `patches/graphics/candidates/` 或转正合入 `patches/graphics/`，并同步更新 [patches/upstream.lock.json](patches/upstream.lock.json)。
2. 附上固定测试场景下的 A/B 数据（前后台获焦 `WindowServer` 单次提交 `Pass / Draw` 数量、整屏 `flips/s`，以及日志无新增 PANIC/VRAM 泄漏说明）。

### 3. 提交前本地必过门禁

所有 PR 在推送前必须在本地通过跨平台门禁脚本；若当前在 macOS 下开发，推荐同时本地跑 `iasl` 与 `ocvalidate`：

```bash
python3 scripts/verify_repo.py
```

PR 提交后，GitHub Actions ([.github/workflows/ci.yml](.github/workflows/ci.yml)) 会自动执行 `verify_repo.py`、`iasl -ve` 全量 ACPI 编译、`ocvalidate` 官方配置校验、`ThinkBookECWake.kext` 零警告编译与上游补丁 `git apply --check`。

### 补丁真源与状态门禁补充

- [patches/upstream.lock.json](patches/upstream.lock.json) 为各组件上游 Commit/Tag 与补丁清单的权威顺序真源，组件内存在依赖顺序时须与 [patches/README.md](patches/README.md) 应用顺序表保持一致。
- 所有新增或修改的 `.patch` 须保持纯 LF，提交前须通过 `git apply --numstat` 语法/hunk 计数检查及基于干净上游源码树的顺序 `git apply --check`。
- 尚未完成实机与看门狗验收的补丁仅可置于候选目录并标为候选态（`candidate`），禁止标为生产或“已实机验收”。

---

## 不可妥协的合入红线

1. **原厂 Windows 11 零破坏**：所有新增/修改 `.dsl` 必须严格通过 `_OSI ("Darwin")` 隔离；`CustomSMBIOSGuid = true`、`UpdateSMBIOSMode = Custom`、`LauncherOption = Disabled` 不得回退。
2. **真源一致性**：严禁手动直接编辑 `config/config.plist` 而不同步 `config/build_config.py`。
3. **隐私绝对脱敏**：`config/config.plist` 及任何日志、截图中严禁提交个人真实 SMBIOS 三码（必须保持占位符 `W00000000001`）、真实 MAC 地址或个人内/外网 IP。提交诊断文本前请先运行 [tools/s0ix/redact.sh](tools/s0ix/redact.sh)。
