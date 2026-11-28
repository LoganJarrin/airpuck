#!/usr/bin/env python3
"""Plot board layers to a cropped PNG for inspection.

Usage: view_board.py OUT.png [--layers F.Cu,F.Fab,...] [--mirror] [--window x0,y0,x1,y1] [--dpi N]
The window is in product-frame millimetres (default: whole board plus margin).
"""
from __future__ import annotations

import sys
import tempfile
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import geometry as G  # noqa: E402
from kiserver import HW, run_cli  # noqa: E402

DEFAULT_LAYERS = "F.Cu,F.Fab,F.CrtYd,F.SilkS,Edge.Cuts,Cmts.User,Dwgs.User"


def arg(name: str, default: str) -> str:
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


def main() -> int:
    out = Path(sys.argv[1])
    layers = arg("--layers", DEFAULT_LAYERS).split(",")
    dpi = int(arg("--dpi", "400"))
    window = [float(v) for v in arg("--window", "-38,-38,38,38").split(",")]
    pcb = Path(arg("--pcb", str(HW / "airpuck.kicad_pcb")))
    with tempfile.TemporaryDirectory() as tmp:
        cmd = ["pcb", "export", "png", "-o", tmp, "--layers", layers[0], "--dpi", str(dpi), "--bg-color",
               "--drill-shape-opt", "2"]
        if len(layers) > 1:
            cmd += ["--common-layers", ",".join(layers[1:])]
        res = run_cli(*cmd, str(pcb), check=False)
        files = sorted(Path(tmp).glob("*.png"))
        if not files:
            print(res.stdout[-400:], res.stderr[-400:])
            return 1
        image = Image.open(files[0]).convert("RGB")
    scale = dpi / 25.4
    # product window -> KiCad page pixels (KiCad x = CX - x, y = CY - y)
    x0, y0 = G.to_kicad(window[2], window[3])
    x1, y1 = G.to_kicad(window[0], window[1])
    box = tuple(int(round(v * scale)) for v in (x0, y0, x1, y1))
    image = image.crop(box)
    if "--mirror" in sys.argv:          # show as seen from the display side (product top view)
        image = image.transpose(Image.FLIP_LEFT_RIGHT)
    image.save(out)
    print(out, image.size)
    return 0


if __name__ == "__main__":
    sys.exit(main())
