"""Component placement, in the product frame (see geometry.py).

Each entry: reference -> (x, y, rotation, side)
  x, y      product-frame millimetres (top view of the puck, +y towards USB)
  rotation  footprint angle in degrees as KiCad shows it on that side
  side      "C" component side (KiCad F.Cu, faces down) or "D" display side (B.Cu)

Two-pad parts (R, C, L, D) only fix their axis here: make_board.py turns each one
end-for-end if that shortens its connections.

Zones of the board:
  back (+y)        USB-C, ESD, power-path charger
  right (+x)       ESP32-C6 module, antenna overhanging the board notch; LDO in front of it
  centre           e-paper socket and its drive supply (low parts, above the battery)
  front            PM-sensor header, 5 V boost
  left-front       CO2 sensor and barometer by the enclosure vents, far from the charger; below
                   them the isolation arm with the T/RH sensor at its free end and the reference
                   thermometer at its root
  left-back        battery header + reverse-polarity FET
"""
from __future__ import annotations

from geometry import ARM_CAP_X as G_ARM_CAP_X
from geometry import ARM_SENSOR as G_ARM_SENSOR

C, D = "C", "D"

PLACEMENT: dict[str, tuple[float, float, float, str]] = {
    # ---- mechanical ----------------------------------------------------------
    "H1": (-21.0, -24.0, 0, C), "H2": (21.0, -24.0, 0, C),
    "H3": (-24.0, 21.0, 0, C), "H4": (24.0, 21.0, 0, C),
    "FID1": (-13.0, 29.5, 0, C), "FID2": (14.5, -28.8, 0, C), "FID3": (-31.5, 1.0, 0, C),

    # ---- MCU (right) -----------------------------------------------------------
    "U4": (23.0, 0.0, 90, C),        # ESP32-C6-MINI-1, antenna towards +x over the notch
    "C8": (25.4, -7.95, 90, C),       # 100 nF at the 3V3 pin
    "C7": (25.6, -10.2, 0, C),       # 10 uF module bulk
    "R12": (22.0, -9.3, 0, C),       # EN pull-up
    "C9": (22.0, -10.5, 0, C),       # EN delay
    "R14": (15.9, 3.2, 0, C),        # IO8 strap pull-up
    "R13": (15.9, 4.35, 0, C),       # BOOT pull-up
    "R10": (14.9, -5.0, 0, C),       # VBAT divider top
    "R11": (14.9, -6.1, 0, C),       # VBAT divider bottom
    "C4": (14.9, -7.2, 0, C),        # VBAT sense filter

    # ---- 3V3 LDO (front-right, next to the module supply pin) ------------------
    "U3": (15.8, -12.2, 180, C),
    "C5": (12.8, -12.2, 90, C),
    "C6": (18.8, -12.2, 90, C),

    # ---- USB-C + ESD (back) ------------------------------------------------------
    "J1": (0.0, 31.4, 180, C),       # mouth towards +y
    "U1": (0.0, 23.3, 270, C),       # D+ pins on the -x side, D- on the +x side, as on J1
    "R1": (-3.6, 24.4, 90, C),       # CC1
    "R2": (3.6, 24.4, 90, C),        # CC2
    "D1": (10.0, 30.6, 0, C),        # charge LED at the back edge
    "R9": (13.1, 29.5, 0, C),

    # ---- charger (back-right) ------------------------------------------------------
    "U2": (8.5, 21.0, 180, C),       # BAT pins towards -x, OUT towards +x
    "C1": (9.5, 17.6, 0, C),         # IN
    "R5": (7.2, 17.6, 90, C),        # ISET
    "R27": (8.0, 15.8, 0, C),        # TMR: safety timer stretched for the lower charge current
    "R6": (5.0, 19.6, 0, C),         # TS
    "C3": (4.6, 21.4, 0, C),         # BAT
    "R3": (7.4, 24.6, 90, C),        # EN1 strap to VBUS
    "C2": (12.6, 21.2, 90, C),       # OUT
    "R4": (12.0, 18.9, 0, C),        # ILIM
    "R7": (10.8, 24.6, 90, C),       # PGOOD pull-up
    "R8": (12.2, 24.6, 90, C),       # CHG pull-up

    # ---- battery (left-back) ----------------------------------------------------------
    "J2": (-24.5, 8.0, 90, C),
    "Q1": (-19.8, 15.2, 0, C),

    # ---- e-paper socket + panel supply (centre) ----------------------------------------
    "J4": (0.0, -8.6, 0, C),         # mouth towards the slot (-y); pads on the +y side
    "C17": (2.2, -3.9, 90, C),       # VCI
    "C18": (3.8, -3.9, 90, C),       # VDD
    "C19": (5.4, -3.9, 90, C),       # VSH1
    "C13": (7.0, -3.9, 90, C),       # PREVGH
    "C20": (8.6, -3.9, 90, C),       # VSL
    "C15": (10.2, -3.9, 90, C),      # PREVGL
    "C21": (11.8, -3.9, 90, C),      # VCOM
    "C16": (-3.8, -3.9, 90, C),      # VSH2
    "C12": (3.2, -0.6, 0, C),        # boost input
    "L2": (3.6, 2.7, 0, C),
    "Q2": (7.4, 3.0, 0, C),
    "R23": (10.3, 3.2, 90, C),       # RESE sense
    "R24": (11.6, 2.9, 90, C),        # gate pull-down
    "D2": (8.0, -0.6, 0, C),         # SW -> PREVGH
    "C14": (6.4, 5.9, 0, C),         # flying capacitor
    "D3": (11.2, 6.4, 0, C),         # CP clamp to GND
    "D4": (13.4, 0.0, 90, C),        # PREVGL -> CP

    # ---- 5 V boost + PM header (front) -----------------------------------------------------
    "J3": (0.0, -28.8, 0, C),
    "U5": (13.5, -19.0, 0, C),
    "L1": (13.2, -22.3, 0, C),
    "C10": (16.4, -20.1, 0, C),
    "C11": (10.3, -18.3, 0, C),
    "R18": (14.9, -16.8, 0, C),
    "R19": (17.1, -17.9, 0, C),
    "R20": (18.9, -19.6, 90, C),
    "R21": (1.9, -23.9, 90, C),      # series, MCU TX -> sensor RX
    "R22": (0.4, -23.9, 90, C),      # series, sensor TX -> MCU RX
    "R15": (-2.6, -23.9, 90, C),     # user-button pull-up

    # ---- sensors (left-front) -------------------------------------------------------------
    "U6": (-23.5, -8.2, 0, C),       # SCD41
    "C22": (-17.3, -12.0, 90, C),    # 10 uF, beside the supply pin on the lower edge
    "C23": (-22.2, -2.3, 0, C),      # 100 nF at the supply pin on the upper edge
    "R16": (-17.0, -5.9, 0, C),      # I2C pull-ups
    "R17": (-17.0, -4.7, 0, C),
    "U8": (-24.5, 0.9, 0, C),        # DPS368 barometer
    "C25": (-21.9, 0.9, 90, C),

    # ---- T/RH sensor on the isolation arm, reference thermometer at its root ------------------
    "U7": (G_ARM_SENSOR[0], G_ARM_SENSOR[1], 0, C),   # SHT45 at the free end
    "C24": (G_ARM_CAP_X, G_ARM_SENSOR[1], 90, C),   # its decoupling, standing beside the GND and VDD pads at the free end
    "U9": (-9.7, -18.0, 270, C),     # TMP117 board-temperature reference, on the arm's axis at its root;
                                     # turned so its GND pin faces R26 and its supply pin faces R25
    "R26": (-9.7, -15.7, 0, C),      # 0 ohm: the arm's ground return as its own thin net
    "R25": (-9.7, -20.3, 0, C),      # 10 ohm: the arm's supply as its own thin net
    "C26": (-12.2, -13.4, 0, C),

    # ---- display side: buttons and test pads (reachable with the lid off) -------------------
    "SW3": (0.0, -29.0, 0, D),       # USER, under the lid's flex button
    "SW1": (-26.5, 2.0, 90, D),      # RESET
    "SW2": (-26.5, 10.0, 90, D),     # BOOT
    "TP1": (19.5, 9.5, 0, D), "TP2": (22.0, 9.5, 0, D), "TP3": (24.5, 9.5, 0, D), "TP4": (27.0, 9.5, 0, D),
    "TP5": (19.5, 12.5, 0, D), "TP6": (22.0, 12.5, 0, D), "TP7": (24.5, 12.5, 0, D), "TP8": (27.0, 12.5, 0, D),
    "TP9": (19.5, 15.5, 0, D), "TP10": (22.0, 15.5, 0, D), "TP11": (24.5, 15.5, 0, D),
}
