#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Usage: build_m3_vt.sh

Builds FFmpeg 9.0.2 (shared minimal libraries), libintelxeav1dec.dylib,
vtdec, and vcbench for Intel Arc / Xe Vulkan Video -> VideoToolbox decode.

This script only compiles artifacts into local build/output directories.
It never runs sudo and never writes to /Library/GPUBundles/.

Environment variables:
  VT_DIR          Base workspace directory (default: current directory)
  REF_DIR         videotoolbox-ref source directory (default: $VT_DIR/videotoolbox-ref)
  FFMPEG_SRC      FFmpeg 9.0.2 source directory (default: $VT_DIR/ffmpeg-9.0.2)
  MESA_INC        Mesa include directory containing vulkan/vk_video headers (required)
  OUT_DIR         Output directory for dylib and test binaries (default: $VT_DIR/out)
  JOBS            Parallel make jobs (default: 4)
  INSTALL_PREFIX  Target install prefix used ONLY for -install_name and ANV path
                  (default: /Library/GPUBundles/xemtl)
EOF
}

if [ "${1:-}" = "-h" ] || [ "${1:-}" = "--help" ]; then
  usage
  exit 0
fi

VT_DIR="${VT_DIR:-$PWD}"
REF_DIR="${REF_DIR:-$VT_DIR/videotoolbox-ref}"
FFMPEG_SRC="${FFMPEG_SRC:-$VT_DIR/ffmpeg-9.0.2}"
MESA_INC="${MESA_INC:-}"
OUT_DIR="${OUT_DIR:-$VT_DIR/out}"
JOBS="${JOBS:-4}"
INSTALL_PREFIX="${INSTALL_PREFIX:-/Library/GPUBundles/xemtl}"

FFBLD="$VT_DIR/ffmpeg-build"
FFINS="$VT_DIR/ffmpeg-install"

die() {
  echo "ERROR: $*" >&2
  exit 1
}

[ -d "$VT_DIR" ] || die "VT_DIR does not exist: $VT_DIR"
[ -d "$REF_DIR" ] || die "REF_DIR does not exist: $REF_DIR"
[ -f "$REF_DIR/ffmpeg/configure-shared.sh" ] || die "Missing $REF_DIR/ffmpeg/configure-shared.sh"
[ -f "$REF_DIR/intelxeav1.c" ] || die "Missing $REF_DIR/intelxeav1.c"
[ -d "$FFMPEG_SRC" ] || die "FFMPEG_SRC does not exist: $FFMPEG_SRC"
[ -f "$FFMPEG_SRC/configure" ] || die "Missing $FFMPEG_SRC/configure"
[ -n "$MESA_INC" ] || die "MESA_INC must be set to Mesa's include directory"
[ -d "$MESA_INC" ] || die "MESA_INC does not exist: $MESA_INC"
case "$JOBS" in
  ''|*[!0-9]*|0) die "JOBS must be a positive integer (got: $JOBS)" ;;
esac

mkdir -p "$FFBLD" "$OUT_DIR"

echo "=== [1/3] Configure & build FFmpeg 9.0.2 (shared, minimal, -j${JOBS}) ==="
cd "$FFBLD"
if [ ! -f "$FFINS/lib/libavcodec.63.dylib" ]; then
  sed "s|/Library/GPUBundles/nvmtl|${INSTALL_PREFIX}|g" \
    "$REF_DIR/ffmpeg/configure-shared.sh" > configure-xemtl.sh
  chmod +x configure-xemtl.sh
  FFMPEG_SRC="$FFMPEG_SRC" MESA_INCLUDE="$MESA_INC" PREFIX="$FFINS" sh ./configure-xemtl.sh
  nice -n 10 make -j"$JOBS"
  make install
fi

codesign -f -s - "$FFINS/lib/libavutil.61.dylib"
codesign -f -s - "$FFINS/lib/libavcodec.63.dylib"
otool -L "$FFINS/lib/libavutil.61.dylib" "$FFINS/lib/libavcodec.63.dylib"

echo "=== [2/3] Build libintelxeav1dec.dylib ==="
xcrun clang -arch x86_64 -mmacosx-version-min=15.0 -O2 -fPIC -fvisibility=hidden -shared \
  -DINTELXE_ANV="\"${INSTALL_PREFIX}/libvulkan_intel.dylib\"" \
  -I"$REF_DIR" -I"$MESA_INC" -I"$FFINS/include" \
  "$REF_DIR/intelxeav1.c" \
  "$REF_DIR/vtdirect.c" \
  "$REF_DIR/vtdirect_h264.c" \
  "$REF_DIR/vtdirect_hevc.c" \
  "$REF_DIR/vtdirect_av1.c" \
  "$REF_DIR/vtdirect_vp9.c" \
  -L"$FFINS/lib" -lavcodec -lavutil \
  -framework CoreFoundation -framework CoreMedia -framework CoreVideo \
  -framework VideoToolbox -framework IOSurface \
  -install_name "${INSTALL_PREFIX}/libintelxeav1dec.dylib" \
  -o "$OUT_DIR/libintelxeav1dec.dylib"

codesign -f -s - "$OUT_DIR/libintelxeav1dec.dylib"
otool -L "$OUT_DIR/libintelxeav1dec.dylib"
nm -gU "$OUT_DIR/libintelxeav1dec.dylib"

echo "=== [3/3] Build vtdec & vcbench ==="
cat > "$OUT_DIR/pickdev.h" <<'EOF'
#pragma once
#import <Metal/Metal.h>
static inline id<MTLDevice> mtl_pick_intelxe(void) { return MTLCreateSystemDefaultDevice(); }
EOF

xcrun clang -arch x86_64 -mmacosx-version-min=15.0 -fobjc-arc -O2 \
  -I"$OUT_DIR" -I"$REF_DIR" "$REF_DIR/vtdec.m" \
  -framework Foundation -framework AVFoundation -framework VideoToolbox \
  -framework CoreMedia -framework CoreVideo -framework Metal \
  -o "$OUT_DIR/vtdec"

xcrun clang -arch x86_64 -mmacosx-version-min=15.0 -fobjc-arc -O2 \
  "$REF_DIR/vcbench.m" \
  -framework Foundation -framework VideoToolbox \
  -framework CoreMedia -framework CoreVideo -framework Metal \
  -o "$OUT_DIR/vcbench"

codesign -f -s - "$OUT_DIR/vtdec" "$OUT_DIR/vcbench"
ls -lh "$OUT_DIR/"
echo "BUILD_M3_VT_OK (artifacts in $OUT_DIR and $FFINS/lib; install manually as root:wheel into $INSTALL_PREFIX)"
