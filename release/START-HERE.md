# ThinkBook 14 G7+ IAH · 免编译点亮包 / Prebuilt graphics kit

**测试目标**　Lenovo 21TK · BIOS R6CN24WW · Core Ultra 9 285H · Arc 140T (8086:7D51) · 天马 TMA2061 / TL145MDXP02 · Intel macOS Tahoe 26.0 **25A354**。安装前用自己的外置 USB。工具只在解压目录生成引导文件，由你选择复制到哪块 U 盘。安装器识别带本包标记的外置 FAT 卷；有多个匹配项时会停止。准备一份自己的 macOS 安装介质或已经安装好的目标系统，保留 Windows Boot Manager 和原有恢复介质。

## 中文：从下载到 120 Hz

1. **准备引导。** 在 Windows 或 Intel macOS 上把整个 Release ZIP 解压到普通可写目录。Windows 双击 `Prepare-Windows.cmd`，Mac 双击 `Prepare-macOS.command`。程序生成本机专属的 SMBIOS 身份，解出预编译驱动并从原作者下载 ECEnabler、USBToolBox 和可选音频 SimpleHDA 的固定版本，逐个校验 SHA-256。网络受限时可将同名上游 ZIP 放到准备脚本旁边。[上游文件及摘要](DEPENDENCIES.md)
2. **首次启动。** 把生成的 `Ready/EFI` 文件夹复制到外置 USB 的 FAT EFI 分区根目录，形成 `EFI/BOOT/BOOTx64.efi`。保留解压目录中的其他文件供进入 macOS 后使用。建议另存一份 `Ready/EFI` 作恢复。BIOS 使用 UEFI 引导、关闭 Secure Boot，开机按 F12 选择外置 USB。首次用基础帧缓冲显示桌面；已有 Tahoe 可直接选择其启动卷。新装时在 OpenCore 选择自己的安装介质和专用目标卷，各次重启继续从外置 USB 进入。确认“关于本机”是 26.0，`sw_vers -buildVersion` 为 `25A354`。不同 build 的 IO80211 和内核接口可能不同。
3. **安装加速。** 在目标 Mac 上把完整的原解压包放到本地磁盘，保留引导 U 盘。双击 `Install.command` 并输入本机管理员密码。程序复核系统 build、CPU 和文件摘要，备份原有文件与 AuxKC，安装五个 XeGfx kext、XeMTL、图形库和启动看门狗，重建 AuxKC 并核对五个 bundle 后切换 U 盘配置。安装成功后手动从同一 U 盘重启。若 macOS 阻止打开下载的脚本，可以打开终端，在解压目录运行 `/bin/bash Install.command`。
4. **验收。** 保持开盖并让登录桌面稳定至少 90 秒。进入「系统设置 → 显示器」选择 **120 Hz**。终端运行 `kmutil showloaded | grep -i xegfx` 可核对五个内核扩展；`system_profiler SPDisplaysDataType` 可核对当前显示器与 Metal 状态。若音频下载被跳过，联网后运行 `/bin/bash Run.command audio`，下次启动生效。

## English quick start

1. Extract the entire release ZIP on Windows or an Intel Mac. Run **Prepare-Windows.cmd** or **Prepare-macOS.command**. It creates a personalized **Ready/EFI**, obtains the pinned upstream dependencies and checks their hashes. The embedded Python runtimes support these scripts without Xcode or a compiler.
2. Copy **Ready/EFI** to the root of the EFI/FAT partition on a dedicated external USB. Keep a spare copy of the prepared EFI and keep the full extracted download for step 3. Use UEFI mode with Secure Boot off and select the USB from **F12**. The first profile uses a basic framebuffer for installation or an existing macOS volume. Provide your own macOS media and target volume. Use this external OpenCore for each installer restart. Verify **25A354** on the installed system.
3. On the target ThinkBook with the USB attached, run **Install.command** from the full kit and authenticate locally. It installs the prebuilt graphics stack, checks the auxiliary kernel collection, arms the bootguard and switches the marked external USB to the accelerated profile. Reboot from that USB after the script reports success.
4. Leave the lid open and give the desktop at least 90 seconds to settle. Select **120 Hz** in Displays. Check the five loaded XeGfx extensions with `kmutil showloaded | grep -i xegfx`. Optional audio can be retried with `/bin/bash Run.command audio`.

## 恢复 / Recovery

- **能进入桌面。** 等本轮开机观察期结束，插回原引导 USB，运行 `Rollback.command`。它使用 `/Library/ThinkBook21TK/original` 中的备份恢复原驱动、原 AuxKC、原 USB 配置和原图形 NVRAM，然后按提示重启。安装中断后也可以运行此操作。
- **加速模式无法进入桌面。** 用备用的首次启动 USB 进入基础显示，或在另一台电脑上将原 U 盘的 `EFI/OC/config.firstboot.plist` 复制为同目录的 `config.plist`，从该 U 盘启动，再执行回滚。首次启动配置会关闭图形接管。内置盘的 Windows Boot Manager 可从固件菜单直接启动。
- **If the accelerated boot fails**, use the spare first-boot USB or copy `EFI/OC/config.firstboot.plist` over `EFI/OC/config.plist` on the original USB from another computer. Boot the basic desktop, reconnect the original USB and run **Rollback.command** after the startup observation period. Rollback restores the saved system files, kernel collection, graphics NVRAM and USB profile.
- 有多个相同 U 盘时，拔除备用盘或显式指定挂载点，例如 `/bin/bash Run.command install --usb /Volumes/EFI`。选择恢复时将 `install` 改为 `rollback`。For a preflight without changing system files, run `/bin/bash Run.command check --usb /Volumes/EFI` with the external EFI mounted.

## 版本边界 / Validation

图形载荷取自这台 21TK 实际运行的系统。显示切换、加载的五个 kext、Metal 设备与 120 Hz 内屏均有实机记录。Release 校验覆盖实际驱动 UUID、配置、安装包依赖和准备流程。全新空盘从安装介质到加速桌面的完整装机流程尚待第二台同配置机器复测。对其他面板、其他 BIOS 和 macOS 更新版请先比对硬件。物理唤醒仍有失败记录。测试配置放宽了 macOS 的驱动及用户态图形库加载限制。

This is an experimental build-specific release. The component set ran on the project machine. A clean install from this packaged workflow on a second identical laptop remains unverified. Physical wake can fail. The test configuration relaxes macOS driver and userspace library validation. [Hardware evidence](https://github.com/Fromnowon/ThinkBook-14-G7-IAH-Hackintosh/tree/main/reference) · [WTLIntelGfx report](https://github.com/watchthelight-labs/WTLIntelGfx/issues/30)
