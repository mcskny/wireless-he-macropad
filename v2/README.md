# Wireless HE Macropad v2 (CH585M)

> **Warning:** Rev 2.1 has never been manufactured or tested on hardware. Build at your own risk.

v2 moves both the 12-key Hall-effect macropad and the USB dongle to the **WCH CH585M** (RISC-V, USB 2.0 High-Speed, 2.4 GHz radio, BLE 5.4). Analog DRV5055 Hall sensors connect directly to the MCU's internal ADC, fixed-point Hall processing runs on the keyboard, a per-key KTM1301TA TMR sensor handles wake-up while the analog rail is powered off, and a BQ25300 + DW01A circuit handles 18650 charging and protection.

All firmware verification so far comes from host C unit tests, browser Studio unit tests, and a CH585 board simulator (`ch585-core`). No physical Rev 2.1 PCB has been built or measured yet.

Internal documentation, bring-up guides, case reports, and most source comments under `v2/` are written in **Turkish**.

## Repository layout

| Path | Contents |
|---|---|
| [`hardware/kicad_v2/`](hardware/kicad_v2/) | Rev 2.1 keyboard + dongle schematic and 4-layer PCB (KiCad) |
| [`hardware/kicad_lib/`](hardware/kicad_lib/) | Custom symbols, footprints, 3D models, and BOM helper scripts |
| [`hardware/production/`](hardware/production/) | Gerbers, BOM, CPL, stencils, and assembly package (`dizgici/`) |
| [`hardware/ktm_deney_4x4/`](hardware/ktm_deney_4x4/) | 4×4 KTM1301TA wake-up sensor placement test board |
| [`hardware/sarj_1p5a/`](hardware/sarj_1p5a/) | Standalone 1.5 A charger experiment board (unrouted layout for Rev 2.2) |
| [`firmware/ch585/`](firmware/ch585/) | CH585M keyboard, dongle, and 8 KB USB HS IAP bootloader firmware, `hall_core`, `protocol`, host C tests, Rust board simulator (`sim/`), and WASM build (`sim_wasm/`) |
| [`firmware/programlayici_s3/`](firmware/programlayici_s3/) | Seeed XIAO ESP32-S3 2-wire RVSWD programmer adaptation (`funprog`) |
| [`firmware/ktm_deney_4x4/`](firmware/ktm_deney_4x4/) | ESP32-S3 measurement firmware and web logger for the 4×4 KTM test board |
| [`studio/`](studio/) | Browser-based Wireless HE Studio (plain HTML + ES modules; WebHID, Web Serial, Web Bluetooth, 3D view, unit tests) |
| [`case/`](case/) | Final 3D-printable enclosure and 1.5 mm aluminium switch plate (`fable/`), laser-cut foam DXFs (`kopuk/`), board geometry (`kart/`, `fusion_paketi/`), and Studio 3D model scripts (`uygulama_modeli/`) |
| [`docs/`](docs/) | Bring-up guide (`bringup/ILK_ACILIS.md`), digital twin plan, KTM placement scan, and PCB renders (in Turkish) |
| [`THIRD_PARTY.md`](THIRD_PARTY.md) | Third-party code and model attribution |

## External dependencies

These are not bundled in the repository and must be installed separately when building firmware, flashing hardware, or running the board simulator:

- **openwch/ch585 SDK** ([`github.com/openwch/ch585`](https://github.com/openwch/ch585)) — place under `v2/firmware/ch585/sdk/` (`sdk/EVT/EXAM/...`) to compile CH585M firmware.
- **WCH GCC 12** (MounRiver Studio RISC-V toolchain, `riscv-wch-elf-gcc`) — expected at `~/.local/wch-toolchain/gcc12/bin` by default, or override with `TOOLCHAIN=/path/to/bin`.
- **cnlohr/ch32fun** ([`github.com/cnlohr/ch32fun`](https://github.com/cnlohr/ch32fun)) — `minichlink` host tool for flashing over 2-wire RVSWD (`-C funprog`).
- **cnlohr/esp32s2-cookbook** ([`github.com/cnlohr/esp32s2-cookbook`](https://github.com/cnlohr/esp32s2-cookbook)) — upstream reference for `firmware/programlayici_s3/xiao_s3_programmer` (built with ESP-IDF 6.1).
- **mcskny/ch585-emulator** ([`github.com/mcskny/ch585-emulator`](https://github.com/mcskny/ch585-emulator)) — Rust `ch585-core` crate pulled by Cargo for `firmware/ch585/sim/` and `sim_wasm/`.

## Build and test

### Host unit tests (no SDK or cross-compiler needed)

```sh
make -C v2/firmware/ch585/hall_core/tests test CC=clang
make -C v2/firmware/ch585/protocol/tests test CC=clang
make -C v2/firmware/ch585/tests test CC=clang
```

### Web Studio tests and local server

```sh
node --test v2/studio/test/*.mjs
python3 -m http.server 8000 --directory v2/studio
```

Open `http://localhost:8000` in Chrome or Edge (WebHID / Web Serial / Web Bluetooth require `localhost` or HTTPS).

### CH585M firmware

Requires the `openwch/ch585` SDK in `v2/firmware/ch585/sdk/` and WCH GCC 12:

```sh
make -C v2/firmware/ch585 PROJE=klavye
make -C v2/firmware/ch585 PROJE=dongle
make -C v2/firmware/ch585 PROJE=bootloader
```

The simulator tests also need these variants (run inside `v2/firmware/ch585`):

```sh
make PROJE=klavye BOARD_REV=22 OUT=build/klavye22
make PROJE=klavye BOARD_BLE_ENABLE=1 OUT=build/klavye_ble
make PROJE=klavye BOARD_RF_ENABLE=1 OUT=build/klavye_rf
make PROJE=klavye BOARD_BLE_ENABLE=1 BOARD_RF_ENABLE=1 OUT=build/klavye_ble_rf
make PROJE=dongle DONGLE_RF_ENABLE=1 DONGLE_STUDIO_BRIDGE_ENABLE=1 OUT=build/dongle_rf
```

### Board simulator

Requires Rust, `mcskny/ch585-emulator` (fetched via Cargo), and compiled firmware ELF images under `v2/firmware/ch585/build/`:

```sh
cargo test --release --manifest-path v2/firmware/ch585/sim/Cargo.toml -- --test-threads=1
cargo run --release --manifest-path v2/firmware/ch585/sim/Cargo.toml --bin canli -- --rev 21 --port 8775
```

Note: large 3D board assets (`kart.glb` and the offline `yerel-model.js` bundle) are omitted from this repository to keep its size small; the live web simulator uses `kart_hafif.glb`.

## Known limitations

- Deep sleep does not work while connected wirelessly.
- 2.4 GHz radio packets are not encrypted yet.
- Power draw, wireless range, and end-to-end latency have not been measured on hardware.
- The LiPo/18650 charging and protection circuit has not been tested on a real board (BQ25300 charge current is set via `R29 = 53.6 kΩ` to ~0.75 A; `TH1` thermistor is DNP, so there is no automatic battery temperature cutoff).

## License

[GPL-3.0-only](../LICENSE). Third-party components keep their own licenses; see [`THIRD_PARTY.md`](THIRD_PARTY.md).
