#!/usr/bin/env python3
"""Build hw/airpuck.kicad_pcb (placement, outline, zones) through KiCad's headless IPC API.

Stages (each can be re-run; `place` starts the board from scratch):
  place   4-layer setup, netlist import, footprint placement, outline, zones
Routing lives in route_board.py and works on the board this script saves.
"""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import kicode.board_types as B  # noqa: E402
from kicode.geometry import Angle, PolyLine, PolyLineNode, Vector2  # noqa: E402
from kicode.proto.board import board_types_pb2 as bt  # noqa: E402
from kicode.proto.common.types import DocumentType  # noqa: E402

import geometry as G  # noqa: E402
import sexpr  # noqa: E402
from kiserver import HW, ROOT, api_server  # noqa: E402
from placement import PLACEMENT  # noqa: E402

PCB = HW / "airpuck.kicad_pcb"
NETLIST = HW / "out" / "airpuck.net"
EDGE_WIDTH = 0.1


def mm(v: float) -> int:
    return int(round(v * 1e6))


def kpt(x: float, y: float) -> Vector2:
    """Product-frame point -> KiCad Vector2."""
    kx, ky = G.to_kicad(x, y)
    return Vector2.from_xy_mm(kx, ky)


def by_ref(board) -> dict:
    return {f.reference_field.text.value: f for f in board.get_footprints()}


# ---- board setup -------------------------------------------------------------
def setup_layers(board) -> None:
    enabled = board.get_enabled_layers()
    non_copper = [layer for layer in enabled if not bt.BoardLayer.Name(layer).endswith("_Cu")]
    board.set_enabled_layers(4, non_copper)


NET_CLASSES = {
    # name: (clearance, track, via diameter, via drill, nets)
    "Default": (0.15, 0.15, 0.5, 0.3, ()),
    "Power": (0.15, 0.4, 0.6, 0.3, ("VBUS", "VSYS", "VBAT", "BATT_CONN", "5V_PM", "+3V3", "GND",
                                    "BOOST_SW")),
    "Panel": (0.2, 0.25, 0.5, 0.3, ("EPD_SW", "EPD_CP", "EPD_PREVGH", "EPD_PREVGL", "EPD_VSH1",
                                    "EPD_VSH2", "EPD_VSL", "EPD_VCOM", "EPD_RESE")),
}


def setup_rules(board) -> None:
    """Board constraints for JLCPCB's 4-layer process, with margin (their limits: 0.09 mm
    track/space, 0.3 mm via drill at no surcharge, 0.2 mm copper to routed edge)."""
    rules = board.get_design_rules().rules
    c = rules.constraints
    c.min_clearance = mm(0.127)
    c.min_track_width = mm(0.1)        # necks at 0.5 mm-pitch pads; JLCPCB's limit is 0.09
    c.min_connection_width = mm(0.1)
    c.min_via_size = mm(0.45)
    c.min_through_drill = mm(0.3)
    c.min_via_annular_width = mm(0.075)
    c.hole_clearance = mm(0.25)
    c.hole_to_hole_min = mm(0.25)
    c.copper_edge_clearance = mm(0.3)
    c.min_silk_text_height = mm(0.8)
    c.min_silk_text_thickness = mm(0.12)
    c.min_resolved_spokes = 1
    board.set_design_rules(rules)


def write_net_classes(pro_path: Path) -> None:
    """Net classes go straight into the project file: the headless API server rejects
    project-level calls for a board document in this KiCad build."""
    project = json.loads(pro_path.read_text())
    settings = project.setdefault("net_settings", {})
    template = dict(next(c for c in settings["classes"] if c["name"] == "Default"))
    classes, patterns = [], []
    for name, (clearance, track, via, drill, nets) in NET_CLASSES.items():
        entry = dict(template, name=name, clearance=clearance, track_width=track, via_diameter=via,
                     via_drill=drill)
        if name != "Default":
            entry["priority"] = len(classes)
        classes.append(entry)
        patterns += [{"netclass": name, "pattern": net} for net in nets]
    settings["classes"] = classes
    settings["netclass_patterns"] = patterns
    # Footprints that carry their own keep-out zone (module antenna, T/RH sensor) always differ
    # from the library copy once the zone is cut down to this board's four copper layers.
    project["board"]["design_settings"]["rule_severities"]["lib_footprint_mismatch"] = "ignore"
    pro_path.write_text(json.dumps(project, indent=2) + "\n")


