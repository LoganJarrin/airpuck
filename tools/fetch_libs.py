#!/usr/bin/env python3
"""Fetch only the KiCad library items this project uses.

Symbols, footprints and 3D models come straight from KiCad's official GitLab
libraries (master) and land in hw/lib/, mirroring KiCad's own library names so
the project's lib tables can keep the standard nicknames (Device, power, ...).

3D model references inside each footprint are rewritten to ${KIPRJMOD}/lib/3dmodels
so the project is self-contained and needs no KiCad library install.

Usage: fetch_libs.py [--force]
"""
from __future__ import annotations

import re
import sys
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIB = ROOT / "hw" / "lib"
RAW = "https://gitlab.com/kicad/libraries/{repo}/-/raw/master/{path}"

SYMBOLS = [
    "Device:R", "Device:C", "Device:L", "Device:LED", "Device:D_Schottky",
    "power:GND", "power:+3V3", "power:VBUS", "power:+BATT", "power:+5V", "power:PWR_FLAG",
    "RF_Module:ESP32-C6-MINI-1",
    "Sensor_Gas:SCD41-D-R2",
    "Sensor_Humidity:SHT4x",
    "Sensor_Pressure:BMP280",          # DPS368 has the same package and pinout
    "Sensor_Temperature:TMP117xxDRV",
    "Battery_Management:BQ24074RGT",
    "Power_Protection:USBLC6-2SC6",
    "Connector:USB_C_Receptacle_USB2.0_16P",
    "Connector:TestPoint",
    "Transistor_FET:AO3401A", "Transistor_FET:Si1308EDL",
    "Switch:SW_Push",
    "Mechanical:MountingHole",
]

FOOTPRINTS = [
    "Resistor_SMD:R_0402_1005Metric", "Resistor_SMD:R_0603_1608Metric",
    "Capacitor_SMD:C_0402_1005Metric", "Capacitor_SMD:C_0603_1608Metric",
    "Capacitor_SMD:C_0805_2012Metric",
    "LED_SMD:LED_0603_1608Metric",
    "Diode_SMD:D_SOD-123",
    "Inductor_SMD:L_Taiyo-Yuden_NR-30xx", "Inductor_SMD:L_1008_2520Metric",
    "RF_Module:ESP32-C6-MINI-1",
    "Sensor:Sensirion_SCD4x-1EP_10.1x10.1mm_P1.25mm_EP4.8x4.8mm",
    "Sensor_Humidity:Sensirion_DFN-4_1.5x1.5mm_P0.8mm_SHT4x_NoCentralPad",
    "Package_LGA:Bosch_LGA-8_2x2.5mm_P0.65mm_ClockwisePinNumbering",
    "Package_SON:WSON-6-1EP_2x2mm_P0.65mm_EP1x1.6mm",
    
    "Package_DFN_QFN:VQFN-16-1EP_3x3mm_P0.5mm_EP1.6x1.6mm",
    "Package_TO_SOT_SMD:SOT-23", "Package_TO_SOT_SMD:SOT-23-5", "Package_TO_SOT_SMD:TSOT-23-5",
    "Package_TO_SOT_SMD:SOT-23-6", "Package_TO_SOT_SMD:SOT-323_SC-70", "Package_TO_SOT_SMD:SOT-563",
    "Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12",
    "Connector_FFC-FPC:Hirose_FH12-24S-0.5SH_1x24-1MP_P0.50mm_Horizontal",
    "Connector_JST:JST_PH_B2B-PH-SM4-TB_1x02-1MP_P2.00mm_Vertical",
    "Connector_JST:JST_ZH_B5B-ZR-SM4-TF_1x05-1MP_P1.50mm_Vertical",
    "Button_Switch_SMD:SW_Push_1P1T_XKB_TS-1187A",
    "MountingHole:MountingHole_2.2mm_M2",
    "TestPoint:TestPoint_Pad_D1.0mm",
    "Fiducial:Fiducial_1mm_Mask2mm",
]

# Derived footprints: (library, source, new name). The TMP117 datasheet asks for its thermal pad to be
# left unsoldered for best accuracy, so this copy has no paste apertures on that pad.
NO_PASTE_EP = (("Package_SON", "WSON-6-1EP_2x2mm_P0.65mm_EP1x1.6mm", "WSON-6-1EP_2x2mm_P0.65mm_EP1x1.6mm_NoPasteEP"),)


