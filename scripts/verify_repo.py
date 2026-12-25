#!/usr/bin/env python3
"""仓库结构、双系统红线、补丁清单、本地链接与隐私脱敏统一校验门禁（零外部依赖）。"""

from __future__ import annotations

import json
import plistlib
import re
import subprocess
import sys
from pathlib import Path
from urllib.parse import unquote

ROOT = Path(__file__).resolve().parent.parent


def _is_within_root(path: Path) -> bool:
    try:
        path.resolve().relative_to(ROOT)
        return True
    except ValueError:
        return False

FORBIDDEN_PRIVACY_PATTERNS = [
    ("内网测试 IP", re.compile(r"192" + r"\.168\.")),
    ("公网测试 IP", re.compile(r"49" + r"\.233\.")),
    ("实机真实序列号前缀", re.compile(r"\bC02" + r"G[A-Z0-9]{8}\b")),
    ("测试机硬编码路径", re.compile(r"/Users/" + r"macos")),
    ("Windows 宿主机路径", re.compile(r"[A-Za-z]:\\" + r"dev\\")),
]


def check_build_config() -> list[str]:
    res = subprocess.run(
        [sys.executable, str(ROOT / "config" / "build_config.py"), "--check"],
        capture_output=True,
        text=True,
    )
    if res.returncode != 0:
        return [f"config/build_config.py --check 失败:\n{res.stdout}\n{res.stderr}".strip()]
    return []


def check_acpi_darwin_isolation() -> list[str]:
    errs: list[str] = []
    dsls = list((ROOT / "acpi").glob("*.dsl")) + list((ROOT / "acpi" / "experimental").glob("*.dsl"))
    if len(list((ROOT / "acpi").glob("*.dsl"))) != 11:
        errs.append(f"acpi/ 顶层应精确包含 11 张生产 .dsl 表，实际为 {len(list((ROOT / 'acpi').glob('*.dsl')))}")
    for dsl in sorted(dsls):
        text = dsl.read_text(encoding="utf-8", errors="ignore")
        if '"Darwin"' not in text:
            errs.append(f"{dsl.relative_to(ROOT)} 缺少 \"Darwin\" 系统隔离条件（存在污染 Win11 风险）")
    return errs