# ---- placement ---------------------------------------------------------------
def place(board) -> list[str]:
    fps = by_ref(board)
    park_index = 0
    unplaced = []
    for ref in sorted(fps, key=lambda r: (r.rstrip("0123456789"), int("".join(c for c in r if c.isdigit()) or 0))):
        fp = fps[ref]
        if ref not in PLACEMENT:
            unplaced.append(ref)
            col, row = park_index % 6, park_index // 6
            fp.position = Vector2.from_xy_mm(G.CX + 45 + col * 9, G.CY - 35 + row * 6)
            board.update_items(fp)
            park_index += 1
            continue
        x, y, rot, side = PLACEMENT[ref]
        fp.position = kpt(x, y)
        board.update_items(fp)
        if side == "D":
            board.flip_items(fp)
            fp = next(f for f in board.get_footprints() if f.id == fp.id)
        fp.orientation = Angle.from_degrees(rot)
        board.update_items(fp)
    return unplaced


PLANE_NETS = {"GND", "+3V3"}


def orient_two_pad_parts(board) -> int:
    """Turn R/C/L/D parts end-for-end where that brings their pads closer to what they connect to."""
    fps = by_ref(board)
    pads_by_net: dict[str, list[tuple[str, float, float]]] = {}
    for ref, fp in fps.items():
        for pad in fp.definition.pads:
            if pad.net.name and pad.net.name not in PLANE_NETS:
                pads_by_net.setdefault(pad.net.name, []).append((ref, pad.position.x / 1e6, pad.position.y / 1e6))

    def cost(ref: str, pads: list[tuple[str, float, float]]) -> float:
        total = 0.0
        for net, x, y in pads:
            others = [(ox, oy) for oref, ox, oy in pads_by_net.get(net, []) if oref != ref]
            if others:
                total += min(math.hypot(x - ox, y - oy) for ox, oy in others)
        return total

    turned = 0
    for ref, fp in fps.items():
        if ref not in PLACEMENT or ref[0] not in "RCLD" or len(fp.definition.pads) != 2:
            continue
        cx, cy = fp.position.x / 1e6, fp.position.y / 1e6
        now = [(p.net.name, p.position.x / 1e6, p.position.y / 1e6) for p in fp.definition.pads]
        flipped = [(net, 2 * cx - x, 2 * cy - y) for net, x, y in now]
        if cost(ref, flipped) + 1e-6 < cost(ref, now):
            fp.orientation = Angle.from_degrees((fp.orientation.degrees + 180) % 360)
            board.update_items(fp)
            turned += 1
    return turned


# ---- outline -----------------------------------------------------------------
def _edge(item):
    item.layer = bt.BL_Edge_Cuts
    item.attributes.stroke.width = mm(EDGE_WIDTH)
    return item


def segment(a, b, layer, width):
    """Graphic line between two product-frame points (the from_coords helpers are broken in this KiPy)."""
    seg = B.BoardSegment()
    seg.start, seg.end = kpt(*a), kpt(*b)
    seg.layer = layer
    seg.attributes.stroke.width = mm(width)
    return seg


def circle(centre, radius, layer, width):
    item = B.BoardCircle()
    item.center = kpt(*centre)
    item.radius_point = kpt(centre[0] + radius, centre[1])
    item.layer = layer
    item.attributes.stroke.width = mm(width)
    return item


