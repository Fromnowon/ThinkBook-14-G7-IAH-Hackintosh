#!/usr/bin/env bash
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
OUT_DIR="${OUT_DIR:-$HERE/build}"

SDK="$(xcrun --sdk macosx --show-sdk-path)"
KFW="$SDK/System/Library/Frameworks/Kernel.framework"
CXX="$(xcrun --find clang++)"
CC="$(xcrun --find clang)"
RES="$("$CXX" -print-resource-dir)"

KINC_FLAGS=(-I"$KFW/Headers" -I"$KFW/PrivateHeaders")
KLIB_FLAGS=(-L"$SDK/usr/lib")
if [ ! -d "$KFW/PrivateHeaders" ] && [ -n "${MAC_KERNEL_SDK:-}" ] && [ -d "$MAC_KERNEL_SDK/Headers" ]; then
  KINC_FLAGS=(-I"$MAC_KERNEL_SDK/Headers")
  KLIB_FLAGS+=(-L"$MAC_KERNEL_SDK/Library/x86_64")
fi

rm -rf "$OUT_DIR"
mkdir -p "$OUT_DIR/ArlDmic.kext/Contents/MacOS" "$OUT_DIR/ArlDmic.driver/Contents/MacOS"

echo "[1/4] Building ArlDmic.kext..."
cp "$HERE/kext/Info.plist" "$OUT_DIR/ArlDmic.kext/Contents/Info.plist"
plutil -lint "$OUT_DIR/ArlDmic.kext/Contents/Info.plist"
"$CXX" \
  -arch x86_64 -mmacosx-version-min=13.0 -std=gnu++17 \
  -fno-rtti -fno-exceptions -fno-builtin -fapple-kext -mkernel \
  -nostdinc -nostdinc++ -O2 \
  -Wall -Wextra -Werror -Wno-deprecated-declarations -Wno-inconsistent-missing-override \
  -isystem "$RES/include" -I"$HERE/include" "${KINC_FLAGS[@]}" \
  -DKERNEL -DKERNEL_PRIVATE -DDRIVER_PRIVATE -DAPPLE -DNeXT \
  "$HERE/kext/ArlDmic.cpp" \
  -o "$OUT_DIR/ArlDmic.kext/Contents/MacOS/ArlDmic" \
  -arch x86_64 -mmacosx-version-min=13.0 -Xlinker -kext -nostdlib \
  "${KLIB_FLAGS[@]}" -lkmodc++ -lkmod "$RES/lib/darwin/libclang_rt.cc_kext.a"
codesign --force --sign - "$OUT_DIR/ArlDmic.kext"

echo "[2/4] Building arldmicctl..."
"$CXX" \
  -arch x86_64 -isysroot "$SDK" -O2 -Wall -Wextra -Werror \
  -I"$HERE/include" -x c++ "$HERE/tools/arldmicctl.c" \
  -framework IOKit -framework CoreFoundation \
  -o "$OUT_DIR/arldmicctl"
codesign --force --sign - "$OUT_DIR/arldmicctl"

echo "[3/4] Building arldmicd..."
"$CC" \
  -O2 -Wall -Wextra -Werror -arch x86_64 -mmacosx-version-min=13.0 \
  -isysroot "$SDK" -fblocks -std=gnu11 -I"$HERE/include" -I"$HERE/userspace" \
  "$HERE/userspace/arldmicd.c" \
  -framework IOKit -framework CoreFoundation -framework CoreAudio \
  -o "$OUT_DIR/arldmicd"
codesign --force --sign - "$OUT_DIR/arldmicd"

echo "[4/4] Building ArlDmic.driver..."
cp "$HERE/userspace/driver/Info.plist" "$OUT_DIR/ArlDmic.driver/Contents/Info.plist"
plutil -lint "$OUT_DIR/ArlDmic.driver/Contents/Info.plist"
"$CC" \
  -O2 -Wall -Wextra -Werror -arch x86_64 -mmacosx-version-min=13.0 \
  -isysroot "$SDK" -fblocks -std=gnu11 -I"$HERE/include" -I"$HERE/userspace" \
  -bundle "$HERE/userspace/driver/ArlDmicDriver.c" \
  -framework CoreAudio -framework CoreFoundation \
  -o "$OUT_DIR/ArlDmic.driver/Contents/MacOS/ArlDmicDriver"
codesign --force --sign - "$OUT_DIR/ArlDmic.driver"

dwarfdump --uuid "$OUT_DIR/ArlDmic.kext/Contents/MacOS/ArlDmic"
shasum -a 256 \
  "$OUT_DIR/ArlDmic.kext/Contents/MacOS/ArlDmic" \
  "$OUT_DIR/arldmicctl" \
  "$OUT_DIR/arldmicd" \
  "$OUT_DIR/ArlDmic.driver/Contents/MacOS/ArlDmicDriver"
echo "All ArlDmic targets built cleanly in: $OUT_DIR"
