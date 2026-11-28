#!/usr/bin/env python3
"""Print text from a PDF: pdftext.py FILE [FIRST-LAST] [--grep REGEX] (pages are 1-based)."""
import re
import sys

from pypdf import PdfReader


def main(argv: list[str]) -> int:
    if not argv:
        print(__doc__)
        return 2
    path, rest = argv[0], argv[1:]
    pattern = None
    if "--grep" in rest:
        idx = rest.index("--grep")
        pattern = re.compile(rest[idx + 1], re.I)
        rest = rest[:idx] + rest[idx + 2:]
    reader = PdfReader(path)
    first, last = 1, len(reader.pages)
    if rest:
        lo, _, hi = rest[0].partition("-")
        first, last = int(lo), int(hi or lo)
    for number in range(first, min(last, len(reader.pages)) + 1):
        text = reader.pages[number - 1].extract_text() or ""
        if pattern is None:
            print(f"\n=== page {number} ===\n{text}")
            continue
        for line in text.splitlines():
            if pattern.search(line):
                print(f"p{number}: {line.strip()[:200]}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
