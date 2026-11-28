# Ordering the assembled board from JLCPCB

Upload on https://cart.jlcpcb.com/quote :

1. **Gerber file:** `airpuck-revB-gerbers.zip`
2. PCB options:

   | Option | Value |
   | --- | --- |
   | Layers | 4 |
   | Dimensions | 70 × 70 mm (detected) |
   | PCB thickness | 1.6 mm |
   | Impedance control | No (stack-up JLC04161H-7628 is fine) |
   | Surface finish | **ENIG** (flat pads for the LGA module, QFN and the 0.5 mm FPC socket) |
   | Outer / inner copper | 1 oz / 0.5 oz |
   | Via covering | Tented |
   | Min via hole | 0.3 mm (no surcharge) |
   | Remove order number | **Specify a location** (the board has a `JLCJLCJLCJLC` marker under the display) |
   | Board outline | one internal milled slot (2.5 mm, for the display tail) and two 1.2 mm slots cut in from the edge that form the sensor arm — no special option needed |

3. Turn on **PCB Assembly**:

   | Option | Value |
   | --- | --- |
   | PCBA type | **Standard** (parts on both sides: three push buttons are on the display side) |
   | Assembly side | Both |
   | Tooling holes | Added by JLCPCB |
   | Confirm parts placement | **Yes** |

   Do not request board washing or any cleaning step after assembly: the CO2 sensor's datasheet
   forbids it (no-clean flux, which JLCPCB uses by default, needs none).
4. **BOM:** `airpuck-revB-bom.csv`  **CPL:** `airpuck-revB-cpl.csv`
   In these files "Top" is the component side (KiCad front copper); "Bottom" is the display side.
5. In the parts list, every line should match by its LCSC number. If a part is out of stock, the
   alternates below are drop-in.
6. **Check the placement preview before paying.** See the next section.

## Before you order

Three things make an order as safe as it can be.

**1. Assemble at least two boards.** JLCPCB always makes several bare boards. Set the assembly
quantity to two or more, so one assembly fault or one accident during bring-up does not end the
project. Parts cost about $40 per extra board.

**2. Check part orientation in JLCPCB's preview.** This is the one error that would spoil every
board: JLCPCB turns each part from the way it lies in its
tape. The corrections in `hw/gen/make_fab.py` agree with the public rotation tables where those
have an entry (the barometer's LGA-8, TSOT-23, VQFN-16, USB-C socket). The two tables disagree
with each other on SOT-23, and the other packages have no public entry. Check U8 and U9 first:
they share the sensor bus, so either one turned wrong would silence every sensor.

- Open `docs/board-viewer.html`, keep the **Components** side, and tick **Pin 1 and cathode marks**.
  A ring appears on pin 1 of every chip and connector and on the cathode of every diode.
- In JLCPCB's preview, the top side is drawn the same way round: USB socket at the top, antenna
  cut-out on the left. JLCPCB marks pin 1 of each part with a dot.
- For each part below, the dot must be at the ring. If one is not, select the part in the preview
  and rotate it until it is.

| Ref | Part | Mark | Where the mark is on the part |
| --- | --- | --- | --- |
| D1 | red charge light, top left of the USB socket | cathode | right |
| D2 | display supply diode | cathode | left |
| D3 | display supply diode | cathode | left |
| D4 | display supply diode | cathode | upper |
| J2 | battery header, 2 pins, right | pin 1 | lower right |
| J3 | PM sensor header, 5 pins, bottom centre | pin 1 | lower left |
| J4 | display socket, 24 contacts, centre; its opening faces the slot below it | pin 1 | upper left |
| Q1 | battery protection transistor, 3 pins, upper right | pin 1 | upper left |
| Q2 | display supply transistor, 3 pins, centre-left | pin 1 | upper left |
| U1 | USB protection chip, 6 pins, just below the USB socket | pin 1 | upper right |
| U2 | charger, 3 mm square, below-left of the USB socket | pin 1 | lower right |
| U3 | 3.3 V regulator, 5 pins, lower left | pin 1 | lower right |
| U4 | radio module, the large metal can on the left | pin 1 | lower left |
| U5 | 5 V boost, the smallest 6-pin chip, lower left | pin 1 | upper left |
| U6 | CO2 sensor, the 10 mm square can on the right | pin 1 | upper left |
| U7 | humidity sensor, 1.5 mm square at the end of the slotted arm, lower right | pin 1 | upper left |
| U8 | barometer, 2 × 2.5 mm, above the CO2 sensor; check first | pin 1 | upper left |
| U9 | reference thermometer, 2 mm square at the root of the arm; check first | pin 1 | upper right |

Also confirm that the USB socket's opening faces the flat edge at the top, and that the three
buttons (bottom side) sit inside their printed outlines.

**3. Keep "Confirm parts placement" set to Yes.** JLCPCB's engineers then send a placement
drawing for approval before anything is soldered. Compare it with the viewer once more and
approve only if every dot is at its ring.

## Alternates

| Ref | Part | Alternate |
| --- | --- | --- |
| U4 | ESP32-C6-MINI-1-N4 (C5736265) | ESP32-C6-MINI-1-H4 (C6553337) |
| U1 | USBLC6-2SC6 (C7519) | any USBLC6-2SC6 second source, e.g. C2687116 |
| J3 | B5B-ZR-SM4-TF (C265440) | — (keep JST: the footprint is JST's land pattern) |
| J4 | FH12A-24S-0.5SH(55) (C506794), **top contact** | none stocked; do not substitute the bottom-contact FH12-24S |
| L2 | SWPA3015S470MT 47 µH (C83435) | ANR3015T470M (C7427088) |
| D2–D4 | MBR0530T1G (C82046) | MBR0530 (C77336) |

Files in this folder are generated by `hw/gen/make_fab.py`; regenerate them rather than editing.
