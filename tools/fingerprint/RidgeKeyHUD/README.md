# RidgeKeyHUD

轻量原生 macOS Cocoa（Objective-C）全局置顶指纹提示悬浮窗，配合 [RidgeKey](https://github.com/labrouss/RidgeKey)（ELAN `04F3:0C8C` 等 Match-on-Chip 传感器）使用，解决触发 `sudo`、系统管理员授权或指纹录入/校验时仅电源灯变绿不够醒目的问题。

## 特性 / Features

- **事件驱动零轮询**：基于 macOS 内核 `kqueue`（`DISPATCH_SOURCE_TYPE_VNODE`）监听 `/Library/Logs/RidgeKey/ridgekeyd.log`，隐藏时空载 `0% CPU`、零定时唤醒、零睡眠阻止断言，不干扰 S0ix 低功耗睡眠。
- **全局置顶不抢焦点**：采用 `NSWindowStyleMaskNonactivatingPanel` + `NSScreenSaverWindowLevel` + `CanJoinAllSpaces | FullScreenAuxiliary`，可在所有桌面空间与全屏应用上方弹出，且不抢占键盘输入焦点（随时可敲密码兜底）。
- **完整状态反馈**：等待按压（呼吸绿框 + Touch ID 图标）→ 识别重试（橙色抖动提示）→ 匹配成功（绿色对勾 0.75 s 自动淡出）→ 超时/取消自动隐藏；自动过滤 macOS 关联授权 1 秒内复用产生的闪烁，并将系统设置 `.appex` 路径精简为友好名称。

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