def check_config_safety() -> list[str]:
    errs: list[str] = []
    cfg_path = ROOT / "config" / "config.plist"
    if not cfg_path.is_file():
        return ["缺少 config/config.plist"]
    cfg = plistlib.loads(cfg_path.read_bytes())

    acpi_add = cfg.get("ACPI", {}).get("Add", [])
    if len(acpi_add) != 12:
        errs.append(f"ACPI.Add 期望 12 项，实际为 {len(acpi_add)}")
    for entry in acpi_add:
        path = entry.get("Path", "")
        if path != "APIC-legacy.aml":
            dsl_path = ROOT / "acpi" / Path(path).with_suffix(".dsl")
            if not dsl_path.is_file():
                errs.append(f"ACPI.Add 声明的 {path} 缺少源码 {dsl_path.relative_to(ROOT)}")

    patches = cfg.get("ACPI", {}).get("Patch", [])
    if len(patches) != 16:
        errs.append(f"ACPI.Patch 期望 16 项，实际为 {len(patches)}")
    for idx, p in enumerate(patches, 1):
        if p.get("TableSignature") != b"DSDT":
            errs.append(f"ACPI.Patch[{idx}] ({p.get('Comment')}) TableSignature 非 DSDT")
        if len(p.get("Find", b"")) != len(p.get("Replace", b"")):
            errs.append(f"ACPI.Patch[{idx}] ({p.get('Comment')}) Find/Replace 长度不一致")

    kq = cfg.get("Kernel", {}).get("Quirks", {})
    pi = cfg.get("PlatformInfo", {})
    boot = cfg.get("Misc", {}).get("Boot", {})
    if not kq.get("CustomSMBIOSGuid"):
        errs.append("Kernel.Quirks.CustomSMBIOSGuid 必须为 True（防止 SMBIOS 污染 Win11）")
    if pi.get("UpdateSMBIOSMode") != "Custom":
        errs.append("PlatformInfo.UpdateSMBIOSMode 必须为 Custom")
    if boot.get("LauncherOption") != "Disabled":
        errs.append("Misc.Boot.LauncherOption 必须为 Disabled（防止篡改主板引导项）")

    serial = pi.get("Generic", {}).get("SystemSerialNumber", "")
    if serial != "W00000000001":
        errs.append(f"config/config.plist 的 SystemSerialNumber 必须保持占位值 W00000000001，实际为 {serial!r}")

    kexts = cfg.get("Kernel", {}).get("Add", [])
    if len(kexts) != 41:
        errs.append(f"Kernel.Add 期望 41 项，实际为 {len(kexts)}")
    enabled_names = [k.get("BundlePath", "") for k in kexts if k.get("Enabled")]
    voodoo_inputs = [n for n in enabled_names if n.endswith("VoodooInput.kext")]
    if len(voodoo_inputs) != 1:
        errs.append(f"启用的 VoodooInput.kext 必须严格为 1 份，实际为 {voodoo_inputs}")
    if any(n.endswith("IntelBluetoothInjector.kext") for n in enabled_names):
        errs.append("禁止在 Tahoe 下启用 IntelBluetoothInjector.kext")

    try:
        idx_lilu = enabled_names.index("Lilu.kext")
        idx_cpuf = enabled_names.index("CPUFriend.kext")
        idx_cpufp = enabled_names.index("CPUFriendDataProvider.kext")
        idx_hwp = enabled_names.index("ThinkBookHWPFix.kext")
        if not (idx_lilu < idx_cpuf < idx_cpufp < idx_hwp):
            errs.append("电源频率向量加载顺序违反 Lilu -> CPUFriend -> CPUFriendDataProvider -> ThinkBookHWPFix")
        idx_alc = enabled_names.index("AppleALC.kext")
        idx_shda = enabled_names.index("SimpleHDA.kext")
        idx_dmic = enabled_names.index("ArlDmic.kext")
        if not (idx_lilu < idx_alc < idx_shda < idx_dmic):
            errs.append("音频加载顺序违反 Lilu -> AppleALC -> SimpleHDA -> ArlDmic")
        idx_btfw = enabled_names.index("IntelBluetoothFirmware.kext")
        idx_btp = enabled_names.index("IntelBTPatcher.kext")
        idx_btf = enabled_names.index("BlueToolFixup.kext")
        if not (idx_btfw < idx_btp < idx_btf and idx_lilu < idx_btp):
            errs.append("蓝牙加载顺序违反 IntelBluetoothFirmware -> IntelBTPatcher -> BlueToolFixup")
    except ValueError as exc:
        errs.append(f"Kernel.Add 缺少核心启用扩展: {exc}")

    return errs


def check_upstream_lock() -> list[str]:
    errs: list[str] = []
    lock_path = ROOT / "patches" / "upstream.lock.json"
    if not lock_path.is_file():
        return ["缺少 patches/upstream.lock.json"]
    data = json.loads(lock_path.read_text(encoding="utf-8"))
    locked_files: dict[str, str] = {}
    for comp, meta in data.get("dependencies", {}).items():
        for patch_item in meta.get("patches", []):
            rel = patch_item.get("file", "")
            if not isinstance(rel, str) or not rel.strip():
                errs.append(f"upstream.lock.json ({comp}) 存在空补丁路径")
                continue
            rel_path = Path(rel)
            candidate = ROOT / rel_path
            if rel_path.is_absolute() or not _is_within_root(candidate):
                errs.append(f"upstream.lock.json ({comp}) 引用路径越界（逃出仓库根目录）: {rel}")
                continue
            resolved = candidate.resolve()
            norm_rel = resolved.relative_to(ROOT).as_posix()
            if norm_rel in locked_files:
                errs.append(
                    f"upstream.lock.json ({comp}) 重复登记补丁路径（已在 {locked_files[norm_rel]} 登记）: {rel}"
                )
                continue
            locked_files[norm_rel] = comp
            if resolved.suffix != ".patch":
                errs.append(f"upstream.lock.json ({comp}) 引用了非 .patch 后缀文件: {rel}")
                continue
            if not resolved.is_file() or resolved.stat().st_size == 0:
                errs.append(f"upstream.lock.json ({comp}) 引用的补丁缺失或为空: {rel}")
                continue
            try:
                res = subprocess.run(
                    ["git", "apply", "--numstat", "--", norm_rel],
                    cwd=ROOT,
                    capture_output=True,
                    text=True,
                )
            except FileNotFoundError:
                errs.append("未找到 git 可执行文件，无法校验补丁语法")
                continue
            if res.returncode != 0:
                detail = (res.stderr or res.stdout).strip()
                errs.append(f"upstream.lock.json ({comp}) 补丁语法校验失败 ({norm_rel}): {detail}")
    for disk_patch in sorted((ROOT / "patches").rglob("*.patch")):
        rel = disk_patch.relative_to(ROOT).as_posix()
        if rel not in locked_files:
            errs.append(f"磁盘补丁未登记在 patches/upstream.lock.json: {rel}")
    return errs


