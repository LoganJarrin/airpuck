#!/usr/bin/env python3
"""Summarise fetched footprints: fpinfo.py Lib:Name ... (pads, fab/courtyard extents)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "hw" / "gen"))
import sexpr  # noqa: E402

LIB = Path(__file__).resolve().parent.parent / "hw" / "lib" / "footprints"


def extent(root: list, layer: str) -> str:
    xs, ys = [], []
    for kind in ("fp_line", "fp_rect", "fp_poly", "fp_circle", "fp_arc"):
        for item in sexpr.children(root, kind):
            lay = sexpr.child(item, "layer")
            if not lay or lay[1] != layer:
                continue
            for tag in ("start", "end", "mid", "center"):
                p = sexpr.child(item, tag)
                if p:
                    xs.append(float(p[1])); ys.append(float(p[2]))
            pts = sexpr.child(item, "pts")
            if pts:
                for xy in sexpr.children(pts, "xy"):
                    xs.append(float(xy[1])); ys.append(float(xy[2]))
    if not xs:
        return "-"
    return f"x[{min(xs):.2f},{max(xs):.2f}] y[{min(ys):.2f},{max(ys):.2f}]"


def show(lib_id: str, verbose: bool) -> None:
    lib, name = lib_id.split(":")
    root = sexpr.load(LIB / f"{lib}.pretty" / f"{name}.kicad_mod")
    pads = []
    for pad in sexpr.children(root, "pad"):
        at, size = sexpr.child(pad, "at"), sexpr.child(pad, "size")
        pads.append((pad[1], pad[2], pad[3], float(at[1]), float(at[2]), float(size[1]), float(size[2])))
    print(f"## {lib_id}: {len(pads)} pads; fab {extent(root, 'F.Fab')}; crtyd {extent(root, 'F.CrtYd')}")
    shown = pads if verbose or len(pads) <= 8 else pads[:3] + pads[-4:]
    for p in shown:
        print(f"   pad {p[0]:>4} {p[1]:<9} {p[2]:<9} at ({p[3]:.3f},{p[4]:.3f}) size {p[5]:.2f}x{p[6]:.2f}")


args = [a for a in sys.argv[1:] if a != "-v"]
for arg in args:
    show(arg, "-v" in sys.argv)
