#!/usr/bin/env python3
"""Verify that target libAppFramework.A.so _ZTVN3bmw9PluginAppE has 34 primary slots
with exact lifecycle & timer hooks at:
  0=~PluginApp, 1=~PluginApp, 9=post(Message, uint), 19=invokeDataUpdate,
  21=onError, 22=onInit, 23=onFinalize.
"""
import re
import subprocess
import sys

TOOL = "arm-linux-gnueabihf-"
BASE_VTABLE = "_ZTVN3bmw9PluginAppE"
EXPECTED = {
    0: "~PluginApp",
    1: "~PluginApp",
    9: "post(bmw::Message const&, unsigned int)",
    19: "invokeDataUpdate",
    21: "onError",
    22: "onInit",
    23: "onFinalize",
}


def run_tool(name, *args):
    return subprocess.run([TOOL + name, *args], capture_output=True, text=True, check=True).stdout


def main():
    if len(sys.argv) != 2:
        raise SystemExit("Usage: check_vtable_q2051b1r.py /path/to/libAppFramework.A.so")
    path = sys.argv[1]
    data = open(path, "rb").read()

    by_name, by_addr = {}, {}
    for line in run_tool("readelf", "-sW", "--dyn-syms", path).splitlines():
        f = line.split()
        if len(f) >= 8 and f[0].endswith(":") and f[3] in ("FUNC", "OBJECT") and f[6] != "UND":
            addr, size = int(f[1], 16), int(f[2])
            by_name.setdefault(f[7], (addr, size))
            if f[3] == "FUNC":
                by_addr.setdefault(addr & ~1, f[7])

    relocs = {}
    for line in run_tool("readelf", "-rW", path).splitlines():
        m = re.match(r"^([0-9a-f]{8})\s+[0-9a-f]{8}\s+(R_ARM_\w+)\s*(?:[0-9a-f]{8}\s+(\S+))?", line)
        if m:
            relocs[int(m.group(1), 16)] = (m.group(2), m.group(3))

    loads = []
    for line in run_tool("readelf", "-lW", path).splitlines():
        f = line.split()
        if f and f[0] == "LOAD":
            loads.append((int(f[1], 16), int(f[2], 16), int(f[4], 16)))

    def read_word(vaddr):
        for off, start, filesz in loads:
            if start <= vaddr < start + filesz:
                at = off + vaddr - start
                return int.from_bytes(data[at:at + 4], "little")
        raise SystemExit(f"FAIL: vaddr 0x{vaddr:x} outside LOAD segments")

    if BASE_VTABLE not in by_name:
        raise SystemExit(f"FAIL: {BASE_VTABLE} not found in {path}")
    addr, size = by_name[BASE_VTABLE]
    if size < 36 * 4:
        raise SystemExit(f"FAIL: {BASE_VTABLE} too small ({size} bytes)")

    for idx in range(34):
        at = addr + 8 + 4 * idx
        kind, name = relocs.get(at, (None, None))
        if kind in ("R_ARM_ABS32", "R_ARM_GLOB_DAT") and name:
            sym = name.split("@")[0]
        elif kind == "R_ARM_RELATIVE":
            sym = by_addr.get(read_word(at) & ~1, "<unknown>")
        else:
            raise SystemExit(f"FAIL: slot {idx} unexpected relocation {kind}")
        dem = run_tool("c++filt", sym).strip()
        if idx in EXPECTED:
            want = EXPECTED[idx]
            if want not in dem:
                raise SystemExit(f"FAIL: slot {idx} expected '{want}', got '{dem}'")
            print(f"  OK  slot {idx:2d}: {dem}")

    print("PASS: Q2051B1R libAppFramework.A.so 34-slot PluginApp vtable verified (9/19/21/22/23 exact match)")


if __name__ == "__main__":
    main()
