"""Small drawing layer over KiCad's IPC schematic API.

Symbols are placed from the project libraries; every pin gets a short wire stub
ending in a global label, a power symbol or a no-connect marker. Two-pin parts
can be chained in line with a pin. All coordinates are millimetres on the
1.27 mm connection grid, y pointing down as on the sheet.
"""
from __future__ import annotations

from dataclasses import dataclass, field

import kicode.schematic_types as st
from kicode.common_types import PageSettings, TitleBlockInfo
from kicode.geometry import Vector2
from kicode.proto.common.types import base_types_pb2 as bt
from kicode.proto.common.types import enums_pb2 as en
from kicode.proto.schematic import schematic_types_pb2 as pb

from schpost import PartSpec

GRID = 1.27
STUB = 2.54
POWER_SYMBOLS = {"GND", "+3V3", "VBUS", "+5V", "+BATT"}

_ROT = {0: pb.SSO_0, 90: pb.SSO_90, 180: pb.SSO_180, 270: pb.SSO_270}
_AWAY = {pb.SPO_RIGHT: (-1, 0), pb.SPO_LEFT: (1, 0), pb.SPO_UP: (0, 1), pb.SPO_DOWN: (0, -1)}
_SPIN = {(-1, 0): pb.SLSS_LEFT, (1, 0): pb.SLSS_RIGHT, (0, -1): pb.SLSS_UP, (0, 1): pb.SLSS_BOTTOM}
# Rotation that makes a power symbol's graphic point along `away`.
_GND_ROT = {(0, 1): 0, (1, 0): 90, (0, -1): 180, (-1, 0): 270}
_RAIL_ROT = {(0, -1): 0, (-1, 0): 90, (0, 1): 180, (1, 0): 270}

Point = tuple[float, float]


def snap(v: float) -> float:
    return round(round(v / GRID) * GRID, 4)


def rotate(v: Point, rot: int) -> Point:
    x, y = v
    return {0: (x, y), 90: (y, -x), 180: (-x, -y), 270: (-y, x)}[rot]


def vec(p: Point) -> Vector2:
    return Vector2.from_xy_mm(p[0], p[1])


@dataclass(frozen=True)
class PinRef:
    number: str
    name: str
    pos: Point
    away: Point


@dataclass
class Part:
    ref: str
    at: Point
    rot: int
    instance: object
    pins: dict[str, PinRef] = field(default_factory=dict)

    def pin(self, key: str) -> PinRef:
        """Look a pin up by number first, then by name."""
        if key in self.pins:
            return self.pins[key]
        for p in self.pins.values():
            if p.name == key:
                return p
        raise KeyError(f"{self.ref}: no pin {key!r} (have {[f'{p.number}:{p.name}' for p in self.pins.values()]})")


