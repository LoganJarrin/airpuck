#!/usr/bin/env python3
"""Envelope 3D models (VRML) for the footprints whose models are not in KiCad's 3D library.

Each model is one or two coloured boxes with the part's real outer dimensions, enough for
board renders and height checks. The footprint files (and, with --board, the board file) are
pointed at the generated .wrl instead of the missing .step.
"""
from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIB = ROOT / "hw" / "lib"
BOARD = ROOT / "hw" / "airpuck.kicad_pcb"
INCH10 = 2.54                     # KiCad reads VRML in units of 0.1 inch

SILVER, BLACK, WHITE, GREEN, BEIGE = (0.75, 0.75, 0.78), (0.12, 0.12, 0.13), (0.92, 0.92, 0.88), (0.1, 0.35, 0.2), (0.85, 0.8, 0.65)

# library/name -> boxes (cx, cy, z0, sx, sy, sz, colour) in footprint millimetres, y as in the footprint
MODELS = {
    "RF_Module/ESP32-C6-MINI-1": [(0, -2.7, 0, 13.2, 16.6, 0.8, GREEN), (0, 0.3, 0.8, 11.6, 10.4, 1.6, SILVER)],
    "Sensor/Sensirion_SCD4x-1EP_10.1x10.1mm_P1.25mm_EP4.8x4.8mm": [(0, 0, 0, 10.1, 10.1, 0.8, BLACK), (0, 0, 0.8, 8.6, 8.6, 5.7, SILVER)],
    "Sensor_Humidity/Sensirion_DFN-4_1.5x1.5mm_P0.8mm_SHT4x_NoCentralPad": [(0, 0, 0, 1.5, 1.5, 0.5, BLACK)],
    "Package_DFN_QFN/VQFN-16-1EP_3x3mm_P0.5mm_EP1.6x1.6mm": [(0, 0, 0, 3.0, 3.0, 0.9, BLACK)],
    "Connector_USB/USB_C_Receptacle_HRO_TYPE-C-31-M-12": [(0, 0, 0, 8.94, 7.3, 3.26, SILVER)],
    "Connector_JST/JST_PH_B2B-PH-SM4-TB_1x02-1MP_P2.00mm_Vertical": [(0, -1.75, 0, 7.95, 5.0, 7.0, WHITE)],
    "Connector_JST/JST_ZH_B5B-ZR-SM4-TF_1x05-1MP_P1.50mm_Vertical": [(0, -1.3, 0, 10.5, 3.7, 5.2, WHITE)],
    "Button_Switch_SMD/SW_Push_1P1T_XKB_TS-1187A": [(0, 0, 0, 5.1, 5.1, 0.9, SILVER), (0, 0, 0.9, 2.6, 2.6, 0.6, BLACK)],
    "Inductor_SMD/L_Taiyo-Yuden_NR-30xx": [(0, 0, 0, 3.0, 3.0, 1.5, BLACK)],
}


def box(cx, cy, z0, sx, sy, sz, colour) -> str:
    r, g, b = colour
    return (
        "Transform {\n"
        f"  translation {cx / INCH10:.4f} {-cy / INCH10:.4f} {(z0 + sz / 2) / INCH10:.4f}\n"
        "  children [ Shape {\n"
        f"    appearance Appearance {{ material Material {{ diffuseColor {r} {g} {b} specularColor 0.3 0.3 0.3 shininess 0.3 }} }}\n"
        f"    geometry Box {{ size {sx / INCH10:.4f} {sy / INCH10:.4f} {sz / INCH10:.4f} }}\n"
        "  } ]\n}\n"
    )


def main() -> int:
    made = 0
    for key, boxes in MODELS.items():
        lib, name = key.split("/")
        target = LIB / "3dmodels" / f"{lib}.3dshapes" / f"{name}.wrl"
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text("#VRML V2.0 utf8\n# AirPuck envelope model, millimetre-true outer dimensions\n"
                          + "".join(box(*b) for b in boxes))
        made += 1
        old = f"lib/3dmodels/{lib}.3dshapes/{name}.step"
        new = f"lib/3dmodels/{lib}.3dshapes/{name}.wrl"
        files = [LIB / "footprints" / f"{lib}.pretty" / f"{name}.kicad_mod"]
        if "--board" in sys.argv:
            files.append(BOARD)
        for path in files:
            if path.exists():
                text = path.read_text()
                if old in text:
                    path.write_text(text.replace(old, new))
    print(f"wrote {made} envelope models")
    return 0


if __name__ == "__main__":
    sys.exit(main())
