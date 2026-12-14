#!/usr/bin/env bash
# build_arm.sh — Cross-compile & package BMW DRIVE PRO V1.0 Full Native RHMI Plugin (ARMv7 / Q2051B1R).
# Strictly read-only against OEM rootfs & sysroot.
set -euo pipefail

SELF_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$SELF_DIR/.." && pwd)"
SYSROOT="${SYSROOT:-/opt/entrynav2/sysroot215}"
OEM_ROOT="${OEM_ROOT:-/mnt/d/bmw/ENTRYNAV2_OEM_EMULATOR/rootfs/oem}"

if [ -d "/root/oem-rootfs/opt/hmi/lib" ]; then
    OEM_HMI_ROOT="/root/oem-rootfs"
elif [ -d "/opt/entrynav2/rootfs/opt/hmi/lib" ]; then
    OEM_HMI_ROOT="/opt/entrynav2/rootfs"
else
    OEM_HMI_ROOT="$OEM_ROOT"
fi

OEM_HMI_LIB="$OEM_HMI_ROOT/opt/hmi/lib"
OEM_USR_LIB="$OEM_HMI_ROOT/usr/lib"
OEM_LIB="$OEM_HMI_ROOT/lib"

CC="${ARM_CC:-arm-linux-gnueabihf-gcc}"
CXX="${ARM_CXX:-arm-linux-gnueabihf-g++}"
GCCLIBDIR="$(dirname "$($CC -print-libgcc-file-name)")"
GCCINC="$GCCLIBDIR/include"

VERSION="$(tr -d ' \r\n' < "$ROOT/VERSION")"
BUILD="$ROOT/build"
DIST="$ROOT/dist"
PKG_NAME="bmw-drive-pro-v${VERSION}-armhf"
STAGE="$BUILD/$PKG_NAME"

echo "== 1. Verify Q2051B1R framework MD5 baseline =="
for lib in libAppFramework.A.so libCoreFramework.A.so; do
    expected="$(awk -v l="$lib" '$2 ~ l {print $1}' "$ROOT/install/frameworks.md5")"
    actual="$(md5sum "$OEM_HMI_LIB/$lib" | awk '{print $1}')"
    if [ "$actual" != "$expected" ]; then
        echo "FAIL: $OEM_HMI_LIB/$lib MD5=$actual expected=$expected" >&2
        exit 1
    fi
    echo "  OK  $lib ($actual)"
done

echo "== 2. Ensure compact font & X1 F49 assets are up to date =="
if [ ! -f "$ROOT/assets/dp_font.bin" ] || [ ! -f "$ROOT/assets/x1_f49_hero.rgba" ]; then
    python3 "$ROOT/tools/prep_assets.py"
fi
ls -lh "$ROOT/assets/dp_font.bin" "$ROOT/assets/x1_f49_hero.rgba"

echo "== 3. Compute traceable build ID =="
mkdir -p "$BUILD/obj" "$DIST"
BUILD_ID="$( (cd "$ROOT" && sha256sum VERSION src/* plugin/* install/frameworks.md5 assets/dp_font.bin assets/x1_f49_hero.rgba) | LC_ALL=C sort -k2 | sha256sum | awk '{print $1}' )"
echo "  BUILD_ID=$BUILD_ID"
printf '%s\n' "$BUILD_ID" > "$BUILD/build_id.txt"

UAPI_INC=""
if [ -d "/mnt/d/bmw/ENTRYNAV2_ANALYSIS/PHASE_25_NATIVE_VIRTUAL_PLATFORM/work/p32/src/third_party/uapi/include" ]; then
    UAPI_INC="-isystem /mnt/d/bmw/ENTRYNAV2_ANALYSIS/PHASE_25_NATIVE_VIRTUAL_PLATFORM/work/p32/src/third_party/uapi/include"
fi