def derive_footprints() -> None:
    for lib, source, name in NO_PASTE_EP:
        folder = LIB / "footprints" / f"{lib}.pretty"
        text = (folder / f"{source}.kicad_mod").read_text()
        # paste-only apertures are pads with an empty number
        stripped, count = re.subn(r'\n\t\(pad "" smd.*?\n\t\)', "", text, flags=re.S)
        if count == 0 or '(pad ""' in stripped:
            raise SystemExit(f"{source}: could not strip the paste apertures (removed {count})")
        stripped = stripped.replace(f'(footprint "{source}"', f'(footprint "{name}"', 1)
        (folder / f"{name}.kicad_mod").write_text(stripped)
        print(f"fp  derived {lib}:{name} ({count} paste apertures removed)")


MODEL_RE = re.compile(r'\(model\s+"\$\{KICAD\d+_3DMODEL_DIR\}/([^"]+)"')
EXTENDS_RE = re.compile(r'\(extends\s+"([^"]+)"\)')


def get(repo: str, path: str) -> bytes | None:
    url = RAW.format(repo=repo, path=urllib.parse.quote(path))
    try:
        with urllib.request.urlopen(url, timeout=120) as resp:
            return resp.read()
    except urllib.error.HTTPError as exc:
        if exc.code == 404:
            return None
        raise


def fetch_symbol(lib_id: str, force: bool, seen: set[str]) -> bool:
    if lib_id in seen:
        return True
    seen.add(lib_id)
    lib, name = lib_id.split(":")
    target = LIB / "symbols" / f"{lib}.kicad_symdir" / f"{name}.kicad_sym"
    if not target.exists() or force:
        data = get("kicad-symbols", f"{lib}.kicad_symdir/{name}.kicad_sym")
        if data is None:
            return False
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    parent = EXTENDS_RE.search(target.read_text())
    if parent:
        return fetch_symbol(f"{lib}:{parent.group(1)}", force, seen)
    return True


def fetch_model(rel: str, force: bool) -> str:
    """Download one 3D model (STEP preferred); return a status word."""
    step = re.sub(r"\.(wrl|stp|step)$", ".step", rel, flags=re.I)
    target = LIB / "3dmodels" / step
    if target.exists() and not force:
        return "cached"
    data = get("kicad-packages3D", step)
    if data is None:
        return "missing"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(data)
    return f"{len(data) // 1024} kB"


def fetch_footprint(lib_id: str, force: bool) -> tuple[bool, list[str]]:
    lib, name = lib_id.split(":")
    target = LIB / "footprints" / f"{lib}.pretty" / f"{name}.kicad_mod"
    notes: list[str] = []
    if not target.exists() or force:
        data = get("kicad-footprints", f"{lib}.pretty/{name}.kicad_mod")
        if data is None:
            return False, notes
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    text = target.read_text()
    for rel in MODEL_RE.findall(text):
        notes.append(f"3D {Path(rel).name}: {fetch_model(rel, force)}")
    rewritten = MODEL_RE.sub(
        lambda m: '(model "${KIPRJMOD}/lib/3dmodels/'
        + re.sub(r"\.(wrl|stp|step)$", ".step", m.group(1), flags=re.I) + '"',
        text,
    )
    if rewritten != text:
        target.write_text(rewritten)
    return True, notes


def write_tables() -> None:
    sym_dirs = sorted(p for p in (LIB / "symbols").glob("*.kicad_symdir"))
    rows = "\n".join(
        f'  (lib (name "{p.stem}")(type "KiCad")(uri "${{KIPRJMOD}}/lib/symbols/{p.name}")(options "")(descr ""))'
        for p in sym_dirs
    )
    (ROOT / "hw" / "sym-lib-table").write_text(f"(sym_lib_table\n  (version 7)\n{rows}\n)\n")
    fp_dirs = sorted(p for p in (LIB / "footprints").glob("*.pretty"))
    rows = "\n".join(
        f'  (lib (name "{p.stem}")(type "KiCad")(uri "${{KIPRJMOD}}/lib/footprints/{p.name}")(options "")(descr ""))'
        for p in fp_dirs
    )
    (ROOT / "hw" / "fp-lib-table").write_text(f"(fp_lib_table\n  (version 7)\n{rows}\n)\n")


def main(argv: list[str]) -> int:
    force = "--force" in argv
    missing: list[str] = []
    seen: set[str] = set()
    for lib_id in SYMBOLS:
        ok = fetch_symbol(lib_id, force, seen)
        print(f"sym {'ok     ' if ok else 'MISSING'} {lib_id}")
        if not ok:
            missing.append(lib_id)
    for lib_id in FOOTPRINTS:
        ok, notes = fetch_footprint(lib_id, force)
        print(f"fp  {'ok     ' if ok else 'MISSING'} {lib_id}  {'; '.join(notes)}")
        if not ok:
            missing.append(lib_id)
    derive_footprints()
    write_tables()
    if missing:
        print("\nMissing:", ", ".join(missing))
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
