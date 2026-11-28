#!/usr/bin/env python3
"""Regenerate the pictures in docs/images/ from the design files.

  board-component-side.png  3D render, component side (KiCad front)
  board-display-side.png    3D render, display side (KiCad back)
  board-perspective.png     3D render, angled view of the component side
  enclosure-*.png           copies of the previews written by mech/enclosure.py
  screens.png               the firmware's screen layouts, from the host tests' framebuffer dumps
  schematic.png             the schematic sheet, rendered from mfg/airpuck-revB-schematic.pdf

Run mech/enclosure.py and `make` in fw/test/host first.
"""
from __future__ import annotations

import shutil
import sys
from pathlib import Path

import pypdfium2 as pdfium
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "hw" / "gen"))
from kiserver import HW, run_cli  # noqa: E402

OUT = ROOT / "docs" / "images"
BOARD = HW / "airpuck.kicad_pcb"
ENCLOSURE = {
    "enclosure-front.png": "preview_assembled.png",
    "enclosure-back.png": "preview_back.png",
    "enclosure-section.png": "preview_section.png",
    "enclosure-open.png": "preview_open.png",
}
SCREENS = ("screen_main", "screen_high", "screen_empty", "screen_setup")
SCREEN_SCALE, SCREEN_GAP = 2, 20


def render(name: str, *options: str, width: int = 1488, height: int = 1488) -> None:
    out = OUT / name
    res = run_cli("pcb", "render", "-o", str(out), "--width", str(width), "--height", str(height),
                  "--quality", "high", "--background", "transparent", *options, str(BOARD), check=False)
    if res.returncode or not out.exists():
        raise SystemExit(f"render of {name} failed:\n{(res.stdout + res.stderr)[-600:]}")
    print(f"{name}: {Image.open(out).size}")


def enclosure() -> None:
    for name, source in ENCLOSURE.items():
        src = ROOT / "mech" / "out" / source
        if not src.exists():
            raise SystemExit(f"{src} missing: run mech/enclosure.py first")
        shutil.copy(src, OUT / name)
    print(f"copied {len(ENCLOSURE)} enclosure previews")


def screens() -> None:
    build = ROOT / "fw" / "test" / "host" / "build"
    frames = []
    for name in SCREENS:
        path = build / f"{name}.pbm"
        if not path.exists():
            raise SystemExit(f"{path} missing: run make in fw/test/host first")
        frame = Image.open(path).convert("L")
        frames.append(frame.resize((frame.width * SCREEN_SCALE, frame.height * SCREEN_SCALE), Image.NEAREST))
    width = sum(f.width for f in frames) + SCREEN_GAP * (len(frames) + 1)
    height = max(f.height for f in frames) + 2 * SCREEN_GAP
    sheet = Image.new("L", (width, height), 200)
    x = SCREEN_GAP
    for frame in frames:
        sheet.paste(frame, (x, SCREEN_GAP))
        x += frame.width + SCREEN_GAP
    sheet.save(OUT / "screens.png", optimize=True)
    print(f"screens.png: {sheet.size}")


def schematic() -> None:
    pdf = ROOT / "mfg" / "airpuck-revB-schematic.pdf"
    if not pdf.exists():
        raise SystemExit(f"{pdf} missing: run hw/gen/make_fab.py first")
    page = pdfium.PdfDocument(str(pdf))[0]
    image = page.render(scale=2.0).to_pil().convert("L").quantize(32)   # about 2400 px wide, small file
    image.save(OUT / "schematic.png", optimize=True)
    print(f"schematic.png: {image.size}")


def main() -> int:
    OUT.mkdir(parents=True, exist_ok=True)
    render("board-component-side.png", "--side", "top")
    render("board-display-side.png", "--side", "bottom")
    render("board-perspective.png", "--side", "top", "--perspective", "--rotate", "-35,0,25", "--zoom", "0.9",
           width=1568, height=1064)
    enclosure()
    screens()
    schematic()
    return 0


if __name__ == "__main__":
    sys.exit(main())
