#!/usr/bin/env python3
"""AirPuck enclosure: three FDM-printable parts generated from the board geometry.

  base   cup with the PM-sensor pocket, air openings, PCB ledge and four screw bosses
  tray   plate that drops over the bosses: clamps the SPS30, carries the battery
  lid    top cover with the display window, the flex button and a snap-in spigot

Stack (z up from the desk, mm):
    0.0  floor underside
    2.0  SPS30 (12.2 tall) lies on the floor, air openings to the back wall
   14.6  tray plate (1.2), battery (up to 6.8) on top
   25.4  PCB underside (components face down), 27.0 PCB top with the e-paper glass on it
   28.6  lid underside, 30.0 top surface

Run:  python mech/enclosure.py        -> mech/out/*.stl, previews, fit report (exit 1 on a clash)
"""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "hw" / "gen"))

import geometry as G  # noqa: E402
from cadlib import (box, cyl, overlap, prism, radial_box, render, ring, union, wedge,  # noqa: E402
                    write_stl, y_prism)

OUT = HERE / "out"

# ---- parameters ------------------------------------------------------------------------
R_OUT = 38.0                # 76 mm puck
WALL = 2.2
R_IN = R_OUT - WALL
FLOOR = 2.0
FIT = 0.15                  # sliding fit between printed parts (per side)

Z_PCB = 25.4                # PCB underside
PCB_T = 1.6
Z_PCB_TOP = Z_PCB + PCB_T
Z_LID = Z_PCB_TOP + 1.6     # lid underside = base rim
LID_T = 1.4
Z_TOP = Z_LID + LID_T

SPS30 = (40.6, 40.6, 12.2)  # x, y, z body
SPS30_CLEAR = 0.3
SPS30_FACE_Y = 30.5         # inlet/outlet face position (towards the back wall)
Z_TRAY = 14.6               # tray underside
TRAY_T = 1.2
BATTERY_H = 6.8             # tallest cell that fits (603450 is 6.0-6.5)

LEDGE_R = 33.6              # PCB rests on this inner radius
LEDGE_H = 2.0
BOSS_R_LOW, BOSS_R_UP = 3.4, 2.75
PILOT_D = 1.7               # M2 self-tapping screw into plastic
SPIGOT_R_IN = 34.3

# gaps in the PCB ledge (degrees, counter-clockwise from +x): antenna, USB, sensor corner
LEDGE_GAPS = ((-17, 17), (74, 106), (183, 238))
VENT_ANGLES = (208, 214, 220, 226, 232)        # into the T/RH chamber
CO2_VENT_ANGLES = (187, 193, 199)              # beside the CO2 sensor, outside the chamber

# T/RH chamber: a baffle that keeps the warm air of the case away from the sensor arm's free end.
# It runs from the outer wall along y = CHAMBER_Y, turns down along x = arm_wall_x and ends on the
# screw boss at (-21, -24). The chamber has its own side and floor vents, so room air flows through it.
CHAMBER_Y = -13.8
CHAMBER_T = 1.2
CHAMBER_GAP = 0.2                              # clearance under the parts on the board's underside
FLOOR_VENTS_Y = (-15.6, -17.8, -20.0, -22.2)   # slots in the chamber floor, 1.4 mm wide
FLOOR_VENT_X = (-31.5, -25.2)
SNAP_ANGLES = (45, 165, 300)
KEY_ANGLE = 270

# heights of the parts that hang below the PCB: (x0, y0, x1, y1, height, name)
TALL_PARTS = (
    (17.4, -6.6, 34.0, 6.6, 2.4, "ESP32-C6 module"),
    (-28.55, -13.25, -18.45, -3.15, 6.5, "SCD41"),
    (-4.5, 27.7, 4.5, 35.1, 3.3, "USB-C receptacle"),
    (-28.6, 4.0, -20.4, 12.0, 7.0, "battery header J2"),
    (-5.3, -31.4, 5.3, -26.4, 5.2, "PM header J3"),
    (-9.1, -13.1, 9.1, -5.4, 2.1, "FPC socket J4"),
)
LOW_PART_H = 1.7            # everything else on the component side
# parts at the sensor arm's free end, beyond COMPONENT_KEEP_R (the ledge is cut away there)
ARM_TIP_PARTS = (
    (G.ARM_CAP_X - 0.31, G.ARM_SENSOR[1] - 0.8, G.ARM_CAP_X + 0.31, G.ARM_SENSOR[1] + 0.8, 0.6, "C24 on the arm tip"),
    (G.ARM_SENSOR[0] - 0.75, G.ARM_SENSOR[1] - 0.75, G.ARM_SENSOR[0] + 0.75, G.ARM_SENSOR[1] + 0.75, 0.55, "SHT45 on the arm tip"),
)
TOP_PARTS = (               # display side: (x0, y0, x1, y1, height, name)
    (-3.3, -31.6, 3.3, -26.4, 1.5, "USER button"),
    (-29.1, -1.3, -23.9, 5.3, 1.5, "RESET button"),
    (-29.1, 6.7, -23.9, 13.3, 1.5, "BOOT button"),
)
SCREW_HEAD = (2.0, 1.6)     # radius, height of an M2 pan head
TRAY_POSTS = ((27.0, -13.5), (-26.5, 16.5))   # spots on the board underside that carry no parts


