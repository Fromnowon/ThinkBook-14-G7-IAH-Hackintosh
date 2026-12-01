## 变更摘要 / Summary

<!-- 请简述本次 PR 解决的问题、修改思路与涉及的子系统 -->

## 变更领域 / Area
- [ ] ACPI (`.dsl` / `x2apic_to_lapic.py`)
- [ ] OpenCore 配置 (`config/build_config.py` + 重新生成 `config/config.plist`)
- [ ] 自研 Kext 源码 (`kexts/ThinkBookECWake/` 等)
- [ ] 上游驱动补丁栈 (`patches/` + `patches/upstream.lock.json`)
- [ ] S0ix 诊断脚本或文档 (`tools/s0ix/` / `README*`)

## 实机测试与 A/B 对照指标 / On-Device Verification

- **测试机环境**：BIOS `______` | macOS `______` | 供电与外设拓扑（是否接电源/USB Hub）：`______`
- **睡眠 / 功耗 A/B（如适用）**：
  - 修改前：`SLP_S0 = ____%` | `C10 = ____%` | `耗电 = ____ W` | 阻塞域 / `blockers`: `______`
  - 修改后：`SLP_S0 = ____%` | `C10 = ____%` | `耗电 = ____ W` | 阻塞域 / `blockers`: `______`
  - 唤醒方式与耗时（电源键 / 开盖 / 键盘）：`______`
- **图形 / 帧率 A/B（如适用）**：
  - 修改前 vs 修改后整屏翻页率 (`flips/s`) 与 `Pass / Draw`：

## 提交前自检 / Checklist
- [ ] 已执行 `python3 config/build_config.py` 同步更新 `config/config.plist`（如修改配置）
- [ ] 本地执行 `python3 scripts/verify_repo.py` 全部 `[PASS]`
- [ ] 所有 ACPI 修改均已用 `_OSI ("Darwin")` 隔离，未影响原厂 Windows 11
- [ ] 未包含真实 SMBIOS 三码、个人 MAC 地址或内网路径等隐私信息
