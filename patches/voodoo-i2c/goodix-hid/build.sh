#!/usr/bin/env bash
set -euo pipefail
# 在包含 goodix-i2c-v2.9.1.tar.gz、goodix-hid-a478fd6.tar.gz、goodix-gpio-733dc8.tar.gz、
# goodix-kernelsdk-a2ba595.tar.gz（或设置 MAC_KERNEL_SDK）的工作目录中运行。
HERE="$(cd "$(dirname "$0")" && pwd)"
b="$(mktemp -d "${TMPDIR:-/tmp}/goodix-hid-build.XXXXXX")"
trap 'rm -rf "$b"' EXIT

base="$b/i2c"
hid="$base/VoodooI2C Satellites/VoodooI2CHID"
sdk="${MAC_KERNEL_SDK:-$b/MacKernelSDK}"
mkdir -p "$base" "$sdk"
tar -xf goodix-i2c-v2.9.1.tar.gz --strip-components 1 -C "$base"
tar -xf goodix-hid-a478fd6.tar.gz --strip-components 1 -C "$hid"
tar -xf goodix-gpio-733dc8.tar.gz --strip-components 1 -C "$base/Dependencies/VoodooGPIO"
if [ -z "${MAC_KERNEL_SDK:-}" ]; then
    tar -xf goodix-kernelsdk-a2ba595.tar.gz --strip-components 1 -C "$sdk"
fi

patch -d "$hid" -p1 < "$HERE/0001-device.patch"
cp "$HERE/GoodixReportFix.hpp" "$hid/VoodooI2CHID/"
patch -d "$hid/VoodooI2CHID" -p1 < "$HERE/0002-goodix-wake.patch"

res="$(clang -print-resource-dir)"
flags=(-arch x86_64 -mmacosx-version-min=10.11 -mkernel -fapple-kext -Os -fno-common -fno-builtin -fno-stack-protector -nostdinc -DKERNEL -DKERNEL_PRIVATE -DDRIVER_PRIVATE -D__APPLE_API_PRIVATE -I"$sdk/Headers" -isystem "$res/include")
objects=()
for f in "$hid"/VoodooI2CHID/*.cpp "$hid"/VoodooI2CHID/{Overrides,Sensors}/*.cpp; do
    obj="$b/$(basename "$f" .cpp).o"
    clang++ "${flags[@]}" -std=c++11 -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-use-cxa-atexit -Wno-deprecated-declarations -Wno-inconsistent-missing-override -c "$f" -o "$obj"
    objects+=("$obj")
done
clang "${flags[@]}" -c "$HERE/kmod.c" -o "$b/kmod.o"
clang++ -arch x86_64 -mmacosx-version-min=10.11 -nostdlib -Wl,-kext,-export_dynamic -o "$b/VoodooI2CHID" "${objects[@]}" "$b/kmod.o" -L"$sdk/Library/x86_64" -lkmodc++ -lkmod "$res/lib/darwin/libclang_rt.cc_kext.a"
cp "$b/VoodooI2CHID" ./VoodooI2CHID.new
dwarfdump --uuid ./VoodooI2CHID.new