class Sheet:
    def __init__(self, kicad, schematic) -> None:
        self.kicad = kicad
        self.sch = schematic
        self._pending: list = []
        self._pwr = 0
        self._flg = 0
        self.parts: dict[str, Part] = {}
        self.specs: dict[str, PartSpec] = {}
        self._nets: dict[str, list[tuple[str, str]]] = {}

    # ---- document setup -------------------------------------------------
    def setup_page(self, title: str, revision: str, date: str, company: str, comments: list[str],
                   size_mm: tuple[float, float] | None = None) -> None:
        page = PageSettings()
        if size_mm is None:
            page.proto.page_size = bt.PS_A3
        else:                                   # custom sheet, e.g. A3 width with extra height
            page.proto.page_size = bt.PS_USER
            page.proto.user_page_size.CopyFrom(Vector2.from_xy_mm(*size_mm).proto)
        page.proto.orientation = bt.PO_LANDSCAPE
        self.sch.set_page_settings(page)
        block = TitleBlockInfo()
        block.title, block.revision, block.date, block.company = title, revision, date, company
        for index, text in enumerate(comments):
            block.comments[index + 1] = text
        self.sch.set_title_block(block)

    # ---- primitives -----------------------------------------------------
    def wire(self, a: Point, b: Point) -> None:
        if a == b:
            return
        w = st.SchematicLine()
        w.proto.type = pb.SLT_WIRE
        w.start, w.end = vec(a), vec(b)
        self._pending.append(w)

    def _label(self, pos: Point, net: str, direction: Point) -> None:
        lab = st.GlobalLabel()
        lab.position = vec(pos)
        lab.proto.text.text = net
        lab.proto.spin_style = _SPIN[direction]
        lab.proto.shape = pb.SLSH_PASSIVE
        self._pending.append(lab)

    def text(self, pos: Point, value: str, size: float = 1.6, bold: bool = False) -> None:
        t = st.SchematicText()
        t.position = vec(pos)
        t.value = value
        attrs = t.text.attributes
        attrs.size = Vector2.from_xy_mm(size, size)
        attrs.bold = bold
        attrs.horizontal_alignment = en.HA_LEFT
        self._pending.append(t)

    def flush(self) -> None:
        if self._pending:
            self.sch.create_items(self._pending)
            self._pending = []

    # ---- symbols --------------------------------------------------------
    def part(self, lib_id: str, ref: str, at: Point, rot: int = 0, value: str | None = None,
             fp: str | None = None, lcsc: str | None = None, mpn: str | None = None,
             dnp: bool = False, hide_value: bool = False, bom: bool = True) -> Part:
        at = (snap(at[0]), snap(at[1]))
        inst = self.sch.place_symbol_from_library(lib_id, vec(at), orientation=_ROT[rot], reference=ref)
        part = Part(ref=ref, at=at, rot=rot, instance=inst)
        for p in inst.definition.pins:
            local = (p.position.x / 1e6, p.position.y / 1e6)
            dx, dy = rotate(local, rot)
            pos = (snap(at[0] + dx), snap(at[1] + dy))
            away = rotate(_AWAY[p.orientation], rot)
            part.pins.setdefault(p.number, PinRef(p.number, p.name, pos, away))
        tidy = None
        if len(part.pins) == 2 and not ref.startswith(("#", "TP")):
            first = next(iter(part.pins.values()))
            tidy = "v" if first.away[0] == 0 else "h"
        # Properties are written into the saved file afterwards (see schpost): updating a
        # symbol through the API would detach it from its library symbol.
        self.specs[ref] = PartSpec(ref=ref, at=at, rot=rot, value=value, footprint=fp, lcsc=lcsc,
                                   mpn=mpn, dnp=dnp, hide_value=hide_value, tidy=tidy, bom=bom)
        self.parts[ref] = part
        return part

    def _power_symbol(self, pos: Point, name: str, away: Point) -> None:
        self._pwr += 1
        rot = (_GND_ROT if name == "GND" else _RAIL_ROT)[away]
        self.sch.place_symbol_from_library(f"power:{name}", vec(pos), orientation=_ROT[rot],
                                           reference=f"#PWR{self._pwr:03d}")

    def flag(self, pos: Point, net: str, direction: Point = (0, -1)) -> None:
        """PWR_FLAG on a short stub carrying `net` (tells ERC the net is powered)."""
        self._flg += 1
        pos = (snap(pos[0]), snap(pos[1]))
        self.sch.place_symbol_from_library("power:PWR_FLAG", vec(pos), reference=f"#FLG{self._flg:02d}")
        end = (snap(pos[0] + 2.54), pos[1])
        self.wire(pos, end)
        self._attach(end, net, (1, 0))

    # ---- connections ----------------------------------------------------
    def _attach(self, pos: Point, net: str, away: Point) -> None:
        if net in POWER_SYMBOLS:
            self._power_symbol(pos, net, away)
        else:
            self._label(pos, net, away if away[1] == 0 else (1, 0))

    def _record(self, net: str, ref: str, pin: str) -> None:
        self._nets.setdefault(net, []).append((ref, pin))

    def connect(self, part: Part, pin: str, net: str, length: float = STUB) -> None:
        """Stub from the pin, ending in a power symbol or global label for `net`."""
        p = part.pin(pin)
        end = (snap(p.pos[0] + p.away[0] * length), snap(p.pos[1] + p.away[1] * length))
        self.wire(p.pos, end)
        self._attach(end, net, p.away)
        self._record(net, part.ref, p.number)

    def nc(self, part: Part, *pins: str) -> None:
        for pin in pins:
            marker = st.NoConnectMarker()
            marker.position = vec(part.pin(pin).pos)
            self._pending.append(marker)

    def two(self, lib_id: str, ref: str, at: Point, a: str | None, b: str | None, rot: int = 0,
            length: float = STUB, **kw) -> Part:
        """Place a two-pin part with pin 1 on net `a` and pin 2 on net `b`."""
        part = self.part(lib_id, ref, at, rot, **kw)
        for number, net in (("1", a), ("2", b)):
            if net is not None:
                self.connect(part, number, net, length)
        return part

    def inline(self, anchor: Part, pin: str, lib_id: str, ref: str, far: str | None,
               near: str = "1", gap: float = STUB, length: float = STUB, **kw) -> Part:
        """Chain a two-pin part onto `anchor`'s pin; its other pin goes to `far`."""
        p = anchor.pin(pin)
        probe = self.sch.place_symbol_from_library(lib_id, vec((0, 0)), reference="X999")
        pins = {q.number: (q.position.x / 1e6, q.position.y / 1e6) for q in probe.definition.pins}
        self.sch.remove_items(probe)
        half = max(abs(pins[near][0]), abs(pins[near][1]))
        want = (-p.away[0] * half, -p.away[1] * half)  # near pin sits on the anchor side
        rot = next(r for r in (0, 90, 180, 270)
                   if all(abs(u - v) < 1e-6 for u, v in zip(rotate(pins[near], r), want)))
        centre = (p.pos[0] + p.away[0] * (gap + half), p.pos[1] + p.away[1] * (gap + half))
        part = self.part(lib_id, ref, centre, rot, **kw)
        self.wire(p.pos, part.pin(near).pos)
        other = next(n for n in pins if n != near)
        if far is not None:
            self.connect(part, other, far, length)
        return part
