#!/usr/bin/env python3
"""List the copper near a point (product frame): pads, track segments and vias with layer and net.
Usage: probe.py X Y [RADIUS]"""
from __future__ import annotations

import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import sexpr  # noqa: E402
from kiserver import HW  # noqa: E402
from make_viewer import board_pads  # noqa: E402


def seg_distance(px, py, ax, ay, bx, by) -> float:
    dx, dy = bx - ax, by - ay
    t = 0.0 if dx == dy == 0 else max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy)))
    return math.hypot(px - ax - t * dx, py - ay - t * dy)


def main() -> int:
    x, y = float(sys.argv[1]), float(sys.argv[2])
    radius = float(sys.argv[3]) if len(sys.argv) > 3 else 2.0
    kx, ky = 100 - x, 100 - y
    for pad in board_pads():
        d = math.hypot(pad.x - kx, pad.y - ky)
        if d <= radius:
            print(f"pad   {pad.ref}.{pad.number:<3} {'F' if pad.side == 'C' else 'B'}.Cu  ({100 - pad.x:7.2f},{100 - pad.y:7.2f})  {pad.net}")
    tree = sexpr.load(HW / "airpuck.kicad_pcb")
    for seg in sexpr.children(tree, "segment"):
        a, b = sexpr.child(seg, "start"), sexpr.child(seg, "end")
        ax, ay, bx, by = float(a[1]), float(a[2]), float(b[1]), float(b[2])
        if seg_distance(kx, ky, ax, ay, bx, by) <= radius:
            print(f"track {sexpr.unquote(sexpr.child(seg, 'layer')[1]):5} w{float(sexpr.child(seg, 'width')[1]):.2f} "
                  f"({100 - ax:7.2f},{100 - ay:7.2f})->({100 - bx:7.2f},{100 - by:7.2f})  {sexpr.unquote(sexpr.child(seg, 'net')[-1])}")
    for via in sexpr.children(tree, "via"):
        at = sexpr.child(via, "at")
        if math.hypot(float(at[1]) - kx, float(at[2]) - ky) <= radius:
            print(f"via   d{float(sexpr.child(via, 'size')[1]):.2f}   ({100 - float(at[1]):7.2f},{100 - float(at[2]):7.2f})  {sexpr.unquote(sexpr.child(via, 'net')[-1])}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