def pcb_solid() -> "Manifold":
    board = cyl(G.R_PCB, Z_PCB, Z_PCB_TOP) - box(-40, G.USB_FLAT_Y, 0, 40, 40, 40)
    board -= box(G.ANT_NOTCH_X, -G.ANT_NOTCH_HALF, 0, 40, G.ANT_NOTCH_HALF, 40)
    return board


def keepouts() -> dict[str, "Manifold"]:
    """Solids the printed parts must not touch."""
    sx, sy, sz = SPS30
    solids = {
        "PCB": pcb_solid(),
        "SPS30": box(-sx / 2, SPS30_FACE_Y - sy, FLOOR, sx / 2, SPS30_FACE_Y, FLOOR + sz),
        "battery": box(G.BATTERY_RECT[0] + 0.25, G.BATTERY_RECT[1] + 0.25, Z_TRAY + TRAY_T,
                       G.BATTERY_RECT[2] - 0.25, G.BATTERY_RECT[3] - 0.25, Z_TRAY + TRAY_T + BATTERY_H),
    }
    low = cyl(G.COMPONENT_KEEP_R, Z_PCB - LOW_PART_H, Z_PCB)
    for spot in G.MOUNT_HOLES:                       # bosses and tray posts touch the bare board here
        low -= cyl(BOSS_R_UP + 0.3, 0, Z_PCB + 1, at=spot)
    for spot in TRAY_POSTS:
        low -= cyl(1.8, 0, Z_PCB + 1, at=spot)
    solids["low parts"] = low
    for x0, y0, x1, y1, height, name in TALL_PARTS + ARM_TIP_PARTS:
        solids[name] = box(x0, y0, Z_PCB - height, x1, y1, Z_PCB)
    # the arm itself must stay free: nothing may touch it above or below, or it would carry heat
    _xmax, ymin, ymax = G.arm_zone()
    solids["sensor arm clearance"] = (box(-40, ymin, Z_PCB - 0.3, G.ARM_WALL_X - 1.0, ymax, Z_PCB_TOP + 0.3)
                                      ^ cyl(G.R_PCB + 0.4, 0, 40)) - pcb_solid()
    gx0, gy0, gx1, gy1 = G.epd_glass_rect()
    solids["display glass"] = box(gx0, gy0, Z_PCB_TOP, gx1, gy1, Z_PCB_TOP + 1.3)
    for x0, y0, x1, y1, height, name in TOP_PARTS:
        solids[name] = box(x0, y0, Z_PCB_TOP, x1, y1, Z_PCB_TOP + height)
    solids["screw heads"] = union([cyl(SCREW_HEAD[0], Z_PCB_TOP, Z_PCB_TOP + SCREW_HEAD[1], at=hole)
                                   for hole in G.MOUNT_HOLES])
    return solids


