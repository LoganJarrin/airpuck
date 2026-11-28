"""Make a routing copy of the board for the autorouter and export it as Specctra DSN.

The copy keeps the two inner planes as unfilled zones (exported as plane outlines) and drops the
outer-layer ground pours: filled pours would be exported as huge obstacle polygons.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sexpr  # noqa: E402
from kiserver import HW, run_cli  # noqa: E402

PCB = HW / "airpuck.kicad_pcb"
WORK = HW / "out" / "route"


def routing_copy(src: Path, dst: Path, keep_outer_pours: bool = False) -> None:
    tree = sexpr.load(src)
    kept = []
    for node in tree:
        if isinstance(node, list) and node and node[0] == "zone":
            layer = sexpr.child(node, "layer") or sexpr.child(node, "layers")
            outer = any(str(x) in ("F.Cu", "B.Cu") for x in layer[1:])
            is_rule = sexpr.child(node, "keepout") is not None
            if outer and not is_rule and not keep_outer_pours:
                continue
            node[:] = [c for c in node if not (isinstance(c, list) and c and c[0] == "filled_polygon")]
        kept.append(node)
    tree[:] = kept
    sexpr.save(dst, tree)
    pro = src.with_suffix(".kicad_pro")
    if pro.exists():
        dst.with_suffix(".kicad_pro").write_text(pro.read_text())


def export_dsn(pcb: Path, dsn: Path, protect: bool = True) -> None:
    res = run_cli("pcb", "export", "specctra", "-o", str(dsn), str(pcb), check=False)
    if res.returncode:
        raise RuntimeError(res.stderr[-400:] or res.stdout[-400:])
    # Everything already on the board at this point is a deliberate pre-route: tell the router not
    # to move or remove it.
    if protect:
        text = dsn.read_text()
        dsn.write_text(text.replace("(type route)", "(type protect)"))


def main() -> int:
    WORK.mkdir(parents=True, exist_ok=True)
    copy = WORK / "route_in.kicad_pcb"
    routing_copy(PCB, copy)
    export_dsn(copy, WORK / "route_in.dsn")
    text = (WORK / "route_in.dsn").read_text()
    print(f"dsn {len(text) // 1024} kB, planes: {text.count('(plane ')}, wires: {text.count('(wire ')}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
