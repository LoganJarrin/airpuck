"""Ground vias added after routing: thermal vias under exposed pads and plane stitching.

Every candidate is checked against the copper already on the board (pads, tracks, vias) and the
board edges, so only vias with comfortable clearance are placed. Product-frame millimetres.
"""
from __future__ import annotations

import math

import geometry as G

VIA_DIA, VIA_DRILL = 0.5, 0.3
MARGIN = 0.25                       # copper-to-copper spacing kept around a new via
GRID = 4.0                          # stitching pitch

# (reference, offsets from the part centre) -- vias inside the part's own ground pad
PAD_VIAS = {
    "U2": [(-0.4, -0.4), (0.4, 0.4)],
    "U4": [(-0.99, -0.99), (0.99, 0.99), (-0.99, 0.99), (0.99, -0.99)],
}


def _seg_dist(p, a, b) -> float:
    (px, py), (ax, ay), (bx, by) = p, a, b
    dx, dy = bx - ax, by - ay
    if dx == 0 and dy == 0:
        return math.hypot(px - ax, py - ay)
    t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy)))
    return math.hypot(px - ax - t * dx, py - ay - t * dy)


def _rect_dist(p, rect) -> float:
    x0, y0, x1, y1 = rect
    dx = max(x0 - p[0], 0.0, p[0] - x1)
    dy = max(y0 - p[1], 0.0, p[1] - y1)
    return math.hypot(dx, dy)


def _inside_board(p) -> bool:
    x, y = p
    edge = VIA_DIA / 2 + 0.5
    if math.hypot(x, y) > G.R_PCB - edge or y > G.USB_FLAT_Y - edge:
        return False
    if x > G.ANT_NOTCH_X - 1.2 and abs(y) < 22.0:           # module antenna keep-out
        return False
    sx, sy = G.SLOT_C
    if abs(x - sx) < G.SLOT_W / 2 + edge and abs(y - sy) < G.SLOT_H / 2 + edge:
        return False
    if G.in_arm_zone(x, y, edge):                             # isolation arm: no copper beyond its traces
        return False
    return all(math.hypot(x - hx, y - hy) > G.MOUNT_DRILL / 2 + 2.0 for hx, hy in G.MOUNT_HOLES)


class Copper:
    """Snapshot of pads, tracks and vias used for clearance checks (all layers lumped together)."""

    def __init__(self, board) -> None:
        self.pads = []                                       # (rect, net)
        for fp in board.get_footprints():
            for pad in fp.definition.pads:
                size = _pad_size(pad)
                x, y = G.to_product(pad.position.x / 1e6, pad.position.y / 1e6)
                half = max(size) / 2                         # square bound: orientation-proof
                self.pads.append(((x - half, y - half, x + half, y + half), pad.net.name))
        self.tracks = []                                     # (a, b, half width, net)
        for t in board.get_tracks():
            a = G.to_product(t.start.x / 1e6, t.start.y / 1e6)
            b = G.to_product(t.end.x / 1e6, t.end.y / 1e6)
            self.tracks.append((a, b, t.width / 2e6, t.net.name))
        self.vias = []                                       # (centre, radius)
        for v in board.get_vias():
            self.vias.append((G.to_product(v.position.x / 1e6, v.position.y / 1e6), v.diameter / 2e6))

    def clear(self, p, own_pad_net: str | None = None, via_gap: float = 0.45) -> bool:
        r = VIA_DIA / 2
        for rect, net in self.pads:
            d = _rect_dist(p, rect)
            if own_pad_net is not None and net == own_pad_net:
                continue                                     # same net: the via may sit in or beside the pad
            if d < r + MARGIN + (1.0 if net == "" else 0.0):     # extra room round fiducials and holes
                return False
        for a, b, half, net in self.tracks:
            if own_pad_net is not None and net == own_pad_net:
                continue
            if _seg_dist(p, a, b) < r + half + MARGIN:
                return False
        return all(math.hypot(p[0] - c[0], p[1] - c[1]) >= r + cr + via_gap for c, cr in self.vias)

    def add_via(self, p) -> None:
        self.vias.append((p, VIA_DIA / 2))


def _pad_size(pad) -> tuple[float, float]:
    """Largest copper extent of a pad (mm); falls back to a generous default."""
    try:
        layers = pad.padstack.copper_layers
        sizes = [(layer.size.x / 1e6, layer.size.y / 1e6) for layer in layers]
        if sizes:
            return max(sizes, key=lambda s: s[0] * s[1])
    except Exception:
        pass
    return (2.0, 2.0)


def apply(board, make_via) -> tuple[int, int]:
    nets = {net.name: net for net in board.get_nets()}
    parts = {f.reference_field.text.value: f for f in board.get_footprints()}
    copper = Copper(board)
    items, thermal = [], 0
    for ref, offsets in PAD_VIAS.items():
        cx, cy = G.to_product(parts[ref].position.x / 1e6, parts[ref].position.y / 1e6)
        for dx, dy in offsets:
            p = (cx + dx, cy + dy)
            if copper.clear(p, own_pad_net="GND", via_gap=0.25):
                items.append(make_via(nets["GND"], G.to_kicad(*p), VIA_DIA, VIA_DRILL))
                copper.add_via(p)
                thermal += 1
    stitched = 0
    steps = int(G.R_PCB // GRID)
    for iy in range(-steps, steps + 1):
        for ix in range(-steps, steps + 1):
            p = (ix * GRID + (GRID / 2 if iy % 2 else 0.0), iy * GRID)
            if _inside_board(p) and copper.clear(p):
                items.append(make_via(nets["GND"], G.to_kicad(*p), VIA_DIA, VIA_DRILL))
                copper.add_via(p)
                stitched += 1
    if items:
        board.create_items(items)
    return thermal, stitched