def _seg(a, b):
    return segment(a, b, bt.BL_Edge_Cuts, EDGE_WIDTH)


def _arc(a, mid, b):
    arc = B.BoardArc()
    arc.start, arc.mid, arc.end = kpt(*a), kpt(*mid), kpt(*b)
    return _edge(arc)


def _polar(r: float, deg: float) -> tuple[float, float]:
    return (r * math.cos(math.radians(deg)), r * math.sin(math.radians(deg)))


def _slot(cx: float, cy: float, w: float, h: float) -> list:
    """Rounded slot (stadium), long axis along x."""
    r = h / 2
    x0, x1 = cx - w / 2 + r, cx + w / 2 - r
    return [
        _seg((x0, cy + r), (x1, cy + r)),
        _arc((x1, cy + r), (x1 + r, cy), (x1, cy - r)),
        _seg((x1, cy - r), (x0, cy - r)),
        _arc((x0, cy - r), (x0 - r, cy), (x0, cy + r)),
    ]


def _left_angle(y: float) -> float:
    """Angle (degrees, 180..270) at which the board circle passes height y on the left-hand side."""
    return 180 + math.degrees(math.asin(-y / G.R_PCB))


def _edge_slot(yc: float) -> list:
    """Slot cut in from the left board edge along y = yc, ending in a half circle at ARM_SLOT_X_END.
    Drawn in the direction the outline travels (counter-clockwise, so from its upper to its lower edge)."""
    r = G.ARM_SLOT_W / 2
    xe = G.ARM_SLOT_X_END
    return [
        _seg(_polar(G.R_PCB, _left_angle(yc + r)), (xe, yc + r)),
        _arc((xe, yc + r), (xe + r, yc), (xe, yc - r)),
        _seg((xe, yc - r), _polar(G.R_PCB, _left_angle(yc - r))),
    ]


def outline(board) -> None:
    R = G.R_PCB
    # angles (degrees, product frame) where the circle meets the USB flat and the antenna notch
    flat = math.degrees(math.asin(G.USB_FLAT_Y / R))             # flat spans [flat, 180 - flat]
    notch = math.degrees(math.asin(G.ANT_NOTCH_HALF / R))        # notch spans [-notch, +notch]
    nx, nh, nr = G.ANT_NOTCH_X, G.ANT_NOTCH_HALF, G.ANT_NOTCH_R
    half = G.ARM_SLOT_W / 2
    # angles where the four slot edges meet the circle, in the order the outline passes them
    arm = [_left_angle(y) for y in (G.ARM_SLOT_Y[0] + half, G.ARM_SLOT_Y[0] - half,
                                    G.ARM_SLOT_Y[1] + half, G.ARM_SLOT_Y[1] - half)]
    items = [
        # circle from the notch (upper corner) counter-clockwise to the flat
        _arc(_polar(R, notch), _polar(R, (notch + flat) / 2), _polar(R, flat)),
        _seg(_polar(R, flat), _polar(R, 180 - flat)),
        # down the left-hand side to the isolation arm; its two slots open the outline here
        _arc(_polar(R, 180 - flat), _polar(R, (180 - flat + arm[0]) / 2), _polar(R, arm[0])),
        *_edge_slot(G.ARM_SLOT_Y[0]),
        _arc(_polar(R, arm[1]), _polar(R, (arm[1] + arm[2]) / 2), _polar(R, arm[2])),     # the arm's free end
        *_edge_slot(G.ARM_SLOT_Y[1]),
        # round the front of the board back to the notch (lower corner)
        _arc(_polar(R, arm[3]), _polar(R, (arm[3] + 360 - notch) / 2), _polar(R, 360 - notch)),
        # antenna notch with radiused inside corners
        _seg(_polar(R, -notch), (nx + nr, -nh)),
        _arc((nx + nr, -nh), (nx + nr - nr * math.cos(math.radians(45)), -nh + nr - nr * math.sin(math.radians(45))),
             (nx, -nh + nr)),
        _seg((nx, -nh + nr), (nx, nh - nr)),
        _arc((nx, nh - nr), (nx + nr - nr * math.cos(math.radians(45)), nh - nr + nr * math.sin(math.radians(45))),
             (nx + nr, nh)),
        _seg((nx + nr, nh), _polar(R, notch)),
    ]
    items += _slot(G.SLOT_C[0], G.SLOT_C[1], G.SLOT_W, G.SLOT_H)
    board.create_items(items)