# ---- base ---------------------------------------------------------------------------------
def make_base() -> "Manifold":
    sx, sy, sz = SPS30
    base = cyl(R_OUT, 0, Z_LID) - cyl(R_IN, FLOOR, Z_LID + 1)

    # PCB ledge: a ring under the board edge with a 45 degree underside so it prints unsupported
    drop = R_IN - LEDGE_R
    ledge = cyl(R_IN, Z_PCB - LEDGE_H - drop, Z_PCB)
    ledge -= cyl(R_IN, Z_PCB - LEDGE_H - drop - 0.01, Z_PCB - LEDGE_H, top_radius=LEDGE_R)
    ledge -= cyl(LEDGE_R, Z_PCB - LEDGE_H - 0.01, Z_PCB + 1)
    for a0, a1 in LEDGE_GAPS:
        ledge -= wedge(a0, a1, R_OUT, Z_PCB - LEDGE_H - drop - 1, Z_PCB + 1)
    base += ledge

    # screw bosses, tied to the wall by a web; the wide lower part is the tray's seat
    for hx, hy in G.MOUNT_HOLES:
        angle = math.degrees(math.atan2(hy, hx))
        radius = math.hypot(hx, hy)
        boss = cyl(BOSS_R_LOW, FLOOR, Z_TRAY, at=(hx, hy)) + cyl(BOSS_R_UP, Z_TRAY, Z_PCB, at=(hx, hy))
        boss += radial_box(angle, radius, R_IN + 0.5, 2.4, FLOOR, Z_PCB)
        base += boss
    for hx, hy in G.MOUNT_HOLES:
        base -= cyl(PILOT_D / 2, Z_PCB - 9.0, Z_PCB + 1, at=(hx, hy), segments=32)

    # PM sensor pocket (cuts a flat seat into the back wall) and its locating ribs
    half = sx / 2 + SPS30_CLEAR
    base -= box(-half, SPS30_FACE_Y - sy - SPS30_CLEAR, FLOOR, half, SPS30_FACE_Y + 0.2, FLOOR + sz + 0.3)
    front = SPS30_FACE_Y - sy - SPS30_CLEAR
    base += box(-16.0, front - 2.0, FLOOR, -2.0, front, FLOOR + 5.0)          # front stop (clear of the plug)
    for side in (-1, 1):
        base += box(min(side * half, side * (half + 2.0)), -8.0, FLOOR,
                    max(side * half, side * (half + 2.0)), 2.0, FLOOR + 6.0)

    # outside recess that brings the air openings close to the sensor face, 45 degree roof
    seat = SPS30_FACE_Y + 0.2 + WALL
    base -= y_prism([(seat, 1.2), (R_OUT + 2, 1.2), (R_OUT + 2, 15.0 + (R_OUT + 2 - seat)), (seat, 15.0)],
                    -19.5, 19.5)
    # inlet (small, towards -x) and outlet (fan exhaust, towards +x) with the wall between them
    base -= box(-19.0, SPS30_FACE_Y - 1, 8.2, -10.5, seat + 1, 13.6)
    base -= box(-1.0, SPS30_FACE_Y - 1, 5.8, 16.0, seat + 1, 12.7)

    # USB-C window (sized for the plug overmold) and the charge-LED light hole beside it
    usb_z = Z_PCB - 1.63
    base -= box(-6.6, 33.0, usb_z - 3.8, 6.6, R_OUT + 1, usb_z + 3.8)
    base -= cyl(0.9, 30.0, R_OUT + 1, segments=24).rotate([-90, 0, 0]).translate([10.0, 0, Z_PCB - 0.6])

    # T/RH chamber with its own vents, and the CO2 sensor's vents beside it
    base += make_chamber()
    for angle in VENT_ANGLES + CO2_VENT_ANGLES:
        base -= radial_box(angle, R_IN - 1, R_OUT + 1, 1.6, 17.5, 24.4)
    floor_area = cyl(R_IN - 1.0, -1, FLOOR + 1)
    for y in FLOOR_VENTS_Y:
        base -= box(FLOOR_VENT_X[0], y - 0.7, -1, FLOOR_VENT_X[1], y + 0.7, FLOOR + 1) ^ floor_area

    # snap groove for the lid, anti-rotation key, recesses for stick-on feet
    base -= ring(R_IN + 0.4, R_IN - 0.01, Z_PCB_TOP + 0.55, Z_PCB_TOP + 1.15)
    base += radial_box(KEY_ANGLE, R_IN - 1.1, R_IN + 0.5, 3.0, Z_PCB_TOP + 0.1, Z_LID)
    for angle in (30, 150, 270):
        base -= cyl(4.3, -0.01, 0.6, at=(28.0 * math.cos(math.radians(angle)), 28.0 * math.sin(math.radians(angle))))
    return base


def make_chamber() -> "Manifold":
    """Baffle walls of the T/RH chamber, from the floor to just under the board's lowest parts."""
    top = Z_PCB - LOW_PART_H - CHAMBER_GAP
    wx = G.ARM_WALL_X
    along_y = box(-R_IN - 0.5, CHAMBER_Y - CHAMBER_T, FLOOR, wx + CHAMBER_T / 2, CHAMBER_Y, top)
    hx, hy = next(h for h in G.MOUNT_HOLES if h[0] < 0 and h[1] < 0)
    along_x = box(wx - CHAMBER_T / 2, hy, FLOOR, wx + CHAMBER_T / 2, CHAMBER_Y, top)
    return (along_y + along_x) ^ cyl(R_IN + 0.5, 0, Z_LID)