COMMON_BASE="-march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard -fPIC -fvisibility=hidden \
 -fno-strict-aliasing -fno-stack-protector -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 \
 -Wall -Wextra -Wno-unused-parameter \
 -nostdinc -isystem $SYSROOT/usr/include -isystem $SYSROOT/usr/include/arm-linux-gnueabihf \
 $UAPI_INC -isystem $GCCINC -I$ROOT/src -DDP_BUILD_ID=\"$BUILD_ID\""

CFLAGS_O2="-O2 $COMMON_BASE -std=gnu99"
CFLAGS_O1="-O1 $COMMON_BASE -std=gnu99"
CXXFLAGS="-O2 $COMMON_BASE -std=gnu++98 -fno-exceptions -fno-rtti -fvisibility-inlines-hidden"

echo "== 4. Compile V1.0 C99 engine (telemetry, font, PNG, M-Tech renderer) =="
$CC $CFLAGS_O1 -c "$ROOT/src/dp_cds.c"       -o "$BUILD/obj/dp_cds.o"
$CC $CFLAGS_O2 -c "$ROOT/src/dp_font.c"      -o "$BUILD/obj/dp_font.o"
$CC $CFLAGS_O2 -c "$ROOT/src/dp_png.c"       -o "$BUILD/obj/dp_png.o"
$CC $CFLAGS_O2 -c "$ROOT/src/dp_ui_render.c" -o "$BUILD/obj/dp_ui_render.o"

echo "== 5. Compile V1.0 native RHMI plugin main =="
$CXX $CXXFLAGS -c "$ROOT/src/dp_plugin_main.cpp" -o "$BUILD/obj/dp_plugin_main.o"

OBJS="$BUILD/obj/dp_cds.o $BUILD/obj/dp_font.o $BUILD/obj/dp_png.o $BUILD/obj/dp_ui_render.o $BUILD/obj/dp_plugin_main.o"

ZLIB_FLAG="-l:libz.so.1"
if [ ! -e "$OEM_LIB/libz.so.1" ] && [ ! -e "$OEM_USR_LIB/libz.so.1" ]; then
    if [ -e "$OEM_LIB/libz.so.1.2.8" ]; then
        ZLIB_FLAG="-l:libz.so.1.2.8"
    elif [ -e "$OEM_USR_LIB/libz.so.1.2.8" ]; then
        ZLIB_FLAG="-l:libz.so.1.2.8"
    fi
fi

echo "== 6. Link libBMWDrivePro.so against Q2051B1R frameworks (-Wl,-z,defs) =="
if ! $CC -shared -nostdlib -o "$BUILD/libBMWDrivePro.so" $OBJS \
    -Wl,-soname,libBMWDrivePro.so \
    -L"$OEM_HMI_LIB" -L"$OEM_USR_LIB" -L"$OEM_LIB" \
    -L"$SYSROOT/usr/lib/arm-linux-gnueabihf" -L"$SYSROOT/lib/arm-linux-gnueabihf" \
    -Wl,-rpath-link,"$OEM_HMI_LIB:$OEM_USR_LIB:$OEM_LIB:$SYSROOT/usr/lib/arm-linux-gnueabihf:$SYSROOT/lib/arm-linux-gnueabihf" \
    -l:libAppFramework.A.so -l:libCoreFramework.A.so \
    $ZLIB_FLAG -l:libm.so.6 -l:libc.so.6 -l:librt.so.1 \
    -L"$GCCLIBDIR" -l:libgcc.a \
    -Wl,--allow-shlib-undefined -Wl,-z,defs; then
    echo "--- Diagnostic: matching Q2051B1R symbols in libAppFramework.A.so / libCoreFramework.A.so ---" >&2
    arm-linux-gnueabihf-nm -D "$OEM_HMI_LIB/libAppFramework.A.so" "$OEM_HMI_LIB/libCoreFramework.A.so" \
        | grep -E 'cdsAddPropertyChanged|cdsRemovePropertyChanged|updateModel.*Image|ImageC1|BufferStreamD1|triggerEvent' >&2 || true
    exit 1
