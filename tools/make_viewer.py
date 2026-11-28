#!/usr/bin/env python3
"""Build a self-contained board viewer (docs/board-viewer.html) for people without KiCad.

Layers are plotted by kicad-cli as SVG and inlined, so the page works offline: toggle layers,
flip between the component side and the display side, zoom, pan and jump to the main parts.
Renders, enclosure previews, the display layouts and the schematic are embedded as images.
Part positions and the board outline come from hw/gen/placement.py and geometry.py.

Usage: make_viewer.py [BODY_OUT]   (BODY_OUT: also write the page body without <html>/<head>)
"""
from __future__ import annotations

import base64
import io
import json
import math
import re
import sys
import tempfile
from pathlib import Path
from typing import Iterator, NamedTuple

import pypdfium2 as pdfium

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "hw" / "gen"))
import geometry as g  # noqa: E402
import sexpr  # noqa: E402
from kiserver import HW, run_cli  # noqa: E402
from placement import PLACEMENT  # noqa: E402

OUT = ROOT / "docs" / "board-viewer.html"
TEMPLATE = Path(__file__).resolve().parent / "viewer_template.html"
IMAGES = ROOT / "docs" / "images"
REVISION = "B"
SCHEMATIC_PDF = ROOT / "mfg" / f"airpuck-rev{REVISION}-schematic.pdf"
CPL = ROOT / "mfg" / f"airpuck-rev{REVISION}-cpl.csv"
SCHEMATIC_SCALE = 2.4                      # 72 dpi x 2.4, enough to read pin names
# KiCad plots each text as a group of strokes with the string in <desc>, plus an invisible <text> for searching
TEXT_GROUP = re.compile(r'<g class="stroked-text">\s*<desc>(.*?)</desc>.*?</g>', re.S)

# id, KiCad layer, plotted file suffix, label, colour token
LAYERS = (
    ("fcu", "F.Cu", "F_Cu", "Component-side copper", "--l-fcu"),
    ("in1", "In1.Cu", "In1_Cu", "Inner 1: ground plane", "--l-in1"),
    ("in2", "In2.Cu", "In2_Cu", "Inner 2: 3.3 V plane", "--l-in2"),
    ("bcu", "B.Cu", "B_Cu", "Display-side copper", "--l-bcu"),
    ("fsilk", "F.SilkS", "F_Silkscreen", "Component-side print", "--l-silk"),
    ("bsilk", "B.SilkS", "B_Silkscreen", "Display-side print", "--l-silk"),
    ("ffab", "F.Fab", "F_Fab", "Component outlines", "--l-fab"),
    ("bfab", "B.Fab", "B_Fab", "Button outlines", "--l-fab"),
    ("edge", "Edge.Cuts", "Edge_Cuts", "Board outline and slots", "--l-edge"),
)


class Feature(NamedTuple):
    """Something worth finding on the board. `at` is a reference designator or a product-frame point."""
    key: str
    name: str
    detail: str
    at: str | tuple[float, float]
    side: str                 # "C" component side, "D" display side
    anchor: str               # where the label sits relative to the point: t, b, l, r, c
    radius: float             # highlight ring, mm


