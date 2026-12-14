#!/bin/sh
# car_readonly_probe.sh — 100% READ-ONLY pre-flight probe on BMW X1 F49 HU_ENTRYNAV2 over SSH.
# Writes NOTHING to the vehicle. Run before uploading or installing BMW DRIVE PRO V1.0.

echo "=== 1. Firmware & kernel ==="
cat /etc/version 2>/dev/null || true
uname -a

echo "=== 2. Mounts & free space on / and /var/local ==="
grep -E ' / | /var/local ' /proc/mounts
df -h / /var/local

echo "=== 3. Framework MD5 baseline (expect Q2051B1R Build 51) ==="
md5sum /opt/hmi/lib/libAppFramework.A.so /opt/hmi/lib/libCoreFramework.A.so
echo "  expected AppFramework : dc4bb1feb7ec85d629884e9adb0e1b6e"
echo "  expected CoreFramework: ee1a0a3c3a318df8a1f26a6572746d19"

echo "=== 4. Target zlib check ==="
ls -la /lib/libz.so* /usr/lib/libz.so* 2>/dev/null || true

echo "=== 5. Existing /opt/hmi/data/ro/Plugins ==="
ls -la /opt/hmi/data/ro/Plugins 2>/dev/null || echo "  (Plugins directory does not exist yet)"
if [ -d /opt/hmi/data/ro/Plugins ]; then
    grep -rn '<id>' /opt/hmi/data/ro/Plugins/*/*.manifest 2>/dev/null || true
fi

echo "=== 6. HmiMain3D running state ==="
ps | grep -i HmiMain3D | grep -v grep || true

echo "=== PROBE COMPLETE (0 bytes written) ==="