fi

echo "== 7. Compile ARM32 QEMU loader test harness (glibc 2.15) =="
SYSCRT="$SYSROOT/usr/lib/arm-linux-gnueabihf"
SYSLIB="$SYSROOT/lib/arm-linux-gnueabihf"
$CC -x c -std=gnu99 -O2 -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard \
    -fno-stack-protector -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 \
    -nostdinc -isystem "$SYSROOT/usr/include" -isystem "$SYSROOT/usr/include/arm-linux-gnueabihf" \
    -isystem "$GCCINC" \
    -c "$ROOT/tools/test_plugin_load.cpp" -o "$BUILD/obj/test_plugin_load.o"

$CC -no-pie -nostdlib -o "$BUILD/test-plugin-load" \
    -Wl,-dynamic-linker,/lib/ld-linux-armhf.so.3 \
    "$SYSCRT/crt1.o" "$SYSCRT/crti.o" "$GCCLIBDIR/crtbegin.o" \
    "$BUILD/obj/test_plugin_load.o" \
    -L"$SYSCRT" -L"$SYSLIB" -Wl,-rpath-link,"$SYSCRT:$SYSLIB" \
    -l:libdl.so.2 -l:libc.so.6 -l:libc_nonshared.a -L"$GCCLIBDIR" -l:libgcc.a \
    "$GCCLIBDIR/crtend.o" "$SYSCRT/crtn.o"

echo "== 8. Stage installable tar package =="
rm -rf "$STAGE"
mkdir -p "$STAGE/opt/hmi/data/ro/Plugins/BMWDrivePro/assets"
cp "$ROOT/VERSION" "$STAGE/VERSION"
cp "$ROOT/LICENSE" "$STAGE/LICENSE"
cp "$ROOT/install/frameworks.md5" "$STAGE/frameworks.md5"
cp "$ROOT/install/setup.sh" "$STAGE/setup.sh"
cp "$ROOT/plugin/BMWDrivePro.manifest" "$STAGE/opt/hmi/data/ro/Plugins/BMWDrivePro/"
cp "$ROOT/plugin/BMWDrivePro.xml"      "$STAGE/opt/hmi/data/ro/Plugins/BMWDrivePro/"
cp "$BUILD/libBMWDrivePro.so"          "$STAGE/opt/hmi/data/ro/Plugins/BMWDrivePro/"
cp "$ROOT/assets/dp_font.bin"          "$STAGE/opt/hmi/data/ro/Plugins/BMWDrivePro/assets/"
cp "$ROOT/assets/x1_f49_hero.rgba"     "$STAGE/opt/hmi/data/ro/Plugins/BMWDrivePro/assets/"
chmod 755 "$STAGE/setup.sh" "$STAGE/opt/hmi/data/ro/Plugins/BMWDrivePro/libBMWDrivePro.so"

( cd "$STAGE" && md5sum VERSION LICENSE frameworks.md5 setup.sh \
    opt/hmi/data/ro/Plugins/BMWDrivePro/BMWDrivePro.manifest \
    opt/hmi/data/ro/Plugins/BMWDrivePro/BMWDrivePro.xml \
    opt/hmi/data/ro/Plugins/BMWDrivePro/libBMWDrivePro.so \
    opt/hmi/data/ro/Plugins/BMWDrivePro/assets/dp_font.bin \
    opt/hmi/data/ro/Plugins/BMWDrivePro/assets/x1_f49_hero.rgba > MD5SUMS )

tar -cf "$DIST/${PKG_NAME}.tar" -C "$BUILD" "$PKG_NAME"
sha256sum "$BUILD/libBMWDrivePro.so" "$DIST/${PKG_NAME}.tar" > "$DIST/SHA256SUMS.txt"

echo ""
echo "[BUILD OK]"
ls -lh "$BUILD/libBMWDrivePro.so" "$DIST/${PKG_NAME}.tar"
echo "Next: bash tools/verify_arm.sh"