FEATURES = (
    Feature("usb", "USB-C socket", "J1", "J1", "C", "b", 6.0),
    Feature("charger", "Battery charger", "U2 BQ24074", "U2", "C", "l", 4.0),
    Feature("radio", "Radio module", "U4 ESP32-C6-MINI-1", "U4", "C", "b", 10.5),
    Feature("battery", "Battery plug", "J2 JST PH", "J2", "C", "t", 5.0),
    Feature("epd", "Display socket", "J4 24-way FPC", "J4", "C", "b", 8.5),
    Feature("ldo", "3.3 V regulator", "U3 RT9080", "U3", "C", "l", 3.0),
    Feature("boost", "5 V boost", "U5 TPS61023", "U5", "C", "l", 3.0),
    Feature("co2", "CO2 sensor", "U6 SCD41", "U6", "C", "t", 6.5),
    Feature("trh", "T/RH sensor", "U7 SHT45 on the arm", "U7", "C", "b", 3.5),
    Feature("baro", "Barometer", "U8 DPS368", "U8", "C", "l", 2.5),
    Feature("ref", "Reference thermometer", "U9 TMP117", "U9", "C", "r", 2.5),
    Feature("pm", "PM sensor plug", "J3 JST ZH", "J3", "C", "t", 5.0),
    Feature("glass", "E-paper display", "27 mm active area", g.EPD_ACTIVE_C, "D", "c", 20.0),
    Feature("slot", "Display tail slot", "tail folds through", g.SLOT_C, "D", "t", 9.0),
    Feature("user", "USER button", "SW3", "SW3", "D", "b", 4.0),
    Feature("reset", "RESET button", "SW1", "SW1", "D", "b", 4.0),
    Feature("boot", "BOOT button", "SW2", "SW2", "D", "t", 4.0),
    Feature("pads", "Test pads", "TP1 to TP11", (23.25, 12.5), "D", "b", 7.0),
    Feature("antenna", "Antenna cut-out", "no copper here", (g.ANT_NOTCH_X + 3.0, 0.0), "D", "l", 8.5),
)


# Parts that only work one way round: reference -> what the marked pad is
POLARISED = {
    **{ref: "pin 1" for ref in ("U1", "U2", "U3", "U4", "U5", "U6", "U7", "U8", "U9", "Q1", "Q2", "J2", "J3", "J4")},
    **{ref: "cathode" for ref in ("D1", "D2", "D3", "D4")},
}


class Pad(NamedTuple):
    ref: str
    side: str                 # "C" or "D"
    number: str
    x: float                  # sheet millimetres
    y: float
    net: str


def _placement(footprint: list) -> tuple[float, float, float, float, float]:
    """x, y, rotation in degrees and x/y scale of a footprint: `(at x y rot)` in released KiCad files,
    `(transform (translate x y) (rotate a) (scale sx sy))` in the nightly format."""
    at = sexpr.child(footprint, "at")
    if at:
        return float(at[1]), float(at[2]), float(at[3]) if len(at) > 3 else 0.0, 1.0, 1.0
    transform = sexpr.child(footprint, "transform")
    if not transform:
        raise SystemExit("footprint without a position")
    move, turn, scale = (sexpr.child(transform, tag) for tag in ("translate", "rotate", "scale"))
    return (float(move[1]), float(move[2]), float(turn[1]) if turn else 0.0,
            float(scale[1]) if scale else 1.0, float(scale[2]) if scale else 1.0)


def board_pads(board: Path = HW / "airpuck.kicad_pcb") -> Iterator[Pad]:
    """Every pad on the board with its absolute position (pads are stored relative to their footprint)."""
    for footprint in sexpr.children(sexpr.load(board), "footprint"):
        props = {sexpr.unquote(p[1]): sexpr.unquote(p[2]) for p in sexpr.children(footprint, "property")}
        fx, fy, degrees, sx, sy = _placement(footprint)
        cos, sin = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
        side = "C" if sexpr.unquote(sexpr.child(footprint, "layer")[1]) == "F.Cu" else "D"
        for pad in sexpr.children(footprint, "pad"):
            px, py = (float(v) * s for v, s in zip(sexpr.child(pad, "at")[1:3], (sx, sy)))
            net = sexpr.child(pad, "net")
            # KiCad angles are counter-clockwise on a sheet whose y axis points down
            yield Pad(props.get("Reference", ""), side, sexpr.unquote(pad[1]),
                      fx + px * cos + py * sin, fy - px * sin + py * cos, sexpr.unquote(net[-1]) if net else "")


def polarity_json() -> str:
    """Where pin 1 (or the cathode) of each polarised part sits, for checking the factory's placement preview."""
    marks = [{"ref": pad.ref, "x": round(pad.x, 3), "y": round(pad.y, 3), "kind": POLARISED[pad.ref],
              "side": "component" if pad.side == "C" else "display"}
             for pad in board_pads() if pad.ref in POLARISED and pad.number == "1"]
    missing = sorted(set(POLARISED) - {mark["ref"] for mark in marks})
    if missing:
        raise SystemExit(f"no pad 1 found for {missing}")
    return json.dumps(sorted(marks, key=lambda mark: mark["ref"]), separators=(",", ":"))


