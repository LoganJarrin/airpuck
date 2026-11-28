#!/usr/bin/env python3
"""Run DRC on the board and summarise. Usage: check_board.py [--types a,b] [-v] [--refill] [--parity]"""
from __future__ import annotations

import json
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import geometry as G  # noqa: E402
from kiserver import HW, run_cli  # noqa: E402

PCB = HW / "airpuck.kicad_pcb"
OUT = HW / "out"


def where(item: dict) -> str:
    x, y = G.to_product(item["pos"]["x"], item["pos"]["y"])
    return f"{item['description'][:70]} @({x:.1f},{y:.1f})"


def main() -> int:
    OUT.mkdir(exist_ok=True)
    report = OUT / "drc.json"
    args = ["pcb", "drc", "--format", "json", "--severity-all", "-o", str(report)]
    if "--refill" in sys.argv:
        args += ["--refill-zones", "--save-board"]
    if "--parity" in sys.argv:
        args += ["--schematic-parity"]
    res = run_cli(*args, str(PCB), check=False)
    if not report.exists():
        print(res.stdout[-500:], res.stderr[-500:])
        return 2
    data = json.loads(report.read_text())
    groups = {"violations": data.get("violations", []), "unconnected": data.get("unconnected_items", []),
              "parity": data.get("schematic_parity", [])}
    only = sys.argv[sys.argv.index("--types") + 1].split(",") if "--types" in sys.argv else None
    errors = 0
    for name, items in groups.items():
        counts = Counter((v["severity"], v["type"]) for v in items)
        for (severity, kind), n in sorted(counts.items()):
            print(f"{name:11} {severity:8} {kind:34} x{n}")
            errors += n if severity == "error" else 0
        for v in items:
            if (only and v["type"] in only) or ("-v" in sys.argv and not only):
                print("   ", v["type"], "|", v["description"][:60], "|", "; ".join(where(i) for i in v["items"])[:230])
    print(f"DRC: {errors} errors")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
