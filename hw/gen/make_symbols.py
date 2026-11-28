#!/usr/bin/env python3
"""Generate the project-specific schematic symbols (library nickname: airpuck).

Parts that KiCad's stock libraries do not carry, or where a symbol with signal
names reads better than a generic connector:

  RT9080-33GJ5        3.3 V / 600 mA / 2 uA-Iq LDO (TSOT-23-5)
  TPS61023            5 V boost with true output disconnect (SOT-563)
  EPD_FPC24           24-way FPC socket wired for the GDEY0154D67 e-paper tail
  BATT_PH2            JST-PH battery header
  SPS30_ZH5           JST-ZH header for the Sensirion SPS30 cable
  Fiducial            assembly fiducial

Pin numbers on EPD_FPC24 are *connector pad* numbers. The panel tail folds
through the board slot and enters the socket from the component side, which
reverses the order: panel pin n sits on socket pad 25-n (see docs/design-notes.md).
"""
from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path

OUT = Path(__file__).resolve().parents[1] / "lib" / "symbols" / "airpuck.kicad_symdir"
PITCH = 2.54

# Panel signal names in panel-pin order 1..24 (GDEY0154D67 datasheet, section 5).
EPD_PANEL_PINS = [
    "NC", "GDR", "RESE", "NC", "VSH2", "TSCL", "TSDA", "BS1", "BUSY", "RES#", "D/C#", "CS#",
    "SCL", "SDA", "VDDIO", "VCI", "VSS", "VDD", "VPP", "VSH1", "VGH", "VSL", "VGL", "VCOM",
]


@dataclass(frozen=True)
class Pin:
    number: str
    name: str
    etype: str          # KiCad electrical type
    side: str           # L, R, T, B
    slot: int           # position index along that side
    hide: bool = False


@dataclass(frozen=True)
class Symbol:
    name: str
    ref: str
    footprint: str
    description: str
    datasheet: str
    pins: tuple[Pin, ...]
    half_width: float = 7.62


def _effects(size: float = 1.27, justify: str = "", hide: bool = False) -> str:
    just = f" (justify {justify})" if justify else ""
    return f"(effects (font (size {size} {size})){just}{' (hide yes)' if hide else ''})"


def _prop(key: str, value: str, x: float, y: float, hide: bool = False, justify: str = "") -> str:
    return (
        f'\t\t(property "{key}" "{value}" (at {x:.2f} {y:.2f} 0) (show_name no) (do_not_autoplace no)'
        f"{' (hide yes)' if hide else ''} {_effects(justify=justify)})\n"
    )


def render(sym: Symbol) -> str:
    rows = max((p.slot for p in sym.pins if p.side in "LR"), default=0) + 1
    half_h = max(rows * PITCH / 2 + PITCH / 2, 5.08)
    half_h = round(half_h / 1.27) * 1.27
    w = sym.half_width
    top = half_h  # library coordinates are y-up
    body = [
        f'\t\t(symbol "{sym.name}_0_1"\n'
        f"\t\t\t(rectangle (start {-w:.2f} {top:.2f}) (end {w:.2f} {-top:.2f})"
        f" (stroke (width 0.254) (type default)) (fill (type background)))\n\t\t)\n"
    ]
    pins = []
    for p in sym.pins:
        if p.side == "L":
            x, y, ang = -w - PITCH, top - PITCH - p.slot * PITCH, 0
        elif p.side == "R":
            x, y, ang = w + PITCH, top - PITCH - p.slot * PITCH, 180
        elif p.side == "T":
            x, y, ang = -w + PITCH + p.slot * PITCH, top + PITCH, 270
        else:
            x, y, ang = -w + PITCH + p.slot * PITCH, -top - PITCH, 90
        pins.append(
            f"\t\t\t(pin {p.etype} line (at {x:.2f} {y:.2f} {ang}) (length {PITCH})"
            f"{' (hide yes)' if p.hide else ''}\n"
            f'\t\t\t\t(name "{p.name}" {_effects()})\n'
            f'\t\t\t\t(number "{p.number}" {_effects()})\n\t\t\t)\n'
        )
    return (
        "(kicad_symbol_lib\n\t(version 20251024)\n\t(generator \"airpuck_make_symbols\")\n"
        '\t(generator_version "10.0")\n'
        f'\t(symbol "{sym.name}"\n'
        "\t\t(exclude_from_sim no)\n\t\t(in_bom yes)\n\t\t(on_board yes)\n\t\t(in_pos_files yes)\n"
        "\t\t(duplicate_pin_numbers_are_jumpers no)\n"
        + _prop("Reference", sym.ref, -w, top + 3.81, justify="left")
        + _prop("Value", sym.name, -w, top + 1.27, justify="left")
        + _prop("Footprint", sym.footprint, 0, 0, hide=True)
        + _prop("Datasheet", sym.datasheet, 0, 0, hide=True)
        + _prop("Description", sym.description, 0, 0, hide=True)
        + "".join(body)
        + f'\t\t(symbol "{sym.name}_1_1"\n' + "".join(pins) + "\t\t)\n"
        "\t\t(embedded_fonts no)\n\t)\n)\n"
    )