def plot_layers() -> dict[str, str]:
    """Plot each layer and return {id: inner SVG markup} with colours turned into CSS hooks."""
    out: dict[str, str] = {}
    with tempfile.TemporaryDirectory() as tmp:
        res = run_cli("pcb", "export", "svg", "-o", tmp, "--layers", ",".join(layer[1] for layer in LAYERS),
                      "--mode-multi", "--exclude-drawing-sheet", "--page-size-mode", "2", "--drill-shape-opt", "2",
                      str(HW / "airpuck.kicad_pcb"), check=False)
        if res.returncode:
            raise SystemExit(res.stderr[-400:])
        for key, layer, suffix, _label, _token in LAYERS:
            text = (Path(tmp) / f"airpuck-{suffix}.svg").read_text()
            inner = text[text.index(">", text.index("<svg")) + 1:text.rindex("</svg>")]
            if layer.endswith(".Fab"):         # keep reference designators, drop part values and notes
                inner = TEXT_GROUP.sub(lambda m: m.group(0) if m.group(1) in PLACEMENT else "", inner)
            inner = re.sub(r"<title>.*?</title>|<desc>.*?</desc>|<text\b.*?</text>", "", inner, flags=re.S)
            colours = re.findall(r"#[0-9A-Fa-f]{6}", inner)
            main = max((c for c in set(colours) if c.upper() not in ("#000000", "#FFFFFF")), key=colours.count,
                       default=None)
            if main:
                inner = inner.replace(main, "currentColor")
            inner = inner.replace("#FFFFFF", "var(--hole)")        # drill marks: let the canvas show through
            out[key] = re.sub(r"\s+", " ", inner)
    return out


def substrate() -> str:
    """The bare board as a masked rectangle (KiCad coordinates), drawn under the copper."""
    lo, size = g.CX - g.R_PCB - 2, 2 * g.R_PCB + 4
    flat_y = g.to_kicad(0, g.USB_FLAT_Y)[1]
    notch_x = g.to_kicad(g.ANT_NOTCH_X, 0)[0]
    slot_x, slot_y = g.to_kicad(*g.SLOT_C)
    holes = "".join('<circle cx="{:.2f}" cy="{:.2f}" r="{:.2f}" fill="#000"/>'.format(*g.to_kicad(x, y), g.MOUNT_DRILL / 2)
                    for x, y in g.MOUNT_HOLES)
    return (
        f'<mask id="substrate-mask" maskUnits="userSpaceOnUse" x="{lo}" y="{lo}" width="{size}" height="{size}">'
        f'<circle cx="{g.CX}" cy="{g.CY}" r="{g.R_PCB}" fill="#fff"/>'
        f'<rect x="{lo}" y="{lo}" width="{size}" height="{flat_y - lo:.2f}" fill="#000"/>'
        f'<rect x="{lo}" y="{g.CY - g.ANT_NOTCH_HALF}" width="{notch_x - lo:.2f}" height="{2 * g.ANT_NOTCH_HALF}"'
        f' rx="{g.ANT_NOTCH_R}" fill="#000"/>'
        f'<rect x="{slot_x - g.SLOT_W / 2:.2f}" y="{slot_y - g.SLOT_H / 2:.2f}" width="{g.SLOT_W}" height="{g.SLOT_H}"'
        f' rx="{g.SLOT_H / 2}" fill="#000"/>'
        + "".join(
            f'<rect x="{g.CX - g.ARM_SLOT_X_END - 0.1:.2f}" y="{g.CY - yc - g.ARM_SLOT_W / 2:.2f}" '
            f'width="{g.R_PCB + g.ARM_SLOT_X_END + 2.2:.2f}" height="{g.ARM_SLOT_W}" rx="{g.ARM_SLOT_W / 2}" fill="#000"/>'
            for yc in g.ARM_SLOT_Y)
        + f'{holes}</mask>'
        f'<rect class="substrate" x="{lo}" y="{lo}" width="{size}" height="{size}" mask="url(#substrate-mask)"/>'
    )


