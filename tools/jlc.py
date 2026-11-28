#!/usr/bin/env python3
"""Query the JLCPCB assembly parts library.

Usage: jlc.py KEYWORD [KEYWORD ...]      (keyword may be an LCSC code like C2838502)
Prints one compact row per hit: code, type (basic/preferred/extended), stock, unit price, MPN, package, description.
"""
import json
import sys
import urllib.request

URL = "https://jlcpcb.com/api/overseas-pcb-order/v1/shoppingCart/smtGood/selectSmtComponentList/v2"


def search(keyword: str, page_size: int = 8) -> list[dict]:
    body = json.dumps({"keyword": keyword, "currentPage": 1, "pageSize": page_size}).encode()
    req = urllib.request.Request(
        URL, data=body, headers={"content-type": "application/json", "user-agent": "Mozilla/5.0"}
    )
    with urllib.request.urlopen(req, timeout=30) as resp:
        payload = json.load(resp)
    page = (payload.get("data") or {}).get("componentPageInfo") or {}
    return page.get("list") or []


def kind(item: dict) -> str:
    if item.get("componentLibraryType") == "base":
        return "basic"
    return "preferred" if item.get("preferredComponentFlag") else "extended"


def row(item: dict) -> str:
    prices = item.get("componentPrices") or []
    price = prices[0]["productPrice"] if prices else float("nan")
    return (
        f"{item.get('componentCode', ''):<10} {kind(item):<9} stock={item.get('stockCount', 0):<8} "
        f"${price:<8.4f} {item.get('componentModelEn', '')[:34]:<34} "
        f"{(item.get('componentSpecificationEn') or '')[:22]:<22} {(item.get('describe') or '')[:70]}"
    )


def main(argv: list[str]) -> int:
    if not argv:
        print(__doc__)
        return 2
    for keyword in argv:
        print(f"## {keyword}")
        try:
            hits = search(keyword)
        except Exception as exc:  # network errors are reported per keyword, not fatal
            print(f"   lookup failed: {exc}")
            continue
        if not hits:
            print("   no hits")
        for item in sorted(hits, key=lambda i: -(i.get("stockCount") or 0)):
            print("  ", row(item))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
