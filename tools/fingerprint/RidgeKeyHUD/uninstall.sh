#!/bin/bash
set -euo pipefail
UID_NUM="$(id -u)"
launchctl bootout "gui/$UID_NUM/com.thinkbook.ridgekey-hud" 2>/dev/null || true
rm -f "$HOME/Library/LaunchAgents/com.thinkbook.ridgekey-hud.plist"
rm -rf "$HOME/Applications/RidgeKeyHUD.app"
echo "RidgeKeyHUD uninstalled cleanly."
