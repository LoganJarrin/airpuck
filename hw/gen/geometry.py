"""Board geometry shared by the PCB generator and the enclosure model.

Two frames are used:

* product frame (x, y): looking down at the finished puck, display up.
  +x is the user's right, +y points away from the user (towards the USB port).
* KiCad frame: the component side is KiCad's front copper (F.Cu) and faces
  *down* in the product, so the KiCad front view is the product seen from
  underneath: KiCad x = CX - x, KiCad y = CY - y.

All numbers are millimetres.
"""
from __future__ import annotations

import json
import math
from pathlib import Path

CX, CY = 100.0, 100.0          # board centre on the KiCad sheet

# ---- outline ---------------------------------------------------------------
R_PCB = 35.0                   # board radius (70 mm disc)
USB_FLAT_Y = 34.0              # flat edge behind the USB-C receptacle
ANT_NOTCH_X = 28.75            # board is cut away under the module antenna (x > this)
ANT_NOTCH_HALF = 8.0           # half-width of the antenna notch along y
ANT_NOTCH_R = 1.0              # inside-corner radius (router bit)

# ---- display ---------------------------------------------------------------
EPD_W, EPD_H = 31.80, 37.32    # panel glass outline (x, y)
EPD_ACTIVE = 27.0              # square active area
EPD_ACTIVE_C = (0.0, 2.5)      # centre of the active area
EPD_BORDER_FAR = 2.40          # glass margin beyond the active area, side away from the tail
EPD_TAIL_LEN = 14.3            # FPC tail length beyond the glass edge
EPD_TAIL_W = 13.9

# FPC slot: the tail drops through here and folds back under the board
SLOT_W, SLOT_H = 16.0, 2.5
SLOT_C = (0.0, -20.35)

# Thermal-isolation arm for the T/RH sensor. Two parallel slots cut in from the board edge leave a
# 3.6 mm wide finger of bare FR4 that is joined to the board only at its inner end; the sensor sits
# at the free end, next to the enclosure vents. A reference thermometer (U9) sits at the root, so
# the heat that still flows along the arm can be measured and removed in firmware.
ARM_SLOT_Y = (-15.6, -20.4)    # centre lines of the upper and the lower slot (product frame)
ARM_SLOT_X_END = -11.5         # centre of the rounded inner end of both slots
ARM_SLOT_W = 1.2
ARM_SENSOR = (-27.15, -18.0)    # T/RH sensor position near the free end
ARM_CAP_X = -28.85             # its decoupling capacitor, standing on the tip side (0.33 mm from the edge)
ARM_LANES_END_X = -13.5        # the pre-routed lanes stop here; the router joins them to the root
ARM_WALL_X = -20.0             # the enclosure's chamber wall crosses the arm here (no parts there)

# ---- mounting ----------------------------------------------------------------
MOUNT_HOLES = ((-21.0, -24.0), (21.0, -24.0), (-24.0, 21.0), (24.0, 21.0))
MOUNT_DRILL = 2.2

# ---- things under the board (for clearance checks and the enclosure) ---------
BATTERY_RECT = (-17.5, -24.5, 17.5, 26.0)     # x0, y0, x1, y1 footprint of the cell bay
BATTERY_CLEAR_H = 2.7          # tallest part allowed above the battery
SPS30_RECT = (-20.5, -10.3, 20.5, 30.5)       # PM sensor on the enclosure floor
COMPONENT_KEEP_R = 33.3        # component-side parts stay inside this radius (enclosure ledge)
DISPLAY_KEEP_R = 34.0          # display-side parts stay inside this radius (lid spigot)


def to_kicad(x: float, y: float) -> tuple[float, float]:
    return (round(CX - x, 4), round(CY - y, 4))


def to_product(kx: float, ky: float) -> tuple[float, float]:
    return (round(CX - kx, 4), round(CY - ky, 4))


def arm_edges() -> tuple[float, float]:
    """y of the arm's lower and upper edge (the inner edges of the two slots)."""
    return (ARM_SLOT_Y[1] + ARM_SLOT_W / 2, ARM_SLOT_Y[0] - ARM_SLOT_W / 2)


def arm_zone() -> tuple[float, float, float]:
    """(x_max, y_min, y_max) of the strip that holds the arm and both slots, out to the board edge."""
    return (ARM_SLOT_X_END + ARM_SLOT_W / 2, ARM_SLOT_Y[1] - ARM_SLOT_W / 2, ARM_SLOT_Y[0] + ARM_SLOT_W / 2)


def in_arm_zone(x: float, y: float, margin: float = 0.0) -> bool:
    x_max, y_min, y_max = arm_zone()
    return x < x_max + margin and y_min - margin < y < y_max + margin


def epd_glass_rect() -> tuple[float, float, float, float]:
    """Panel glass outline (x0, y0, x1, y1) in the product frame; the tail leaves at y0."""
    cx, cy = EPD_ACTIVE_C
    y1 = cy + EPD_ACTIVE / 2 + EPD_BORDER_FAR
    return (cx - EPD_W / 2, y1 - EPD_H, cx + EPD_W / 2, y1)


def outline_points() -> dict:
    """Key points of the board outline in the product frame."""
    flat_half = math.sqrt(R_PCB**2 - USB_FLAT_Y**2)
    notch_edge_x = math.sqrt(R_PCB**2 - ANT_NOTCH_HALF**2)
    return {"flat_half": flat_half, "notch_edge_x": notch_edge_x}


def export_interface(path: Path, extra: dict) -> None:
    """Write the numbers the enclosure model needs."""
    data = {
        "r_pcb": R_PCB, "usb_flat_y": USB_FLAT_Y,
        "ant_notch_x": ANT_NOTCH_X, "ant_notch_half": ANT_NOTCH_HALF,
        "epd_glass_rect": epd_glass_rect(), "epd_active": EPD_ACTIVE, "epd_active_c": EPD_ACTIVE_C,
        "slot_c": SLOT_C, "slot_w": SLOT_W, "slot_h": SLOT_H,
        "arm_slot_y": ARM_SLOT_Y, "arm_slot_x_end": ARM_SLOT_X_END, "arm_slot_w": ARM_SLOT_W,
        "arm_sensor": ARM_SENSOR, "arm_wall_x": ARM_WALL_X,
        "mount_holes": MOUNT_HOLES, "mount_drill": MOUNT_DRILL,
        "battery_rect": BATTERY_RECT, "sps30_rect": SPS30_RECT,
        **extra,
    }
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, indent=2) + "\n")