# ---- tray -----------------------------------------------------------------------------------
def make_tray() -> "Manifold":
    tray = cyl(R_IN - 0.6, Z_TRAY, Z_TRAY + TRAY_T)
    tray -= box(-9.0, -40, 0, 9.0, -25.5, 40)                 # cable way up to the PM header
    tray -= box(-40, -1.0, 0, -21.6, 14.0, 40)                # battery lead down to its header
    tray -= box(-40, -40, 0, G.ARM_WALL_X + CHAMBER_T / 2 + FIT, CHAMBER_Y + FIT, 40)   # T/RH chamber
    bx0, by0, bx1, by1 = G.BATTERY_RECT
    top = Z_TRAY + TRAY_T
    for cx, cy in ((bx0, by0), (bx1, by0), (bx0, by1), (bx1, by1)):   # corner fences for the cell
        sx_, sy_ = (1 if cx > 0 else -1), (1 if cy > 0 else -1)
        tray += box(min(cx, cx + sx_ * 1.2), min(cy, cy - sy_ * 6), top, max(cx, cx + sx_ * 1.2),
                    max(cy, cy - sy_ * 6), top + 3.0)
        tray += box(min(cx, cx - sx_ * 6), min(cy, cy + sy_ * 1.2), top, max(cx, cx - sx_ * 6),
                    max(cy, cy + sy_ * 1.2), top + 3.0)
    for hx, hy in G.MOUNT_HOLES:                              # clearance round the bosses and their webs
        angle = math.degrees(math.atan2(hy, hx))
        tray -= cyl(BOSS_R_UP + 0.3, Z_TRAY - 1, Z_TRAY + 12, at=(hx, hy))
        tray -= radial_box(angle, math.hypot(hx, hy), R_OUT, 3.2, Z_TRAY - 1, Z_TRAY + 12)
    for px, py in TRAY_POSTS:                                 # posts that stop the tray lifting
        tray += cyl(1.5, top, Z_PCB - 0.25, at=(px, py), segments=32)
    return tray


# ---- lid ---------------------------------------------------------------------------------------
def make_lid() -> "Manifold":
    lid = cyl(R_OUT, Z_LID, Z_TOP - 0.8) + cyl(R_OUT, Z_TOP - 0.8, Z_TOP, top_radius=R_OUT - 0.8)
    spigot = ring(R_IN - FIT, SPIGOT_R_IN, Z_PCB_TOP + 0.05, Z_LID)
    spigot -= radial_box(KEY_ANGLE, R_IN - 2.0, R_OUT, 3.6, 0, Z_LID - 0.01)
    spigot -= box(-9.0, G.USB_FLAT_Y - 0.5, 0, 9.0, R_OUT, Z_LID - 0.01)      # nothing to rest on at the USB flat
    # where the arm's edges meet the board circle (left half, below the x axis): 180 + asin(-y / R)
    lid_arm = [180 + math.degrees(math.asin(-y / G.R_PCB)) for y in G.arm_zone()[1:]]
    spigot -= wedge(min(lid_arm) - 3, max(lid_arm) + 3, R_OUT + 1, 0, Z_LID - 0.01)   # keep off the arm
    for angle in SNAP_ANGLES:                                                # bumps that click into the groove
        bump = ring(R_IN + 0.2, R_IN - FIT - 0.01, Z_PCB_TOP + 0.65, Z_PCB_TOP + 1.05)
        spigot += bump ^ wedge(angle - 6, angle + 6, R_OUT, 0, Z_TOP)
    lid += spigot

    # display window with a 45 degree bezel, opened up towards the viewer
    cx, cy = G.EPD_ACTIVE_C
    half = G.EPD_ACTIVE / 2 + 0.8
    window = box(cx - half, cy - half, Z_LID - 1, cx + half, cy + half, Z_TOP + 1)
    grow = LID_T
    bezel = prism([(cx - half - grow, cy - half - grow), (cx + half + grow, cy - half - grow),
                   (cx + half + grow, cy + half + grow), (cx - half - grow, cy + half + grow)],
                  Z_TOP - 0.01, Z_TOP + 0.01)
    throat = box(cx - half, cy - half, Z_LID - 0.01, cx + half, cy + half, Z_LID + 0.01)
    lid -= window + type(bezel).batch_hull([bezel, throat])

    # flex button over the USER switch: U-shaped slit, thinned hinge, small nub
    bx, by = 0.0, -29.0
    tab_w, tab_y0, tab_y1 = 5.0, -33.4, -24.2            # free end near the rim, hinge towards the display
    slit = 0.8
    lid -= box(bx - tab_w - slit, tab_y0 - slit, Z_LID - 1, bx - tab_w, tab_y1, Z_TOP + 1)
    lid -= box(bx + tab_w, tab_y0 - slit, Z_LID - 1, bx + tab_w + slit, tab_y1, Z_TOP + 1)
    lid -= box(bx - tab_w - slit, tab_y0 - slit, Z_LID - 1, bx + tab_w + slit, tab_y0, Z_TOP + 1)
    lid -= box(bx - tab_w, tab_y0, Z_LID - 1, bx + tab_w, tab_y1, Z_LID + 0.3)           # thinner tab
    lid -= box(bx - tab_w, tab_y1 - 1.2, Z_LID - 1, bx + tab_w, tab_y1, Z_LID + 0.7)     # hinge groove
    lid += cyl(1.5, Z_PCB_TOP + 1.5 + 0.15, Z_LID + 0.31, at=(bx, by), segments=32)      # nub over the switch

    # head room over the screws and the two service buttons
    for hole in G.MOUNT_HOLES:
        lid -= cyl(SCREW_HEAD[0] + 0.6, Z_LID - 1, Z_LID + 0.3, at=hole, segments=32)
    for x0, y0, x1, y1, _h, name in TOP_PARTS:
        if name != "USER button":
            lid -= box(x0 - 0.6, y0 - 0.6, Z_LID - 1, x1 + 0.6, y1 + 0.6, Z_LID + 0.5)
    return lid


