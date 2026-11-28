"""Apply per-part properties to a schematic written through the IPC API.

Updating a placed symbol through the API detaches it from its library symbol
(KiCad stores a renamed private copy), so values, footprints and sourcing
fields are written into the saved file here instead.
"""
from __future__ import annotations

import copy
from dataclasses import dataclass
from pathlib import Path

import sexpr
from sexpr import QStr, quote


@dataclass(frozen=True)
class PartSpec:
    ref: str
    at: tuple[float, float]
    rot: int
    value: str | None = None
    footprint: str | None = None
    lcsc: str | None = None
    mpn: str | None = None
    dnp: bool = False
    hide_value: bool = False
    tidy: str | None = None       # "v" / "h": two-pin part drawn vertical / horizontal
    bom: bool = True              # False: test points, holes (no part to buy or place)


def _prop(symbol: list, name: str) -> list | None:
    for prop in sexpr.children(symbol, "property"):
        if sexpr.unquote(prop[1]) == name:
            return prop
    return None


def _set_flag(prop: list, tag: str, value: str) -> None:
    node = sexpr.child(prop, tag)
    if node is None:
        prop.insert(4, [tag, value])
    else:
        node[1] = value


def _set_text_style(prop: list, at: tuple[float, float], angle: int, size: float, justify: str | None) -> None:
    sexpr.child(prop, "at")[1:] = [f"{at[0]:.4f}", f"{at[1]:.4f}", str(angle)]
    effects = sexpr.child(prop, "effects")
    sexpr.child(sexpr.child(effects, "font"), "size")[1:] = [f"{size}", f"{size}"]
    effects[:] = [item for item in effects if not (isinstance(item, list) and item[0] == "justify")]
    if justify:
        effects.append(["justify", justify])


def _add_hidden(symbol: list, name: str, value: str, at: tuple[float, float]) -> None:
    template = copy.deepcopy(_prop(symbol, "Footprint"))
    template[1], template[2] = QStr(name), quote(value)
    sexpr.child(template, "at")[1:] = [f"{at[0]:.4f}", f"{at[1]:.4f}", "0"]
    _set_flag(template, "hide", "yes")
    last = max(i for i, item in enumerate(symbol) if isinstance(item, list) and item[0] == "property")
    symbol.insert(last + 1, template)


def apply(path: Path, specs: dict[str, PartSpec]) -> int:
    """Rewrite `path` with the given part properties; returns the number of symbols touched."""
    tree = sexpr.load(path)
    touched = 0
    for symbol in sexpr.children(tree, "symbol"):
        ref_prop = _prop(symbol, "Reference")
        spec = specs.get(sexpr.unquote(ref_prop[2])) if ref_prop else None
        if spec is None:
            continue
        touched += 1
        value_prop, fp_prop = _prop(symbol, "Value"), _prop(symbol, "Footprint")
        if spec.value is not None:
            value_prop[2] = quote(spec.value)
        if spec.footprint is not None:
            fp_prop[2] = quote(spec.footprint)
        for name, text in (("LCSC", spec.lcsc), ("MPN", spec.mpn)):
            if text:
                _add_hidden(symbol, name, text, spec.at)
        if spec.dnp:
            sexpr.child(symbol, "dnp")[1] = "yes"
        if not spec.bom:
            sexpr.child(symbol, "in_bom")[1] = "no"
            sexpr.child(symbol, "in_pos_files")[1] = "no"
        if spec.hide_value:
            _set_flag(value_prop, "hide", "yes")
        if spec.tidy:
            angle = 0 if spec.rot in (0, 180) else 90
            x, y = spec.at
            if spec.tidy == "v":
                just = "left" if spec.rot in (0, 90) else "right"
                _set_text_style(ref_prop, (x + 1.9, y - 1.2), angle, 1.0, just)
                _set_text_style(value_prop, (x + 1.9, y + 1.2), angle, 1.0, just)
            else:
                _set_text_style(ref_prop, (x, y - 2.3), angle, 1.0, None)
                _set_text_style(value_prop, (x, y + 2.3), angle, 1.0, None)
    sexpr.save(path, tree)
    return touched