def features_json() -> str:
    """Features with product-frame positions resolved from the placement table."""
    items = []
    for feature in FEATURES:
        x, y = PLACEMENT[feature.at][:2] if isinstance(feature.at, str) else feature.at
        if isinstance(feature.at, str) and PLACEMENT[feature.at][3] != feature.side:
            raise SystemExit(f"{feature.at} is not on side {feature.side}")
        items.append({"id": feature.key, "name": feature.name, "detail": feature.detail, "x": x, "y": y,
                      "side": "component" if feature.side == "C" else "display", "anchor": feature.anchor,
                      "r": feature.radius})
    return json.dumps(items, separators=(",", ":"))


def data_uri(path: Path) -> str:
    mime = {".png": "image/png", ".jpg": "image/jpeg"}[path.suffix.lower()]
    return f"data:{mime};base64," + base64.b64encode(path.read_bytes()).decode()


def schematic_uri() -> str:
    page = pdfium.PdfDocument(str(SCHEMATIC_PDF))[0]
    image = page.render(scale=SCHEMATIC_SCALE).to_pil().convert("L").quantize(16)
    buffer = io.BytesIO()
    image.save(buffer, "PNG", optimize=True)
    return "data:image/png;base64," + base64.b64encode(buffer.getvalue()).decode()


def build_body() -> str:
    layers = plot_layers()
    groups = "\n".join(
        f'<g class="layer" id="layer-{key}" style="color:var({token})">{layers[key]}</g>'
        for key, _layer, _suffix, _label, token in LAYERS
    )
    toggles = "\n".join(
        f'<label class="check"><input type="checkbox" id="show-{key}" data-layer="{key}">'
        f'<span class="swatch" style="background:var({token})"></span><span>{label}</span></label>'
        for key, _layer, _suffix, label, token in LAYERS
    )
    replacements = {
        "{{SUBSTRATE}}": substrate(),
        "{{LAYER_GROUPS}}": groups,
        "{{LAYER_TOGGLES}}": toggles,
        "{{FEATURES_JSON}}": features_json(),
        "{{REVISION}}": "rev " + REVISION,
        "{{PART_COUNT}}": str(len(CPL.read_text().splitlines()) - 1),
        "{{MARKS_JSON}}": polarity_json(),
        "{{IMG_BOARD_3D}}": data_uri(IMAGES / "board-perspective.png"),
        "{{IMG_BOARD_TOP}}": data_uri(IMAGES / "board-component-side.png"),
        "{{IMG_BOARD_BOTTOM}}": data_uri(IMAGES / "board-display-side.png"),
        "{{IMG_ENC_BACK}}": data_uri(IMAGES / "enclosure-back.png"),
        "{{IMG_ENC_FRONT}}": data_uri(IMAGES / "enclosure-front.png"),
        "{{IMG_ENC_SECTION}}": data_uri(IMAGES / "enclosure-section.png"),
        "{{IMG_ENC_OPEN}}": data_uri(IMAGES / "enclosure-open.png"),
        "{{IMG_SCREENS}}": data_uri(IMAGES / "screens.png"),
        "{{IMG_SCHEMATIC}}": schematic_uri(),
    }
    body = TEMPLATE.read_text()
    for key, value in replacements.items():
        if key not in body:
            raise SystemExit(f"template is missing {key}")
        body = body.replace(key, value)
    return body


def main() -> int:
    body = build_body()
    OUT.write_text('<!doctype html>\n<html lang="en">\n<head>\n<meta charset="utf-8">\n'
                   '<meta name="viewport" content="width=device-width, initial-scale=1">\n</head>\n<body>\n'
                   + body + "\n</body>\n</html>\n")
    sys.stdout.write(f"wrote {OUT} ({OUT.stat().st_size / 1e6:.1f} MB)\n")
    if len(sys.argv) > 1:
        Path(sys.argv[1]).write_text(body)
        sys.stdout.write(f"wrote {sys.argv[1]}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
