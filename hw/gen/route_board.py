#!/usr/bin/env python3
"""Route the placed board.

  1. start from the placed snapshot (hw/out/route/placed.kicad_pcb)
  2. export a routing copy as Specctra DSN and run Freerouting on it (project-local JRE);
     the In1 ground plane is never routed on
  3. import the session back as KiCad tracks and vias
  4. add thermal vias and ground stitching where there is room (stitch.py)
Zone filling and DRC are done by check_board.py --refill.

Usage: route_board.py [--passes N] [--reuse | --continue]
  --reuse     skip the autorouter run and import the existing session file again
  --continue  start from the routed board instead of the placed one: the router keeps the tracks
              it can, finishes what is still open and may rip up and redo existing tracks
"""
from __future__ import annotations

import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import kicode.board_types as B  # noqa: E402
from kicode.geometry import Vector2  # noqa: E402
from kicode.proto.board import board_types_pb2 as bt  # noqa: E402
from kicode.proto.common.types import DocumentType  # noqa: E402

import route_prep  # noqa: E402
import sexpr  # noqa: E402
from kiserver import HW, ROOT, api_server  # noqa: E402

PCB = HW / "airpuck.kicad_pcb"
WORK = HW / "out" / "route"
PLACED = WORK / "placed.kicad_pcb"
ROUTER_DIR = ROOT / "tools" / "router"
MIN_TRACK = 0.1            # board minimum (the router necks wide tracks down at fine-pitch pads)
LAYERS = {"F.Cu": bt.BL_F_Cu, "In1.Cu": bt.BL_In1_Cu, "In2.Cu": bt.BL_In2_Cu, "B.Cu": bt.BL_B_Cu}


def mm(v: float) -> int:
    return int(round(v * 1e6))


# ---- Specctra session -----------------------------------------------------------
def parse_session(path: Path) -> tuple[list, list]:
    """Return (wires, vias): wires are (net, layer, width_mm, [(x, y), ...]) in KiCad mm,
    vias are (net, x, y, diameter_mm, drill_mm)."""
    tree = sexpr.load(path)
    routes = sexpr.child(tree, "routes")
    resolution = sexpr.child(routes, "resolution")
    per_mm = {"um": 1000.0, "mm": 1.0, "mil": 39.3701, "inch": 0.0393701}[resolution[1]] * float(resolution[2])
    wires, vias = [], []
    for net in sexpr.children(sexpr.child(routes, "network_out"), "net"):
        name = sexpr.unquote(net[1])
        for wire in sexpr.children(net, "wire"):
            path_node = sexpr.child(wire, "path")
            if path_node is None:
                continue
            layer, width = str(path_node[1]), float(path_node[2]) / per_mm
            nums = [float(v) for v in path_node[3:]]
            points = [(nums[i] / per_mm, -nums[i + 1] / per_mm) for i in range(0, len(nums), 2)]
            wires.append((name, layer, width, points))
        for via in sexpr.children(net, "via"):
            pad = sexpr.unquote(via[1])                       # e.g. Via[0-3]_600:300_um
            dia, drill = (float(v) / 1000.0 for v in pad.split("_")[1].split(":"))
            vias.append((name, float(via[2]) / per_mm, -float(via[3]) / per_mm, dia, drill))
    return wires, vias


def make_track(net, layer: int, width: float, a: tuple[float, float], b: tuple[float, float]):
    track = B.Track()
    track.start, track.end = Vector2.from_xy_mm(*a), Vector2.from_xy_mm(*b)
    track.width = mm(width)
    track.layer = layer
    track.net = net
    return track


def make_via(net, at: tuple[float, float], diameter: float, drill: float):
    via = B.Via()
    via.position = Vector2.from_xy_mm(*at)
    via.type = bt.VT_THROUGH
    via.diameter = mm(diameter)
    via.drill_diameter = mm(drill)
    via.net = net
    return via


def import_session(board, path: Path) -> tuple[int, int]:
    nets = {net.name: net for net in board.get_nets()}
    wires, vias = parse_session(path)
    existing = {(round(v.position.x / 1e4), round(v.position.y / 1e4)) for v in board.get_vias()}
    tracks = {frozenset(((round(t.start.x / 1e4), round(t.start.y / 1e4)), (round(t.end.x / 1e4), round(t.end.y / 1e4))))
              for t in board.get_tracks() if hasattr(t, "start")}
    items = []
    for name, layer, width, points in wires:
        for a, b in zip(points, points[1:]):
            key = frozenset(((round(a[0] * 100), round(a[1] * 100)), (round(b[0] * 100), round(b[1] * 100))))
            if a != b and key not in tracks:          # pre-routes come back in the session too
                items.append(make_track(nets[name], LAYERS[layer], max(width, MIN_TRACK), a, b))
    for name, x, y, dia, drill in vias:
        key = (round(x * 100), round(y * 100))
        if key not in existing:                      # the session repeats vias that were already there
            existing.add(key)
            items.append(make_via(nets[name], (x, y), dia, drill))
    for start in range(0, len(items), 400):
        board.create_items(items[start:start + 400])
    return sum(len(p) - 1 for *_x, p in wires), len(vias)


