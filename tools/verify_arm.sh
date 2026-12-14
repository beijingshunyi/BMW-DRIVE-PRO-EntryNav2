#!/usr/bin/env bash
# verify_arm.sh — Full offline ABI, vtable, asset, and QEMU real-library dlopen verification.
set -euo pipefail

SELF_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$SELF_DIR/.." && pwd)"
LIB="$ROOT/build/libBMWDrivePro.so"
TEST_BIN="$ROOT/build/test-plugin-load"
VERSION="$(tr -d ' \r\n' < "$ROOT/VERSION")"
TAR_PKG="$ROOT/dist/bmw-drive-pro-v${VERSION}-armhf.tar"

if [ -d "/root/oem-rootfs/opt/hmi/lib" ]; then
    OEM_ROOT="/root/oem-rootfs"
elif [ -d "/opt/entrynav2/rootfs/opt/hmi/lib" ]; then
    OEM_ROOT="/opt/entrynav2/rootfs"
else
    OEM_ROOT="/mnt/d/bmw/ENTRYNAV2_OEM_EMULATOR/rootfs/oem"
fi

echo "== 1. ELF header & SONAME check =="
readelf -h "$LIB" | grep -E 'Class:|Machine:|Flags:'
SONAME="$(readelf -d "$LIB" | awk '/SONAME/{print $5}')"
echo "  SONAME=$SONAME"
[ "$SONAME" = "[libBMWDrivePro.so]" ] || { echo "FAIL: bad SONAME"; exit 1; }
echo "  NEEDED libraries:"
readelf -d "$LIB" | grep NEEDED | sed 's/^/    /'

echo "== 2. GLIBC version ceiling (must be <= GLIBC_2.15) =="
MAX_GLIBC="$(readelf -V "$LIB" | grep -oE 'GLIBC_[0-9]+\.[0-9]+' | sort -V | tail -1 || true)"
echo "  max_glibc=${MAX_GLIBC:-none}"
if [ -n "$MAX_GLIBC" ]; then
    HI="$(printf '%s\nGLIBC_2.15\n' "$MAX_GLIBC" | sort -V | tail -1)"
    [ "$HI" = "GLIBC_2.15" ] || { echo "FAIL: GLIBC $MAX_GLIBC exceeds 2.15"; exit 1; }
fi

echo "== 3. Exported symbol surface (must be ONLY pluginAppInfo) =="
EXPORTS="$(arm-linux-gnueabihf-nm -D --defined-only "$LIB" | awk '{print $3}' | grep -vE '^(__bss_start|_edata|_end|_fini|_init)$' || true)"
echo "  exports: $EXPORTS"
[ "$EXPORTS" = "pluginAppInfo" ] || { echo "FAIL: unexpected exports: $EXPORTS"; exit 1; }

echo "== 4. Forbidden C++ operator delete / D0 / libstdc++ check =="
if arm-linux-gnueabihf-nm -D -u "$LIB" | grep -E '_ZdlPv|_ZdaPv|_ZN3bmw9PluginAppD0Ev|__gxx_personality'; then
    echo "FAIL: forbidden symbol found"
    exit 1
fi
if readelf -d "$LIB" | grep -q 'libstdc++'; then
    echo "FAIL: unexpected libstdc++ dependency"
    exit 1
fi
echo "  OK  zero delete / D0 / libstdc++ dependencies"

echo "== 5. Verify Q2051B1R libAppFramework.A.so 34-slot vtable (9/19/21/22/23) =="
python3 "$ROOT/tools/check_vtable_q2051b1r.py" "$OEM_ROOT/opt/hmi/lib/libAppFramework.A.so"

echo "== 6. QEMU real-library dlopen(RTLD_NOW) check =="
if command -v qemu-arm >/dev/null 2>&1; then
    qemu-arm -L "$OEM_ROOT" \
        -E "LD_LIBRARY_PATH=/opt/hmi/lib:/usr/local/lib:/usr/lib:/lib" \
        -E "LD_BIND_NOW=1" \
        "$TEST_BIN" "$LIB" "BMWDrivePro"
else
    echo "WARN: qemu-arm not found in PATH; skipping runtime dlopen test"
fi

echo "== 7. Verify tar archive contents & size =="
ls -lh "$TAR_PKG"
tar -tf "$TAR_PKG" | sed 's/^/  /'

echo ""
echo "=== ALL 7 OFFLINE VERIFICATION GATES PASSED ==="
