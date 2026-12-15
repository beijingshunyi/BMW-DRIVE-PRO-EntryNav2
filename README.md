<div align="center">

# BMW DRIVE PRO (V1.1.3 Full Edition)

**Native iDrive 6 (HU_ENTRYNAV2 / EntryEVO) Performance Cockpit & Telemetry Plugin**

*ARMv7 Hard-Float · Linux 3.12 · Q2051B1R Build 51 · Pure Read-Only BMW CDS Telemetry · Real-Vehicle Verified*

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/Head%20Unit-HU__ENTRYNAV2%20(ID6)-00A8FF.svg)](#compatibility)
[![Status](https://img.shields.io/badge/Real%20Car-Verified%20on%20X1%20F49-1CE38C.svg)](#real-vehicle-verification)
[![Safety](https://img.shields.io/badge/Bus%20Access-Strict%20Read--Only%20CDS-1CE38C.svg)](#safety-architecture)

</div>

---

## Overview

**BMW DRIVE PRO** is an original native RHMI `PluginApp` built and **real-vehicle verified** on a **2021 BMW X1 F49 (`HU_ENTRYNAV2` / EntryEVO / iDrive 6, firmware `Q2051B1R` Build 51)**.

It mounts cleanly under **My Vehicle (`VehicleInformation`) → `BMW DRIVE PRO`**, renders a daylight-readable **`1240×462`** M-Tech Carbon UI natively in C99 (exact fit for EntryNav2's ~1250×470 RHMI viewport with zero edge clipping), supports **direct iDrive knob & touch tab switching across all 7 pages**, provides **full native Simplified Chinese `OPTION` menus**, and reads **29 read-only BMW CDS signals** with zero firewall edits, zero OEM binary modifications, and zero CAN/DME write messages.

### UI Previews (Real `1240×462` Daylight Big-Font Renderer Output)

| Engine Powertrain (`动力总成`) | Track Mode (`赛道竞技`) |
| :---: | :---: |
| ![Engine](preview/01_engine.png) | ![Track](preview/02_track.png) |

| Launch & Drag Timer (`弹射测速`) | Interactive Vehicle Showcase (`爱车互动`) |
| :---: | :---: |
| ![Drag](preview/03_drag.png) | ![Vehicle](preview/04_vehicle_x1_f49.png) |

| Carbon Scale Gauges (`碳纤数据`) | Live Telemetry Curves (`实时曲线`) |
| :---: | :---: |
| ![Carbon](preview/05_carbon.png) | ![Curves](preview/06_curves.png) |

| Diagnostics & Driving Style (`诊断评分`) | Auto Night Amber (`夜间大灯护眼`) |
| :---: | :---: |
| ![Diag](preview/07_diagnostics_style.png) | ![Night Amber](preview/08_theme_night_amber.png) |

| M4 CSL Crimson Theme (`CSL 烈焰红`) | EntryNav2 SSH Root Access (`xse-j6-apn-entryevo`) |
| :---: | :---: |
| ![CSL Red](preview/09_theme_csl_red.png) | ![EntryNav2 SSH](docs/ssh_entryevo.png) |

---

## Real-Vehicle Verification (`V1.1.3`)

Verified live on a 2021 BMW X1 F49 (`xse-j6-apn-entryevo`, Linux `3.12.25-FR21.0`, `Q2051B1R` Build 51):
- Atomic install via `setup.sh install` passed all pre-flight checks (`libAppFramework.A.so` / `libCoreFramework.A.so` exact MD5 match, `ld-linux-armhf.so.3` `LD_BIND_NOW=yes` 100% resolved, `/` automatically remounted `ro`).
- All **10 live CDS sensor groups** confirmed online in-vehicle (4,986+ live packets received: RPM, speed, gear, torque, oil/coolant/evaporator/exterior temps, 3-axis G-force, throttle/brake pedals, headlights/doors/sunroof/DSC, GPS altitude & compass heading, fuel/range/consumption/12V battery).
- Native iDrive knob rotation & click switches all 7 top tabs seamlessly via transparent RHMI overlay buttons (`id 151..157`); full Simplified Chinese `OPTION` menus for themes, auto night amber, shift-light RPM threshold, live/demo toggle, and peak/drag reset.
- Cached static backdrop + squared-radius arc culling + smooth needle easing for fluid real-car animation while preserving `>= 25 ms` UI headroom for `HmiMain3D`.

### Changelog Highlights
- **`V1.1.3`**: Added smooth needle/bar easing, squared-radius arc culling (~88% pixel early-reject), static backdrop cache, adaptive high-FPS pacing (`75 ms` target / `>= 25 ms` headroom), and `50 ms` high-freq CDS subscription rate.
- **`V1.1.2`**: Converted all `OPTION` and submenu entries (`hmiState 101..103`) to native UTF-16 Simplified Chinese (`raDataModel 400..425`).
- **`V1.1.1`**: Exact `1240×462` refit matching EntryNav2's 1250 px real viewport (zero right-edge clipping) + parked driving-style label polish.
- **`V1.1.0`**: Fixed EntryNav2 `sensors.PDCStatus == 2` (standby/off) render freeze, added 7 direct iDrive knob/touch transparent tab buttons, upgraded to daylight-readable big-font layout.

---

## Features

1. **Engine Powertrain (`动力总成`)**: 3 big anti-aliased glowing cyber dials (RPM, Speed + Gear, Torque + derived Power kW), self-learning Engine Load %, oil/coolant temps, throttle, average fuel, and 12V battery.
2. **Track Mode (`赛道竞技`)**: 36-segment slanted M shift-light bar with configurable flash threshold (`5500 / 6000 / 6500 / 7000 RPM`), 16-point G-force comet trail radar with peak markers, and live dual Throttle + Brake pedal bars.
3. **Drag & Performance Timer (`弹射测速`)**: Auto-armed standing-start `0–60` / `0–100 km/h`, auto-triggered rolling `60–100` / `80–120 km/h`, `100–0 km/h` braking estimator, and persistent personal-best leaderboard saved across power cycles.
4. **Interactive Vehicle & Warm-Up Guard (`爱车互动`)**: Real-time lighting/body status pills (headlights, turn signals, brake, doors, trunk, sunroof, parking brake, DSC), SUV GPS altitude & compass heading, and an 80 °C oil warm-up guard.
5. **Carbon Scale (`碳纤数据`)**: Horizontal graduated M scale bars with redline markers.
6. **Live Curves (`实时曲线`)**: 4-channel rolling oscilloscope (RPM, Speed, Torque, Oil Temp).
7. **Diagnostics & Driving Style (`诊断评分`)**: Live CDS packet/signal monitor + OEM `driving.drivingStyle` rating (`accelerate / brake / shift`) with driver title.
8. **4 M-Tech Themes + Auto Night Amber**: M Cyber Blue, M4 CSL Red, Alpina Emerald, and BMW Classic Night Amber (auto-engages when headlights turn on; toggleable in `OPTION`).

---

## Safety Architecture

> **Disclaimer**: Experimental software for owner research & educational use. Install only while parked (`P`), ignition on, at your own risk.

- **Zero OEM Binary Edits**: Never modifies `HmiMain3D`, firewall rules, vehicle coding, or any factory file.
- **Strict Read-Only Telemetry**: Subscribes only to read-only BMW CDS properties; sends zero CAN/UDS write traffic.
- **OEM Safety Preemption**: Rendering pauses immediately when `HmiMain3D` hides state 100 (`visible=0`) on `BACK`, reverse camera, PDC, or incoming calls.
- **Dual Anti-Bootloop Protection**:
  - Manual kill switch: `/var/local/data/BMWDrivePro/app.disable` (`setup.sh disable`, no `/` remount needed).
  - Automatic circuit breaker: 3 starts within 120 seconds automatically writes `app.disable` and skips loading.
- **100% Reversible**: Atomic directory swap under `/opt/hmi/data/ro/Plugins/BMWDrivePro` with immediate remount back to `ro`, and clean `setup.sh uninstall --purge`.

---

## Compatibility

- **Head Unit**: BMW `HU_ENTRYNAV2` (EntryEVO / iDrive 6, ARMv7 hard-float, Linux 3.12, glibc 2.15)
- **Verified Framework Baseline (`Q2051B1R` Build 51)**:
  - `libAppFramework.A.so` MD5: `dc4bb1feb7ec85d629884e9adb0e1b6e`
  - `libCoreFramework.A.so` MD5: `ee1a0a3c3a318df8a1f26a6572746d19`
- `setup.sh check` refuses to install unless your head unit's framework libraries match byte-for-byte and pass `ld-linux-armhf.so.3` `LD_BIND_NOW=yes` verification.

---

## Build & Verify (Offline ARMv7 + QEMU)

Requires an ARMv7 hard-float cross-compiler (`arm-linux-gnueabihf-gcc/g++`), a `glibc 2.15` ARM sysroot, Python 3 + Pillow, `qemu-arm`, and your own vehicle's `libAppFramework.A.so` / `libCoreFramework.A.so` backup (OEM binaries are **not** included in this repository).

```bash
# 1. Generate local font & render 1240x462 previews on host
bash tools/render_preview.sh

# 2. Cross-compile libBMWDrivePro.so & stage installable .tar archive
bash tools/build_arm.sh

# 3. Run all 7 offline ABI, vtable & QEMU dlopen(RTLD_NOW) gates
bash tools/verify_arm.sh
```

---

## Installation (Parked, Ignition On, SSH root)

```sh
# 1. Upload archive & read-only probe to /tmp (writes nothing to /)
scp dist/bmw-drive-pro-v1.1.3-armhf.tar root@169.254.1.0:/tmp/
scp tools/car_readonly_probe.sh root@169.254.1.0:/tmp/

# 2. On head unit: read-only probe + pre-flight check (0 writes)
sh /tmp/car_readonly_probe.sh
tar -xf /tmp/bmw-drive-pro-v1.1.3-armhf.tar -C /tmp
sh /tmp/bmw-drive-pro-v1.1.3-armhf/setup.sh check

# 3. Atomic install (only if every check prints ok)
sh /tmp/bmw-drive-pro-v1.1.3-armhf/setup.sh install

# 4. Restart head unit (sync && /sbin/reboot, or hold volume knob ~35s) -> My Vehicle -> BMW DRIVE PRO
```

### Maintenance & Removal
```sh
sh /opt/hmi/data/ro/Plugins/BMWDrivePro/setup.sh status
sh /opt/hmi/data/ro/Plugins/BMWDrivePro/setup.sh tidy
sh /opt/hmi/data/ro/Plugins/BMWDrivePro/setup.sh disable
sh /opt/hmi/data/ro/Plugins/BMWDrivePro/setup.sh uninstall --purge
```

---

## License & Acknowledgments

Released under the **MIT License** (see [LICENSE](LICENSE)).  
Atomic installer patterns (`setup.sh`), vtable verification approach, and EntryNav2 ABI references gratefully acknowledge the MIT-licensed [EntryNav-Apps](https://github.com/CallMeLewis/EntryNav-Apps) project.
