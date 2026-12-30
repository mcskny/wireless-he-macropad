# Third-Party Components (`v2/`)

This project is licensed under [GPL-3.0-only](../LICENSE). The files listed below are third-party components or derivatives included in `v2/` and retain their own licenses and copyright notices. Where a file contains no license header, it is marked as **not stated in file**.

## Included in this repository

### 1. HIDAPI
- **Files:**
  - `v2/firmware/programlayici_s3/xiao_s3_programmer/testapp/hidapi.h`
  - `v2/firmware/programlayici_s3/xiao_s3_programmer/testapp/hidapi.c`
- **Upstream / Copyright (from file headers):** Alan Ott, Signal 11 Software (`Copyright 2009`, `Copyright 2010`), `http://github.com/signal11/hidapi`
- **License (from file headers):** Multi-licensed at the user's discretion under GNU GPL v3, a BSD-style license, or the original HIDAPI license (MIT/X11-compatible; text of `LICENSE-orig.txt` is embedded in the file headers).

### 2. Three.js
- **Files:**
  - `v2/firmware/ch585/sim/web/yerel-3d.js` (bundled `Three.js 0.186.1`)
  - Runtime CDN importmap references to `three@0.160.0` in `v2/studio/index.html`, `v2/firmware/ch585/sim/web/index.html`, `v2/firmware/ch585/sim/web/studio/index.html`, and `v2/firmware/ch585/sim/web/studio/lab.html`
- **Copyright (from `yerel-3d.js`):** `Copyright © 2010-2026 three.js authors` / `Copyright 2010-2026 Three.js Authors`
- **License (from `yerel-3d.js`):** MIT License (`SPDX-License-Identifier: MIT`; full MIT license text is included in the bundle).

### 3. cnlohr Programmer Code (`xiao_s3_programmer`)
- **Origin:** Adapted from `cnlohr/esp32s2-cookbook` and `cnlohr/ch32fun` (`funprog`) for Seeed XIAO ESP32-S3.
- **Files with license header:**
  - `v2/firmware/programlayici_s3/xiao_s3_programmer/main/bitbang_updi_esp32s2.h` — `Copyright 2024 Charles Lohr`, dual-licensed under **MIT/X11 or NewBSD** (user's choice).
- **Files without a license header:**
  - `v2/firmware/programlayici_s3/xiao_s3_programmer/main/main.c`
  - `v2/firmware/programlayici_s3/xiao_s3_programmer/main/programmer.c`
  - `v2/firmware/programlayici_s3/xiao_s3_programmer/main/advanced_usb_control.c`
  - `v2/firmware/programlayici_s3/xiao_s3_programmer/main/advanced_usb_control.h`
  - `v2/firmware/programlayici_s3/xiao_s3_programmer/main/bitbang_rvswdio_esp32s2.h`
  - `v2/firmware/programlayici_s3/xiao_s3_programmer/main/bitbang_rvswdio_esp32s3.h`
  - `v2/firmware/programlayici_s3/xiao_s3_programmer/main/funprog_config.h`
  - `v2/firmware/programlayici_s3/xiao_s3_programmer/main/funprog_port.h`
  - `v2/firmware/programlayici_s3/xiao_s3_programmer/main/pindefs.h`
  - `v2/firmware/programlayici_s3/xiao_s3_programmer/swadgeterm/swadgeterm.c`
  - `v2/firmware/programlayici_s3/xiao_s3_programmer/testapp/testapp.c`
  - `v2/firmware/programlayici_s3/xiao_s3_programmer/testapp_attiny416/updioprog.c`
  - `v2/firmware/programlayici_s3/xiao_s3_programmer/testapp_attiny416/avr_test.c`
  - `v2/firmware/programlayici_s3/xiao_s3_programmer/testapp_attiny416/attiny416.S`
  - `v2/firmware/programlayici_s3/xiao_s3_programmer/README.md`
  - **License:** not stated in the files. The upstream repositories `cnlohr/esp32s2-cookbook` and `cnlohr/ch32fun` are published under the MIT License.

### 4. Microchip AVR Device Header (`iotn416.h`)
- **File:** `v2/firmware/programlayici_s3/xiao_s3_programmer/testapp_attiny416/iotn416.h`
- **Copyright (from file header):** `Copyright (C) 2021, Microchip Technology Inc. and its subsidiaries ("Microchip")`
- **License (from file header):** Microchip 3-clause BSD-style license (full redistribution terms included in the file header, noting publication is not required when used in an embedded application).

### 5. KiCad Symbols, Footprints, and 3D Models (`kicad_lib` & CAD)
- **Files (LCSC / EasyEDA origin via `easyeda2kicad.py`):**
  - `v2/hardware/kicad_lib/ch585.kicad_sym` (`C42381469`)
  - `v2/hardware/kicad_lib/macropad.kicad_sym` (`C42381469`, `C712874`, `C7462229`, `C165948`, `C127620`)
  - `v2/hardware/kicad_lib/ch585.pretty/QFN-48_L5.0-W5.0-P0.35-TL-EP3.7-1.kicad_mod`
  - `v2/hardware/kicad_lib/macropad.pretty/*.kicad_mod` (`ANT-SMD_L3.1-W1.6`, `CRYSTAL-SMD_L2.0-W1.2`, `OSC-SMD_4P-L3.2-W2.5-CJ13-320001210A20`, `QFN-48_L5.0-W5.0-P0.35-TL-EP3.7-1`, `USB-C_SMD-TYPE-C-31-M-12_1`)
  - `v2/hardware/kicad_lib/ch585.3dshapes/*.{step,wrl}`
  - `v2/hardware/kicad_lib/macropad.3dshapes/*.{step,wrl}`
  - **Origin:** Generated from EasyEDA / LCSC component library entries using `https://github.com/uPesy/easyeda2kicad.py` (as recorded in the symbol/footprint headers and `v2/hardware/kicad_lib/parcalar.md`).
  - **License:** not stated in file.
- **Additional external 3D model:**
  - `v2/case/uygulama_modeli/SK6812_5050.step` — External STEP file (`SK6812.STEP`).
  - **License:** not stated in file.

## External dependencies (not included in this repository)

The following external projects are required for full firmware builds, flashing, or emulation, and are obtained separately under their own licenses:

- **openwch/ch585** (`https://github.com/openwch/ch585`) — WCH CH585 SDK (StdPeriphDriver, BLE library, startup/linker scripts)
- **WCH RISC-V GCC 12** (MounRiver Studio toolchain) — Cross-compiler for CH585M
- **cnlohr/ch32fun** (`https://github.com/cnlohr/ch32fun`) — `minichlink` host programmer utility
- **cnlohr/esp32s2-cookbook** (`https://github.com/cnlohr/esp32s2-cookbook`) — Upstream reference for the ESP32-S3 programmer
- **mcskny/ch585-emulator** (`https://github.com/mcskny/ch585-emulator`) — Rust `ch585-core` emulator crate referenced by `v2/firmware/ch585/sim/Cargo.toml` and `sim_wasm/Cargo.toml`
