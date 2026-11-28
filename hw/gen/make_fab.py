#!/usr/bin/env python3
"""Build the JLCPCB order package in mfg/ from the routed board.

  airpuck-revB-gerbers.zip      Gerber RS-274X (Protel names) + Excellon drill files
  airpuck-revB-bom.csv          JLCPCB BOM: Comment, Designator, Footprint, LCSC Part #
  airpuck-revB-cpl.csv          JLCPCB placement: Designator, Mid X, Mid Y, Layer, Rotation
  airpuck-revB-assembly-*.pdf   fabrication-layer drawings of both sides
  airpuck-revB-schematic.pdf

The script refuses to run on a board that fails DRC.
"""
from __future__ import annotations

import csv
import json
import re
import shutil
import sys
import zipfile
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sexpr  # noqa: E402
from kiserver import HW, ROOT, run_cli  # noqa: E402

REV = "revB"
PCB = HW / "airpuck.kicad_pcb"
SCH = HW / "airpuck.kicad_sch"
MFG = ROOT / "mfg"
GERBER_LAYERS = "F.Cu,In1.Cu,In2.Cu,B.Cu,F.Paste,B.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts"

# JLCPCB turns each part from the orientation it has in its tape, which for these packages is not
# KiCad's zero position. Degrees added to the KiCad angle (counter-clockwise), matched by footprint
# name; taken from the community rotation tables used with JLCPCB. Those two tables disagree on
# SOT-23 (180 vs -90); 180 is kept here and the placement preview decides. They cannot be verified offline:
# check every polarised part in JLCPCB's placement preview before paying.
ROTATION_OFFSETS = (
    (r"^SOT-23", 180), (r"^TSOT-23", 180), (r"^SOT-323", 180), (r"^SOT-563", 0),
    (r"^VQFN-16", 270), (r"^Sensirion_DFN-4", 270), (r"^Sensirion_SCD4x", 0),
    (r"^Bosch_LGA-8", 90),     # both public tables agree (checked 2026-11-27)
    (r"^WSON-6", 270),         # no public entry; same convention as the tables' DFN rule. Check in the preview
    (r"^ESP32-C6-MINI-1", 0), (r"^USB_C_Receptacle_HRO", 180),
    (r"^D_SOD-123", 0), (r"^LED_0603", 0),
)


def cli(*args: str) -> None:
    res = run_cli(*args, check=False)
    if res.returncode:
        raise SystemExit(f"kicad-cli {' '.join(args[:3])} failed:\n{res.stdout[-600:]}{res.stderr[-600:]}")


def require_clean_drc() -> None:
    report = HW / "out" / "drc_fab.json"
    run_cli("pcb", "drc", "--format", "json", "--severity-error", "--schematic-parity", "-o", str(report),
            str(PCB), check=False)
    data = json.loads(report.read_text())
    problems = data.get("violations", []) + data.get("unconnected_items", []) + data.get("schematic_parity", [])
    if problems:
        kinds = sorted({p["type"] for p in problems})
        raise SystemExit(f"DRC reports {len(problems)} errors ({', '.join(kinds)}); fix the board first")


def gerbers(out: Path) -> Path:
    work = out / "gerbers"
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    cli("pcb", "export", "gerbers", "-o", str(work), "--layers", GERBER_LAYERS, "--no-x2", "--no-netlist",
        "--subtract-soldermask", "--check-zones", str(PCB))
    cli("pcb", "export", "drill", "-o", str(work), "--format", "excellon", "--excellon-units", "mm",
        "--excellon-zeros-format", "decimal", "--excellon-oval-format", "alternate", "--excellon-separate-th",
        str(PCB))
    for extra in work.glob("*.gbrjob"):
        extra.unlink()
    archive = out / f"airpuck-{REV}-gerbers.zip"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as bundle:
        for item in sorted(work.iterdir()):
            bundle.write(item, item.name)
    return archive


