# Libraries used by the KiCad project

`tools/fetch_libs.py` copies only the symbols, footprints and 3D models this board uses from the
official KiCad libraries (https://gitlab.com/kicad/libraries). Those files are licensed
CC-BY-SA-4.0 with the KiCad library exception: designs that merely use them are not adapted
material and can be licensed freely. See https://www.kicad.org/libraries/license/ and
`LICENSES/CC-BY-SA-4.0.txt`.

Files made for this project (covered by the hardware licence, CERN-OHL-S-2.0):

- `symbols/airpuck.kicad_symdir/` (written by `hw/gen/make_symbols.py`)
- `footprints/Package_SON.pretty/WSON-6-1EP_2x2mm_P0.65mm_EP1x1.6mm_NoPasteEP.kicad_mod`
  (derived from the KiCad WSON-6 footprint, paste removed from the centre pad)
- the simple envelope 3D models written by `tools/make_models.py`