# ---- checks, export -----------------------------------------------------------------------------
def fit_report(parts: dict[str, "Manifold"], keep: dict[str, "Manifold"]) -> int:
    clashes = 0
    pairs = [(pn, kn) for pn in parts for kn in keep]
    pairs += [("base", "tray"), ("base", "lid"), ("tray", "lid")]
    for a, b in pairs:
        solid_b = parts[b] if b in parts else keep[b]
        shared = overlap(parts[a], solid_b)
        if shared > 0.1:                         # below 0.1 mm3 is mesh round-off on touching faces
            clashes += 1
            print(f"  CLASH {a:5} x {b:18} {shared:7.2f} mm3")
    # the battery bay must also clear everything hanging from the board
    for name in ("low parts", *[t[5] for t in TALL_PARTS]):
        shared = overlap(keep["battery"], keep[name])
        if shared > 0.02:
            clashes += 1
            print(f"  CLASH battery x {name:18} {shared:7.2f} mm3")
    return clashes


def main() -> int:
    parts = {"base": make_base(), "tray": make_tray(), "lid": make_lid()}
    keep = keepouts()
    OUT.mkdir(exist_ok=True)
    for name, solid in parts.items():
        write_stl(solid, OUT / f"airpuck_{name}.stl")
        x0, y0, z0, x1, y1, z1 = solid.bounding_box()
        print(f"{name:5} {x1 - x0:5.1f} x {y1 - y0:5.1f} x {z1 - z0:5.1f} mm, {solid.volume() / 1000:5.1f} cm3, "
              f"{solid.num_tri()} triangles, genus {solid.genus()}")
    clashes = fit_report(parts, keep)
    print(f"fit check: {clashes} clashes")

    plastic, dark, green = (214, 214, 208), (70, 72, 78), (46, 120, 70)
    scene = [(parts["base"], plastic), (parts["tray"], (150, 165, 190)), (keep["PCB"], green),
             (keep["SPS30"], (90, 150, 110)), (keep["battery"], (120, 130, 200)),
             (keep["display glass"], (235, 235, 230)), (parts["lid"], (232, 232, 226))]
    scene += [(keep[t[5]], dark) for t in TALL_PARTS] + [(keep[t[5]], dark) for t in TOP_PARTS]
    render(scene, OUT / "preview_assembled.png", azimuth=-62, elevation=32)
    render(scene, OUT / "preview_back.png", azimuth=118, elevation=18)
    render(scene, OUT / "preview_section.png", azimuth=-25, elevation=22, cut=((1.0, 0.0, 0.0), 0.0))
    render(scene[:-1 - len(TALL_PARTS) - len(TOP_PARTS)] + scene[-len(TALL_PARTS) - len(TOP_PARTS):],
           OUT / "preview_open.png", azimuth=-62, elevation=48)
    render([(parts["base"], plastic)], OUT / "preview_base.png", azimuth=-62, elevation=50)
    render([(parts["lid"].rotate([180, 0, 0]), plastic)], OUT / "preview_lid_underside.png", azimuth=-62, elevation=40)
    render([(parts["tray"], plastic)], OUT / "preview_tray.png", azimuth=-62, elevation=45)
    return 1 if clashes else 0


if __name__ == "__main__":
    sys.exit(main())