def epd_symbol() -> Symbol:
    pins = []
    for panel_pin, name in enumerate(EPD_PANEL_PINS, start=1):
        pad = 25 - panel_pin
        etype = "no_connect" if name in ("NC", "TSCL", "TSDA", "VPP") else "passive"
        pins.append(Pin(str(pad), f"{name}({panel_pin})", etype, "L", panel_pin - 1))
    pins.append(Pin("MP", "SHELL", "passive", "B", 2))
    return Symbol(
        name="EPD_FPC24",
        ref="J",
        footprint="Connector_FFC-FPC:Hirose_FH12-24S-0.5SH_1x24-1MP_P0.50mm_Horizontal",
        description="Hirose FH12A-24S-0.5SH(55) top-contact FPC socket, pinned for the GDEY0154D67 "
        "1.54in e-paper tail (signal name(panel pin); pin number = socket pad = 25 - panel pin)",
        datasheet="https://www.good-display.com/product/388.html",
        pins=tuple(pins),
        half_width=10.16,
    )


SYMBOLS = (
    Symbol(
        name="RT9080-33GJ5", ref="U", footprint="Package_TO_SOT_SMD:TSOT-23-5",
        description="3.3V 600mA LDO, 2uA quiescent current, TSOT-23-5",
        datasheet="https://www.richtek.com/assets/product_file/RT9080/DS9080-09.pdf",
        pins=(
            Pin("1", "VIN", "power_in", "L", 0), Pin("3", "EN", "input", "L", 2),
            Pin("5", "VOUT", "power_out", "R", 0), Pin("4", "NC", "no_connect", "R", 2),
            Pin("2", "GND", "power_in", "B", 2),
        ),
    ),
    Symbol(
        name="TPS61023", ref="U", footprint="Package_TO_SOT_SMD:SOT-563",
        description="3.7A boost converter, 0.5-5.5V in, true output disconnect in shutdown, SOT-563",
        datasheet="https://www.ti.com/lit/ds/symlink/tps61023.pdf",
        pins=(
            Pin("3", "VIN", "power_in", "L", 0), Pin("2", "EN", "input", "L", 2),
            Pin("5", "SW", "passive", "R", 0), Pin("6", "VOUT", "power_out", "R", 1),
            Pin("1", "FB", "input", "R", 2), Pin("4", "GND", "power_in", "B", 2),
        ),
    ),
    epd_symbol(),
    Symbol(
        name="BATT_PH2", ref="J",
        footprint="Connector_JST:JST_PH_B2B-PH-SM4-TB_1x02-1MP_P2.00mm_Vertical",
        description="JST-PH 2-pin vertical SMD header for a 1S Li-polymer cell (pin 2 = +)",
        datasheet="https://www.jst-mfg.com/product/pdf/eng/ePH.pdf",
        pins=(
            Pin("2", "BAT+", "passive", "R", 0), Pin("1", "BAT-", "passive", "R", 1),
            Pin("MP", "MP", "passive", "B", 2),
        ),
        half_width=5.08,
    ),
    Symbol(
        name="SPS30_ZH5", ref="J",
        footprint="Connector_JST:JST_ZH_B5B-ZR-SM4-TF_1x05-1MP_P1.50mm_Vertical",
        description="JST-ZH 5-pin vertical SMD header for the Sensirion SPS30 cable (UART mode)",
        datasheet="https://sensirion.com/media/documents/8600FF88/64A3B8D6/Sensirion_PM_Sensors_Datasheet_SPS30.pdf",
        pins=(
            Pin("1", "VDD_5V", "passive", "L", 0), Pin("2", "RX", "passive", "L", 1),
            Pin("3", "TX", "passive", "L", 2), Pin("4", "SEL", "no_connect", "L", 3),
            Pin("5", "GND", "passive", "L", 4), Pin("MP", "MP", "passive", "B", 2),
        ),
        half_width=5.08,
    ),
)


def fiducial() -> str:
    return (
        "(kicad_symbol_lib\n\t(version 20251024)\n\t(generator \"airpuck_make_symbols\")\n"
        '\t(generator_version "10.0")\n\t(symbol "Fiducial"\n'
        "\t\t(exclude_from_sim yes)\n\t\t(in_bom no)\n\t\t(on_board yes)\n\t\t(in_pos_files no)\n"
        "\t\t(duplicate_pin_numbers_are_jumpers no)\n"
        + _prop("Reference", "FID", 0, 3.81)
        + _prop("Value", "Fiducial", 0, -3.81, hide=True)
        + _prop("Footprint", "Fiducial:Fiducial_1mm_Mask2mm", 0, 0, hide=True)
        + _prop("Datasheet", "~", 0, 0, hide=True)
        + _prop("Description", "Assembly fiducial", 0, 0, hide=True)
        + '\t\t(symbol "Fiducial_0_1"\n'
        "\t\t\t(circle (center 0 0) (radius 1.27) (stroke (width 0.254) (type default)) (fill (type background)))\n"
        "\t\t)\n\t\t(embedded_fonts no)\n\t)\n)\n"
    )


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    for sym in SYMBOLS:
        (OUT / f"{sym.name}.kicad_sym").write_text(render(sym))
    (OUT / "Fiducial.kicad_sym").write_text(fiducial())
    print(f"wrote {len(SYMBOLS) + 1} symbols to {OUT}")


if __name__ == "__main__":
    main()
