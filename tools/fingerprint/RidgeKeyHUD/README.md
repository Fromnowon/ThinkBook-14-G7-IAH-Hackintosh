# RidgeKeyHUD

轻量原生 macOS Cocoa（Objective-C）全局置顶指纹提示悬浮窗，配合 [RidgeKey](https://github.com/labrouss/RidgeKey)（ELAN `04F3:0C8C` 等 Match-on-Chip 传感器）使用，解决触发 `sudo`、系统管理员授权或指纹录入/校验时仅电源灯变绿不够醒目的问题。

## 特性 / Features

- **事件驱动零轮询**：基于 macOS 内核 `kqueue`（`DISPATCH_SOURCE_TYPE_VNODE`）监听 `/Library/Logs/RidgeKey/ridgekeyd.log`，隐藏时空载 `0% CPU`、零定时唤醒、零睡眠阻止断言，不干扰 S0ix 低功耗睡眠。
- **全局置顶不抢焦点**：采用 `NSWindowStyleMaskNonactivatingPanel` + `NSScreenSaverWindowLevel` + `CanJoinAllSpaces | FullScreenAuxiliary`，可在所有桌面空间与全屏应用上方弹出，且不抢占键盘输入焦点（随时可敲密码兜底）。
- **完整状态反馈**：等待按压（呼吸绿框 + Touch ID 图标）→ 识别重试（橙色抖动提示）→ 匹配成功（绿色对勾 0.75 s 自动淡出）→ 超时/取消自动隐藏；自动过滤 macOS 关联授权 1 秒内复用产生的闪烁，并将系统设置 `.appex` 路径精简为友好名称。

## 前置依赖：RidgeKey 1.1.1 本体与边界

- **安装前提**：需先安装上游 [RidgeKey](https://github.com/labrouss/RidgeKey) `1.1.1+`（基于 `libfprint v1.94.10` + `libusb`，已原生收录 ELAN `04f3:0c8c`，零内核与 EFI 改动）。先通过 `ridgekeyctl status`、`ridgekeyctl enroll <finger>`、`ridgekeyctl verify` 确认传感器握手与匹配无误，再按上游官方说明使用 `ridgekey-sudo` / `ridgekey-admin` 按需启用终端 `sudo` 或系统管理员授权弹窗（本目录不提供任何自动修改 PAM 或系统授权规则的脚本）。
- **组件关系**：`RidgeKey` 本体（`ridgekeyd` 守护进程、命令行工具与认证插件）负责 USB 传感器通信、指纹匹配及写入 `/Library/Logs/RidgeKey/ridgekeyd.log`；`RidgeKeyHUD` 仅作为独立只读伴生悬浮窗监听该日志提供状态反馈，不直接访问 USB 设备，也不改动任何 PAM/Authorization 配置。
- **卸载边界**：下方 `./uninstall.sh` **仅卸载 `RidgeKeyHUD.app` 与用户级 LaunchAgent**，不会影响 `RidgeKey` 本体或系统认证配置；如需卸载 `RidgeKey` 本体，请运行上游自带卸载脚本（`sudo ./uninstall.sh` 保留指纹，或 `sudo ./uninstall.sh --purge` 先删除 RidgeKey 自录条目，系统密码登录始终兜底可用）。
- **双系统与能力边界**：用户态指纹不替代苹果原生硬件 SEP Touch ID（Apple Pay / 原生钥匙串仍走密码）；`RidgeKey` 从不执行整库擦除，录入或 `--purge` 卸载均仅操作自身条目，**完整保留 Windows 11 Windows Hello 与 BIOS 指纹**。

## 构建与安装 / Build & Install

需要本机已安装 Xcode Command Line Tools (`clang`) 与 RidgeKey 1.1.1+：

```bash
chmod +x build_and_install.sh uninstall.sh
./build_and_install.sh
```

脚本会编译并安装 `~/Applications/RidgeKeyHUD.app`（`LSUIElement = true`，不占 Dock 栏），同时注册用户级 `~/Library/LaunchAgents/com.thinkbook.ridgekey-hud.plist` 实现开机登录自启。

## 卸载 / Uninstall

```bash
./uninstall.sh
```
