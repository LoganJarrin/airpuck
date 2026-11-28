#!/usr/bin/env python3
"""Print pin tables and key properties of fetched library symbols: sympins.py Lib:Name ..."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "hw" / "gen"))
import sexpr  # noqa: E402

LIB = Path(__file__).resolve().parent.parent / "hw" / "lib" / "symbols"


def show(lib_id: str) -> None:
    lib, name = lib_id.split(":")
    root = sexpr.load(LIB / f"{lib}.kicad_symdir" / f"{name}.kicad_sym")
    for sym in sexpr.children(root, "symbol"):
        ext = sexpr.child(sym, "extends")
        props = {p[1]: p[2] for p in sexpr.children(sym, "property")}
        print(f"## {lib}:{sym[1]} extends={ext[1] if ext else None} fp={props.get('Footprint')!r}")
        pins = []
        for pin in sexpr.walk(sym, "pin"):
            if len(pin) < 3 or not isinstance(pin[1], str):
                continue
            at = sexpr.child(pin, "at")
            nm, num = sexpr.child(pin, "name"), sexpr.child(pin, "number")
            if at and nm and num:
                pins.append((num[1], nm[1], pin[1], at[1], at[2], at[3] if len(at) > 3 else "0"))
        pins.sort(key=lambda p: (len(p[0]), p[0]))
        print("   " + "  ".join(f"{p[0]}:{p[1]}[{p[2][:3]}]@{p[3]},{p[4]},{p[5]}" for p in pins))


for arg in sys.argv[1:]:
    show(arg)