def schematic_parts() -> dict[str, dict]:
    """Reference -> {value, footprint, lcsc, mpn} for every part that is bought and placed."""
    tree = sexpr.load(SCH)
    parts = {}
    for symbol in sexpr.children(tree, "symbol"):
        props = {sexpr.unquote(p[1]): sexpr.unquote(p[2]) for p in sexpr.children(symbol, "property")}
        ref = props.get("Reference", "")
        in_bom = sexpr.child(symbol, "in_bom")
        dnp = sexpr.child(symbol, "dnp")
        if ref.startswith("#") or (in_bom and in_bom[1] == "no") or (dnp and dnp[1] == "yes"):
            continue
        if not props.get("LCSC"):
            continue                       # fiducials: nothing to place
        parts[ref] = {"value": props.get("Value", ""), "footprint": props.get("Footprint", "").split(":")[-1],
                      "lcsc": props["LCSC"], "mpn": props.get("MPN", "")}
    return parts


def natural(ref: str) -> tuple:
    match = re.match(r"([A-Za-z]+)(\d+)", ref)
    return (match.group(1), int(match.group(2))) if match else (ref, 0)


def bom(out: Path, parts: dict[str, dict]) -> Path:
    groups: dict[tuple, list[str]] = defaultdict(list)
    for ref, part in parts.items():
        groups[(part["lcsc"], part["value"], part["footprint"], part["mpn"])].append(ref)
    path = out / f"airpuck-{REV}-bom.csv"
    with path.open("w", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(["Comment", "Designator", "Footprint", "LCSC Part #", "MPN", "Qty"])
        for (lcsc, value, footprint, mpn), refs in sorted(groups.items(), key=lambda g: natural(sorted(g[1], key=natural)[0])):
            refs = sorted(refs, key=natural)
            writer.writerow([value, ",".join(refs), footprint, lcsc, mpn, len(refs)])
    return path


def rotation_offset(footprint: str) -> int:
    for pattern, offset in ROTATION_OFFSETS:
        if re.match(pattern, footprint):
            return offset
    return 0


def cpl(out: Path, parts: dict[str, dict]) -> Path:
    raw = HW / "out" / "positions.csv"
    cli("pcb", "export", "pos", "-o", str(raw), "--format", "csv", "--units", "mm", "--side", "both",
        "--exclude-dnp", str(PCB))
    path = out / f"airpuck-{REV}-cpl.csv"
    rows = []
    with raw.open() as handle:
        for row in csv.DictReader(handle):
            ref = row["Ref"]
            if ref not in parts:
                continue
            top = row["Side"].lower() in ("top", "front")
            angle = (float(row["Rot"]) + rotation_offset(parts[ref]["footprint"])) % 360
            rows.append([ref, f"{float(row['PosX']):.4f}mm", f"{float(row['PosY']):.4f}mm",
                         "Top" if top else "Bottom", f"{angle:g}"])
    missing = sorted(set(parts) - {r[0] for r in rows}, key=natural)
    if missing:
        raise SystemExit(f"parts in the BOM but not in the position file: {missing}")
    with path.open("w", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
        writer.writerows(sorted(rows, key=lambda r: natural(r[0])))
    return path


def drawings(out: Path) -> None:
    cli("pcb", "export", "pdf", "-o", str(out / f"airpuck-{REV}-assembly-component-side.pdf"), "--layers",
        "F.Fab,Edge.Cuts", "--black-and-white", "--exclude-value", "--sketch-pads-on-fab-layers", str(PCB))
    cli("pcb", "export", "pdf", "-o", str(out / f"airpuck-{REV}-assembly-display-side.pdf"), "--layers",
        "B.Fab,B.SilkS,Edge.Cuts", "--black-and-white", "--mirror", "--exclude-value",
        "--sketch-pads-on-fab-layers", str(PCB))
    cli("sch", "export", "pdf", "-o", str(out / f"airpuck-{REV}-schematic.pdf"), str(SCH))


def main() -> int:
    require_clean_drc()
    MFG.mkdir(exist_ok=True)
    parts = schematic_parts()
    archive = gerbers(MFG)
    bom_path = bom(MFG, parts)
    cpl_path = cpl(MFG, parts)
    drawings(MFG)
    lines = len(bom_path.read_text().splitlines()) - 1
    print(f"{archive.name}: {len(zipfile.ZipFile(archive).namelist())} files")
    print(f"{bom_path.name}: {lines} lines, {len(parts)} parts;  {cpl_path.name}: {len(parts)} placements")
    return 0


if __name__ == "__main__":
    sys.exit(main())