def check_no_prebuilt_artifacts() -> list[str]:
    errs: list[str] = []
    if (ROOT / "release").exists():
        errs.append("不应再保留 release/ 免编译分发包目录")
    if (ROOT / "reference").exists():
        errs.append("旧 reference/ 目录应已迁移清理")
    for svg in ("release.svg", "release-mobile.svg", "release.en.svg", "release-mobile.en.svg"):
        if (ROOT / "assets" / svg).exists():
            errs.append(f"不应再保留免编译横幅 assets/{svg}")
    return errs


def check_markdown_links() -> list[str]:
    errs: list[str] = []
    explicit_md_files = [
        ROOT / "README.md",
        ROOT / "README.en.md",
        ROOT / "CONTRIBUTING.md",
        ROOT / "acpi" / "README.md",
        ROOT / "patches" / "README.md",
        ROOT / "docs" / "status.md",
        ROOT / "config" / "gpubundles" / "README.md",
    ]
    md_map: dict[Path, Path] = {p.resolve(): p for p in explicit_md_files}
    kexts_dir = ROOT / "kexts"
    if kexts_dir.is_dir():
        for p in kexts_dir.glob("*/README.md"):
            if p.is_file():
                md_map.setdefault(p.resolve(), p)
    tools_dir = ROOT / "tools"
    if tools_dir.is_dir():
        for p in tools_dir.rglob("README.md"):
            if p.is_file():
                md_map.setdefault(p.resolve(), p)
    md_files = sorted(md_map.values(), key=lambda p: p.relative_to(ROOT).as_posix())
    link_pat = re.compile(r'(?:href|src|srcset)="([^"]+)"|\[[^\]]*\]\(([^)]+)\)')
    for md in md_files:
        if not md.is_file():
            errs.append(f"缺少文档文件: {md.relative_to(ROOT)}")
            continue
        text = md.read_text(encoding="utf-8")
        for m in link_pat.finditer(text):
            target = (m.group(1) or m.group(2) or "").strip()
            if not target or target.startswith(("http://", "https://", "mailto:", "#")):
                continue
            path_part = unquote(target.split("#", 1)[0]).strip()
            if not path_part:
                continue
            resolved = (md.parent / path_part).resolve()
            if not _is_within_root(resolved):
                errs.append(f"{md.relative_to(ROOT)} 链接目标逃出仓库根目录: {target}")
                continue
            if not resolved.exists():
                errs.append(f"{md.relative_to(ROOT)} 存在断链: {target}")
    return errs


def check_privacy_sanitization() -> list[str]:
    errs: list[str] = []
    text_suffixes = {
        ".md", ".py", ".sh", ".yml", ".yaml", ".json", ".dsl",
        ".cpp", ".hpp", ".h", ".c", ".plist", ".patch", ".svg", ".txt",
    }
    self_path = Path(__file__).resolve()
    for p in ROOT.rglob("*"):
        if ".git" in p.parts or not p.is_file() or p.resolve() == self_path:
            continue
        if p.suffix.lower() not in text_suffixes:
            continue
        content = p.read_text(encoding="utf-8", errors="ignore")
        for label, pat in FORBIDDEN_PRIVACY_PATTERNS:
            if pat.search(content):
                errs.append(f"{p.relative_to(ROOT)} 命中隐私或硬编码路径禁用规则 ({label})")
    return errs


def main() -> int:
    checks = [
        ("build_config 确定性一致性", check_build_config),
        ("ACPI Darwin 系统隔离", check_acpi_darwin_isolation),
        ("OpenCore 安全与顺序红线", check_config_safety),
        ("上游锁清单与补丁完整性", check_upstream_lock),
        ("免编译包彻底清除检查", check_no_prebuilt_artifacts),
        ("文档相对路径链接检查", check_markdown_links),
        ("隐私与硬编码路径脱敏检查", check_privacy_sanitization),
    ]
    all_errors: list[str] = []
    for name, fn in checks:
        errs = fn()
        status = "PASS" if not errs else "FAIL"
        print(f"[{status}] {name}")
        for e in errs:
            print(f"  - {e}")
        all_errors.extend(errs)
    return 1 if all_errors else 0


if __name__ == "__main__":
    raise SystemExit(main())
