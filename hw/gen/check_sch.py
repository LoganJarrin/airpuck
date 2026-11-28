#!/usr/bin/env python3
"""Run ERC on the schematic and export PDF + netlist. Exit code 1 if ERC reports errors."""
from __future__ import annotations

import json
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from kiserver import HW, run_cli  # noqa: E402

SCH = HW / "airpuck.kicad_sch"
OUT = HW / "out"


def main() -> int:
    OUT.mkdir(exist_ok=True)
    report = OUT / "erc.json"
    run_cli("sch", "erc", "--format", "json", "--severity-all", "-o", str(report), str(SCH), check=False)
    data = json.loads(report.read_text())
    violations = [v for sheet in data.get("sheets", []) for v in sheet.get("violations", [])]
    counts = Counter((v["severity"], v["type"]) for v in violations)
    for (severity, kind), n in sorted(counts.items()):
        print(f"{severity:8} {kind:32} x{n}")
    verbose = "-v" in sys.argv
    for v in violations:
        if v["severity"] == "error" or verbose:
            items = "; ".join(f"{i['description']} @({i['pos']['x']:.1f},{i['pos']['y']:.1f})" for i in v["items"])
            print(f"  {v['severity']}: {v['description']} :: {items}"[:260])
    res = run_cli("sch", "export", "pdf", "-o", str(OUT / "airpuck-schematic.pdf"), str(SCH), check=False)
    if res.returncode:
        print("pdf export failed:", res.stderr[-300:])
    res = run_cli("sch", "export", "netlist", "--format", "kicadsexpr", "-o", str(OUT / "airpuck.net"), str(SCH),
                  check=False)
    if res.returncode:
        print("netlist export failed:", res.stderr[-300:])
    errors = sum(n for (severity, _), n in counts.items() if severity == "error")
    print(f"ERC: {errors} errors, {len(violations) - errors} warnings")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
