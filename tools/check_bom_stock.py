#!/usr/bin/env python3
"""Check every line of the JLCPCB BOM against JLCPCB's live parts library.

Usage: check_bom_stock.py [BOARDS]     (default 5 boards)
Prints stock, part class and price per line, and the parts cost per board.
"""
from __future__ import annotations

import csv
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import jlc  # noqa: E402

BOM = Path(__file__).resolve().parent.parent / "mfg" / "airpuck-revB-bom.csv"


def main() -> int:
    boards = int(sys.argv[1]) if len(sys.argv) > 1 else 5
    total, extended, problems = 0.0, 0, []
    with BOM.open() as handle:
        rows = list(csv.DictReader(handle))
    print(f"{'LCSC':<10} {'class':<9} {'stock':>8} {'unit $':>8} {'qty':>3}  part")
    for row in rows:
        code, qty = row["LCSC Part #"], int(row["Qty"])
        hits = [h for h in jlc.search(code) if h.get("componentCode") == code]
        if not hits:
            problems.append(f"{code} ({row['Comment']}): not found")
            continue
        hit = hits[0]
        prices = hit.get("componentPrices") or []
        price = prices[0]["productPrice"] if prices else 0.0
        stock = hit.get("stockCount") or 0
        kind = jlc.kind(hit)
        extended += kind == "extended"
        total += price * qty
        if stock < qty * boards:
            problems.append(f"{code} ({row['Comment']}): stock {stock} < {qty * boards} needed")
        print(f"{code:<10} {kind:<9} {stock:>8} {price:>8.4f} {qty:>3}  {hit.get('componentModelEn', '')[:40]}")
    print(f"\n{len(rows)} BOM lines, {extended} extended parts; parts cost about ${total:.2f} per board")
    for problem in problems:
        print("PROBLEM:", problem)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
