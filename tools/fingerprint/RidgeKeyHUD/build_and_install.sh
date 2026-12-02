#!/bin/bash
set -euo pipefail

APP_DIR="$HOME/Applications/RidgeKeyHUD.app"
BIN_DIR="$APP_DIR/Contents/MacOS"
PLIST_PATH="$HOME/Library/LaunchAgents/com.thinkbook.ridgekey-hud.plist"
SRC_FILE="${1:-$(dirname "$0")/RidgeKeyHUD.m}"
UID_NUM="$(id -u)"

echo "[1/4] Preparing bundle at $APP_DIR"
mkdir -p "$BIN_DIR" "$HOME/Library/LaunchAgents"

echo "[2/4] Compiling RidgeKeyHUD.m with Apple clang"
clang -fobjc-arc -O2 -Wall -Wextra \
  -framework Cocoa -framework QuartzCore \
  "$SRC_FILE" -o "$BIN_DIR/RidgeKeyHUD"

cat > "$APP_DIR/Contents/Info.plist" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleIdentifier</key>
  <string>com.thinkbook.ridgekey-hud</string>
  <key>CFBundleName</key>
  <string>RidgeKeyHUD</string>
  <key>CFBundleExecutable</key>
  <string>RidgeKeyHUD</string>
  <key>CFBundleVersion</key>
  <string>1.0.0</string>
  <key>CFBundleShortVersionString</key>
  <string>1.0.0</string>
  <key>CFBundlePackageType</key>
  <string>APPL</string>
  <key>LSUIElement</key>
  <true/>
  <key>NSHighResolutionCapable</key>
  <true/>
</dict>
</plist>
EOF

codesign --force --sign - "$APP_DIR" 2>/dev/null || true

echo "[3/4] Writing LaunchAgent $PLIST_PATH"
cat > "$PLIST_PATH" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>Label</key>
  <string>com.thinkbook.ridgekey-hud</string>
  <key>ProgramArguments</key>
  <array>
    <string>$BIN_DIR/RidgeKeyHUD</string>
  </array>
  <key>LimitLoadToSessionType</key>
  <string>Aqua</string>
  <key>RunAtLoad</key>
  <true/>
  <key>KeepAlive</key>
  <true/>
  <key>ProcessType</key>
  <string>Interactive</string>
</dict>
</plist>
EOF

echo "[4/4] Loading LaunchAgent into gui/$UID_NUM"
launchctl bootout "gui/$UID_NUM/com.thinkbook.ridgekey-hud" 2>/dev/null || true
sleep 0.3
launchctl bootstrap "gui/$UID_NUM" "$PLIST_PATH"
sleep 0.5
launchctl print "gui/$UID_NUM/com.thinkbook.ridgekey-hud" | grep -E "state =|pid =" || true
echo "DONE: RidgeKeyHUD installed and running."
