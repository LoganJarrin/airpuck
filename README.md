# AirPuck

[![host tests](https://github.com/LoganJarrin/airpuck/actions/workflows/host-tests.yml/badge.svg)](https://github.com/LoganJarrin/airpuck/actions/workflows/host-tests.yml)

![AirPuck circuit board, component side](docs/images/board-perspective.png)

A battery-powered indoor air-quality monitor in a 76 mm desktop puck: CO2, temperature,
humidity, air pressure and PM2.5 on an e-paper display, reported over Bluetooth LE and Wi-Fi,
charged over USB-C. The temperature sensor sits on a slotted arm of the board in its own vented
chamber, and a second precise thermometer measures the heat that still reaches it, so the
reading is corrected for the electronics' own warmth instead of with a fixed guess. This
repository takes it from specification to an order-ready JLCPCB package, a printable enclosure
and firmware.

| | |
| --- | --- |
| Sensors | Sensirion SCD41 (CO2), SHT45 (T/RH), SPS30 (PM2.5); Infineon DPS368 (pressure); TI TMP117 (board-temperature reference) |
| Display | Good Display GDEY0154D67, 1.54" 200×200 e-paper |
| Radio / MCU | ESP32-C6-MINI-1 (Wi-Fi 6, BLE 5, PCB antenna) |
| Power | USB-C, BQ24074 power-path charger, 1S LiPo (603450), runs with or without battery |
| Board | Ø70 mm, 4 layers, assembled by JLCPCB (two-sided) |
| Enclosure | Ø76 × 30 mm, three FDM-printed parts |

## Where things are

| Path | Contents |
| --- | --- |
| `docs/specification.md` | requirements, architecture, power budget |
| `docs/board-viewer.html` | **open this to look at the board**: layers, both sides, zoom, pin-1 marks, renders, schematic (no KiCad needed) |
| `docs/design-notes.md` | design rationale, verification status, what is fixed in copper and what can be adjusted later |
| `docs/assembly.md` | parts to buy, printing, assembly, bring-up checklist |
| `hw/` | KiCad project (`airpuck.kicad_pro/.kicad_sch/.kicad_pcb`), project-local libraries in `hw/lib/` |
| `hw/gen/` | the scripts that generate schematic, board, routing and manufacturing files |
| `hw-kicad10/` | the same schematic and board saved for the released KiCad 10.0 app |
| `mfg/` | **JLCPCB order package** (Gerbers, BOM, placement) and `mfg/README.md` with the order settings |
| `mech/` | enclosure model (`enclosure.py`), STL files and previews in `mech/out/` |
| `fw/` | ESP-IDF firmware, host unit tests, prebuilt image in `fw/dist/` |
| `tools/` | library fetcher, JLCPCB stock lookup, font and 3D-model generators, board-viewer generator (`make_viewer.py`) |
| `ref/README.md` | the datasheets the design was checked against (not redistributed) |
| `LICENSE`, `LICENSES/` | which licence covers which folder, and the licence texts |

## What you need to do

1. **Order the board, once:** follow `mfg/README.md` (upload three files, pick the listed options,
   assemble at least two boards, and check part orientation in the placement preview against the
   pin-1 marks in `docs/board-viewer.html`).
2. **Buy the plug-in parts** listed in `docs/assembly.md` (display, SPS30 + cable, battery, screws).
3. **Print** the three STL files in `mech/out/`.
4. **Assemble, flash and check** with `docs/assembly.md`. Two things need a meter before first
   power: battery plug polarity and the PM sensor cable.

## Toolchain

Everything was generated headless on macOS; nothing depends on an installed KiCad. The order
files, STL files and firmware image are in the repository, so none of this is needed just to
build one. To change the design:

```bash
python3 -m venv .venv && .venv/bin/pip install -r requirements.txt
.venv/bin/python tools/fetch_libs.py     # KiCad symbols, footprints and 3D models used by the board
tools/install_router.sh                  # autorouter, only to re-route the board
tools/build_firmware.sh install          # ESP-IDF, only to rebuild the firmware
```


| Tool | Where | Size |
| --- | --- | --- |
| `kicode` (KiCad 10.99 `kicad-cli` + IPC API client), Pillow, pypdf, manifold3d | `.venv/` | 0.4 GB |
| KiCad symbols, footprints, 3D models for the parts used | `hw/lib/` | 2 MB |
| Freerouting 2.5 + a Java 25 runtime (autorouter) | `tools/router/` | 0.25 GB |
| ESP-IDF 5.5.6 + RISC-V toolchain (firmware build only) | `tools/esp/` | 2.9 GB — **removed after the build**; `tools/build_firmware.sh install` brings it back |

`tools/router/` is only needed to re-route the board and can be deleted too;
`docs/design-notes.md` lists the commands that recreate everything.

## What it looks like

| Component side | Display side | Enclosure |
| --- | --- | --- |
| ![component side](docs/images/board-component-side.png) | ![display side](docs/images/board-display-side.png) | ![enclosure section](docs/images/enclosure-section.png) |

The e-paper screens, as drawn by the firmware:

![screen layouts](docs/images/screens.png)

The schematic (full resolution in `mfg/airpuck-revB-schematic.pdf`):

![schematic](docs/images/schematic.png)

For an interactive view of the board, with layers, both sides, zoom and a part finder, open
`docs/board-viewer.html` in a browser.

## Status

| Check | Result |
| --- | --- |
| Schematic ERC | 0 errors, 0 warnings |
| Board DRC incl. schematic parity | 0 errors; 36 warnings: thin ground-pour slivers (checked: no pad depends on one) and silkscreen near the edge |
| JLCPCB stock, all 41 BOM lines (2026-11-27) | in stock; parts about $40 per board |
| Enclosure fit check against board, sensors, battery, display | 0 clashes |
| Firmware | builds for ESP32-C6 with no warnings (ESP-IDF 5.5.6); 462 host unit checks pass |
| Firmware review | independent read against the datasheets; all findings fixed (see `docs/design-notes.md`) |


`docs/design-notes.md` has the verification table and separates what is fixed once the board is ordered from what can still
be corrected afterwards. Sensor accuracy and other uses are in `docs/specification.md`, sections 7 and 8.

## Licence

AirPuck is open hardware. The board, enclosure and order files are under the CERN Open Hardware
Licence v2, strongly reciprocal (CERN-OHL-S-2.0): you may build, sell and modify it, and if you
distribute a modified design you publish your changes under the same licence. The firmware and
scripts are under the MIT licence, and the documentation under CC BY 4.0. `LICENSE` lists which
folders fall under which licence, and the full texts are in `LICENSES/`.

The manufacturers' datasheets are not included; `ref/README.md` lists them.

## Contributing

Bug reports, measurements and design changes are welcome; see `CONTRIBUTING.md`.