# ---- copper zones --------------------------------------------------------------------
ZONES = (
    # layer, net, priority
    (bt.BL_F_Cu, "GND", 0),
    (bt.BL_In1_Cu, "GND", 0),      # solid reference plane next to the component side
    (bt.BL_In2_Cu, "+3V3", 0),     # 3.3 V plane
    (bt.BL_B_Cu, "GND", 0),
)


def pour_outline() -> list[tuple[float, float]]:
    """Board disc, leaving out the isolation arm and its slots so no plane carries heat onto it."""
    radius = G.R_PCB + 0.5                       # KiCad trims the pour back from the board edge
    cut_x, y_min, y_max = G.arm_zone()
    points: list[tuple[float, float]] = []
    inside_cut = False
    for step in range(360):
        angle = math.radians(step)
        x, y = radius * math.cos(angle), radius * math.sin(angle)
        in_cut = x < 0 and y_min < y < y_max
        if in_cut and not inside_cut:            # walking counter-clockwise: enters at the upper edge
            points.append((-math.sqrt(radius**2 - y_max**2), y_max))
            points.append((cut_x, y_max))
            points.append((cut_x, y_min))
            points.append((-math.sqrt(radius**2 - y_min**2), y_min))
        inside_cut = in_cut
        if not in_cut:
            points.append((x, y))
    return points


def zones(board) -> None:
    nets = {net.name: net for net in board.get_nets()}
    outline_pts = pour_outline()
    items = []
    for layer, net, priority in ZONES:
        zone = B.Zone()
        zone.type = bt.ZT_COPPER
        zone.layers = [layer]
        line = PolyLine()
        for x, y in outline_pts:
            line.append(PolyLineNode.from_point(kpt(x, y)))
        line.closed = True
        zone.proto.outline.polygons.add()
        zone.outline.outline = line
        zone.net = nets[net]
        zone.name = f"{net}_{bt.BoardLayer.Name(layer)[3:]}"
        zone.priority = priority
        zone.clearance = mm(0.2)
        zone.min_thickness = mm(0.2)
        zone.island_mode = bt.IRM_ALWAYS
        zone.border_style = bt.ZBS_DIAGONAL_EDGE
        zone.border_hatch_pitch = mm(0.5)
        items.append(zone)
    board.create_items(items)
    board.refill_zones()


def _keepout(points: list[tuple[float, float]], name: str):
    """Rule area on all copper layers that keeps tracks and vias (not pours) away."""
    zone = B.Zone()
    zone.type = bt.ZT_RULE_AREA
    zone.layers = [bt.BL_F_Cu, bt.BL_In1_Cu, bt.BL_In2_Cu, bt.BL_B_Cu]
    line = PolyLine()
    for x, y in points:
        line.append(PolyLineNode.from_point(kpt(x, y)))
    line.closed = True
    zone.proto.outline.polygons.add()
    zone.outline.outline = line
    zone.name = name
    settings = zone.proto.rule_area_settings
    settings.keepout_tracks = True
    settings.keepout_vias = True
    return zone