# ---- autorouter ---------------------------------------------------------------------
RULES = """(rules PCB airpuck
  (snap_angle fortyfive_degree)
  (autoroute_settings
    (fanout on)
    (autoroute on)
    (postroute on)
    (vias on)
    (via_costs 60)
    (plane_via_costs 5)
    (start_ripup_costs 100)
    (start_pass_no 1)
    (layer_rule F.Cu
      (active on) (preferred_direction horizontal)
      (preferred_direction_trace_costs 1.0) (against_preferred_direction_trace_costs 1.8))
    (layer_rule In1.Cu
      (active on) (preferred_direction vertical)
      (preferred_direction_trace_costs 80.0) (against_preferred_direction_trace_costs 80.0))
    (layer_rule In2.Cu
      (active on) (preferred_direction horizontal)
      (preferred_direction_trace_costs 4.0) (against_preferred_direction_trace_costs 6.0))
    (layer_rule B.Cu
      (active on) (preferred_direction vertical)
      (preferred_direction_trace_costs 1.0) (against_preferred_direction_trace_costs 1.8))
  )
)
"""


def run_freerouting(dsn: Path, ses: Path, passes: int) -> None:
    """Autoroute `dsn`. In1 stays a ground plane: it must remain usable so pads can drop vias into
    the plane, but traces on it are made so expensive that none are placed there (verified after
    import). In2 (3V3) takes signals only where the outer layers are full."""
    # macOS archives keep the runtime under Contents/Home, Linux ones at the top level
    candidates = [*ROUTER_DIR.glob("jdk-*/Contents/Home/bin/java"), *ROUTER_DIR.glob("jdk-*/bin/java")]
    if not candidates or not (ROUTER_DIR / "freerouting.jar").exists():
        raise SystemExit("autorouter not installed: run tools/install_router.sh")
    java = candidates[0]
    rules = dsn.with_suffix(".rules")
    rules.write_text(RULES)
    data_dir = ROOT / ".kicode" / "freerouting"            # keep its config and logs out of ~/Library
    data_dir.mkdir(parents=True, exist_ok=True)
    cmd = [str(java), "-Xmx900m", "-Djava.awt.headless=true", "-jar", str(ROUTER_DIR / "freerouting.jar"),
           "--gui.enabled=false", f"--user_data_path={data_dir}",
           "--usage_and_diagnostic_data.disable_analytics=true",
           "-de", str(dsn), "-dr", str(rules), "-do", str(ses),
           f"--router.autorouter.max_passes={passes}",
           "--router.copper_to_edge_clearance_um=450", "-mt", "1"]
    env = {**os.environ, "FREEROUTING__USAGE_AND_DIAGNOSTIC_DATA__DISABLE_ANALYTICS": "true"}
    log_path = WORK / "freerouting.log"
    with log_path.open("w") as log:
        subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, check=True, env=env)
    done = [line for line in log_path.read_text().splitlines() if "Auto-routing stage completed" in line]
    summary = done[-1].split("completed:")[-1].strip() if done else "no completion line in the log"
    print(f"freerouting: {summary[:150]}")
    if ses.exists():                               # keep every result: a later run overwrites the session
        stamp = time.strftime("%H%M%S")
        shutil.copy(ses, WORK / f"route_out_{stamp}.ses")


def main() -> int:
    passes = int(sys.argv[sys.argv.index("--passes") + 1]) if "--passes" in sys.argv else 30
    resume = "--continue" in sys.argv
    if not resume:
        shutil.copy(PLACED, PCB)
    copy, dsn, ses = WORK / "route_in.kicad_pcb", WORK / "route_in.dsn", WORK / "route_out.ses"
    if "--reuse" not in sys.argv:
        route_prep.routing_copy(PCB, copy)
        route_prep.export_dsn(copy, dsn, protect=not resume)
        run_freerouting(dsn, ses, passes)
    import stitch
    with api_server() as kicad:
        kicad.open_document(str(PCB), DocumentType.DOCTYPE_PCB)
        board = kicad.get_board()
        if resume:                                   # the session holds the complete routing
            old = [*board.get_tracks(), *board.get_vias()]
            for start in range(0, len(old), 400):
                board.remove_items(old[start:start + 400])
        segments, vias = import_session(board, ses)
        thermal, stitched = stitch.apply(board, make_via)
        board.save()
    shutil.copy(PCB, WORK / "routed.kicad_pcb")
    print(f"autorouter: {segments} track segments, {vias} vias; added {thermal} thermal and "
          f"{stitched} stitching vias")
    return 0


if __name__ == "__main__":
    sys.exit(main())
