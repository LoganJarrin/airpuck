#!/usr/bin/env python3
"""Render PDF pages to PNG: pdfpage.py FILE OUT_DIR PAGE[,PAGE...] [SCALE] [PASSWORD]."""
import sys
from pathlib import Path

import pypdfium2 as pdfium


def main(argv: list[str]) -> int:
    if len(argv) < 3:
        print(__doc__)
        return 2
    path, out_dir, pages = argv[0], Path(argv[1]), [int(p) for p in argv[2].split(",")]
    scale = float(argv[3]) if len(argv) > 3 else 2.0
    out_dir.mkdir(parents=True, exist_ok=True)
    doc = pdfium.PdfDocument(path, password=argv[4] if len(argv) > 4 else None)
    for number in pages:
        image = doc[number - 1].render(scale=scale).to_pil()
        target = out_dir / f"{Path(path).stem}_p{number}.png"
        image.save(target)
        print(target, image.size)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