def slot_keepouts(board) -> None:
    """Keep routed copper 0.5 mm off the milled slots (the autorouter only knows the board edge)."""
    e = 0.5
    sx, sy = G.SLOT_C
    hw, hh = G.SLOT_W / 2 + e, G.SLOT_H / 2 + e
    fpc = [(sx - hw, sy - hh), (sx + hw, sy - hh), (sx + hw, sy + hh), (sx - hw, sy + hh)]
    r = G.ARM_SLOT_W / 2 + e
    x0, x1 = -G.R_PCB - 1.0, G.ARM_SLOT_X_END + r
    arm = [_keepout([(x0, yc - r), (x1, yc - r), (x1, yc + r), (x0, yc + r)], f"arm slot edge {index}")
           for index, yc in enumerate(G.ARM_SLOT_Y, 1)]
    board.create_items([_keepout(fpc, "FPC slot edge"), *arm])


# ---- silkscreen ---------------------------------------------------------------------------
def _text(value: str, at: tuple[float, float], layer: int, size: float = 0.9, angle: float = 0.0):
    text = B.BoardText()
    text.layer = layer
    text.position = kpt(*at)
    text.value = value
    attrs = text.attributes
    attrs.size = Vector2.from_xy_mm(size, size)
    attrs.stroke_width = mm(max(0.12, size * 0.15))
    attrs.mirrored = layer == bt.BL_B_SilkS
    if angle:
        attrs.angle = angle
    return text


TEST_PAD_LABELS = {"TP1": "3V3", "TP2": "GND", "TP3": "SYS", "TP4": "BAT", "TP5": "5V", "TP6": "BUS",
                   "TP7": "TX", "TP8": "RX", "TP9": "EN", "TP10": "BT", "TP11": "15"}


def silkscreen(board) -> None:
    """Reference designators stay on the fabrication layers only (the board is too dense for
    readable 0402 labels); the silkscreen carries what a person assembling the puck needs."""
    for fp in board.get_footprints():
        if fp.reference_field.visible:
            fp.reference_field.visible = False
            board.update_items(fp)
    front, back = bt.BL_F_SilkS, bt.BL_B_SilkS
    items = [
        # component side
        _text("AirPuck rev B", (-8.0, 13.0), front, 1.2),
        _text("2026-11", (-8.0, 10.8), front, 0.9),
        _text("BATT 1S LiPo", (-12.5, 8.0), front, 0.9),
        _text("+", (-30.6, 9.0), front, 1.4),
        _text("-", (-30.6, 6.9), front, 1.4),
        _text("PM SENSOR", (-11.5, -27.6), front, 0.9),
        _text("5V", (7.9, -30.2), front, 0.9),
        _text("GND", (-8.4, -30.2), front, 0.9),
        # display side
        _text("RESET", (-31.3, 2.0), back, 0.9, 90),
        _text("BOOT", (-31.3, 10.0), back, 0.9, 90),
        _text("USER", (6.5, -29.0), back, 0.9),
        _text("JLCJLCJLCJLC", (0.0, 9.0), back, 1.0),          # JLCPCB prints its order number here
        _text("E-PAPER: TAIL DOWN THE SLOT", (0.0, -14.0), back, 0.9),
    ]
    for ref, label in TEST_PAD_LABELS.items():
        x, y, _rot, _side = PLACEMENT[ref]
        items.append(_text(label, (x, y + 1.35), back, 0.8))
    # corner marks for the e-paper glass
    x0, y0, x1, y1 = G.epd_glass_rect()
    for cx, cy, dx, dy in ((x0, y0, 1, 1), (x1, y0, -1, 1), (x0, y1, 1, -1), (x1, y1, -1, -1)):
        items.append(segment((cx, cy), (cx + 3 * dx, cy), back, 0.15))
        # 2 mm where a 3 mm mark would run into the sensor arm's upper slot
        length = 2.0 if G.in_arm_zone(cx, cy) else 3.0
        items.append(segment((cx, cy), (cx, cy + length * dy), back, 0.15))
    board.create_items(items)


def _arm_lanes() -> tuple:
    """Lanes from the SHT4x pads (0.8 mm pitch, rows 0.4 mm either side of the centre) along the arm."""
    sx, sy = G.ARM_SENSOR
    east, west, top, bottom, end = sx + 0.7, sx - 0.7, sy + 0.4, sy - 0.4, G.ARM_LANES_END_X
    cap = G.ARM_CAP_X
    return (
        ("SHT_GND", "F.Cu", 0.15, ((cap, sy + 0.48), (west, top), (west, sy + 1.0), (end, sy + 1.0))),
        ("I2C_SDA", "F.Cu", 0.15, ((east, top), (end, top))),
        ("I2C_SCL", "F.Cu", 0.15, ((east, bottom), (end, bottom))),
        ("SHT_VDD", "F.Cu", 0.15, ((cap, sy - 0.48), (west, bottom), (west, sy - 1.0), (end, sy - 1.0))),
    )


ARM_LANES = _arm_lanes()

# Tracks drawn before autorouting and passed to the router as fixed (product frame). These are spots
# where the router repeatedly boxed itself in: (net, layer, width, points). Vias: (net, x, y).
PRE_ROUTES = (
    # boost switch node: out of the middle pin, round the GND pin's escape, straight into L1
    ("BOOST_SW", "F.Cu", 0.3, ((12.79, -19.0), (12.25, -19.0))),
    ("BOOST_SW", "F.Cu", 0.4, ((12.25, -19.0), (11.9, -19.35), (11.9, -21.5))),
    # LDO enable to its input, through the 0.95 mm gap between the pad columns under the body
    ("VSYS", "F.Cu", 0.3, ((14.66, -11.25), (15.8, -11.25), (15.8, -13.15), (14.66, -13.15))),
    # the sensor arm: four straight lanes, one per sensor pad, so none boxes in another. GND and
    # VDD leave the tip-side pads (beside C24) and run above and below; SDA and SCL leave the
    # root-side pads straight along their rows. The router joins the lane ends near the root.
    *ARM_LANES,
    # ground test pad, which sits in a ring of other test pads, gets its own via
    ("GND", "B.Cu", 0.3, ((22.0, 9.5), (22.0, 11.0))),
)
# ground pins whose only other link would be a sliver of pour too thin to etch:
# the boost converter's GND pin drops to its own via; USB-C A12/B1 joins the plated shield tab
PRE_ROUTES += (
    ("GND", "F.Cu", 0.3, ((12.79, -19.5), (12.79, -20.3))),
    ("GND", "F.Cu", 0.3, ((3.25, 27.9), (4.32, 28.27))),
    ("GND", "F.Cu", 0.3, ((-3.25, 27.9), (-4.32, 28.27))),     # and A1/B12 to the other shield tab
)
PRE_VIAS = (("GND", 22.0, 11.0), ("GND", 12.79, -20.3))


def pre_route(pcb_path: Path) -> int:
    """Write PRE_ROUTES / PRE_VIAS into the saved board file."""
    import uuid
    tree = sexpr.load(pcb_path)
    added = 0
    for net, layer, width, points in PRE_ROUTES:
        for a, b in zip(points, points[1:]):
            (ax, ay), (bx, by) = G.to_kicad(*a), G.to_kicad(*b)
            tree.append(["segment", ["start", str(ax), str(ay)], ["end", str(bx), str(by)], ["width", str(width)],
                         ["layer", sexpr.quote(layer)], ["net", sexpr.quote(net)], ["uuid", sexpr.quote(str(uuid.uuid4()))]])
            added += 1
    for net, x, y in PRE_VIAS:
        kx, ky = G.to_kicad(x, y)
        tree.append(["via", ["at", str(kx), str(ky)], ["size", "0.6"], ["drill", "0.3"],
                     ["layers", sexpr.quote("F.Cu"), sexpr.quote("B.Cu")], ["net", sexpr.quote(net)],
                     ["uuid", sexpr.quote(str(uuid.uuid4()))]])
        added += 1
    sexpr.save(pcb_path, tree)
    return added


def mark_plane_layers(pcb_path: Path) -> None:
    """Tag the inner layers as power planes (the Specctra export tells the autorouter to keep
    signals off them)."""
    text = pcb_path.read_text()
    for name in ("In1.Cu", "In2.Cu"):
        text = text.replace(f'"{name}" signal', f'"{name}" power')
    pcb_path.write_text(text)


# ---- reference drawings (not manufactured) ----------------------------------------
def _user_rect(rect, layer, width=0.12):
    x0, y0, x1, y1 = rect
    out = []
    for a, b in (((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))):
        out.append(segment(a, b, layer, width))
    return out


def reference_drawings(board) -> None:
    items = []
    items += _user_rect(G.epd_glass_rect(), bt.BL_Dwgs_User)        # e-paper glass (display side)
    half = G.EPD_ACTIVE / 2
    cx, cy = G.EPD_ACTIVE_C
    items += _user_rect((cx - half, cy - half, cx + half, cy + half), bt.BL_Dwgs_User)
    items += _user_rect(G.BATTERY_RECT, bt.BL_Cmts_User)            # battery bay (under the board)
    items += _user_rect(G.SPS30_RECT, bt.BL_Eco1_User)              # SPS30 on the enclosure floor
    for radius, layer in ((G.COMPONENT_KEEP_R, bt.BL_Cmts_User), (G.DISPLAY_KEEP_R, bt.BL_Dwgs_User)):
        items.append(circle((0, 0), radius, layer, 0.08))
    board.create_items(items)


def dump_pads(board, refs: list[str]) -> None:
    fps = by_ref(board)
    for ref in refs:
        fp = fps[ref]
        rows = []
        for pad in fp.definition.pads:
            x, y = G.to_product(pad.position.x / 1e6, pad.position.y / 1e6)
            rows.append(f"{pad.number}:{pad.net.name or '-'}@({x:.2f},{y:.2f})")
        print(f"{ref} [{bt.BoardLayer.Name(fp.layer)} {fp.orientation.degrees:.0f}]: " + "  ".join(rows))


def stage_place() -> int:
    if PCB.exists():
        PCB.unlink()
    with api_server() as kicad:
        kicad.create_document(str(PCB), DocumentType.DOCTYPE_PCB)
        kicad.load_all_libraries()
        kicad.wait_for_libraries()
        board = kicad.get_board()
        setup_layers(board)
        setup_rules(board)
        result = board.import_netlist(str(NETLIST))
        print(f"netlist: {result.new_footprint_count} footprints, {result.error_count} errors, "
              f"{result.warning_count} warnings")
        for line in result.report.splitlines():
            if "arning" in line or "rror" in line:
                print("   ", line[:160])
        unplaced = place(board)
        print(f"turned {orient_two_pad_parts(board)} two-pad parts end-for-end")
        outline(board)
        reference_drawings(board)
        zones(board)
        slot_keepouts(board)
        silkscreen(board)
        if "--pads" in sys.argv:
            dump_pads(board, sys.argv[sys.argv.index("--pads") + 1].split(","))
        board.save()
    write_net_classes(HW / "airpuck.kicad_pro")
    mark_plane_layers(PCB)
    print(f"pre-routed {pre_route(PCB)} tracks and vias")
    snapshot = HW / "out" / "route" / "placed.kicad_pcb"
    snapshot.parent.mkdir(parents=True, exist_ok=True)
    snapshot.write_text(PCB.read_text())
    print(f"wrote {PCB}; unplaced: {len(unplaced)} {' '.join(unplaced)}")
    G.export_interface(ROOT / "mech" / "board_interface.json", {})
    return 0


if __name__ == "__main__":
    stage = sys.argv[1] if len(sys.argv) > 1 else "place"
    sys.exit({"place": stage_place}[stage]())
