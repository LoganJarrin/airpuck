#!/usr/bin/env python3
"""Generate hw/airpuck.kicad_sch through KiCad's headless IPC API.

The circuit is described block by block below; schgen.Sheet turns it into
symbols, wire stubs, global labels and power symbols. Run it again after any
change: the schematic file is rebuilt from scratch every time.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from kicode.proto.common.types import DocumentType  # noqa: E402

from kiserver import HW, api_server  # noqa: E402
import schpost  # noqa: E402
from schgen import Part, Sheet  # noqa: E402

SCH = HW / "airpuck.kicad_sch"

# ---- footprints -----------------------------------------------------------
R0402 = "Resistor_SMD:R_0402_1005Metric"
R0603 = "Resistor_SMD:R_0603_1608Metric"
C0402 = "Capacitor_SMD:C_0402_1005Metric"
C0603 = "Capacitor_SMD:C_0603_1608Metric"
C0805 = "Capacitor_SMD:C_0805_2012Metric"
SOD123 = "Diode_SMD:D_SOD-123"
TACT = "Button_Switch_SMD:SW_Push_1P1T_XKB_TS-1187A"
TP = "TestPoint:TestPoint_Pad_D1.0mm"

# ---- JLCPCB / LCSC part numbers (value -> code) -----------------------------
R = {
    "470": "C25117", "1k": "C11702", "1.5k": "C25867", "2k": "C4109", "4.7k": "C25900",
    "5.1k": "C25905", "10k": "C25744", "100k": "C25741", "150k": "C25755", "750k": "C122545",
    "1M": "C26083", "0": "C17168", "10": "C25077", "3.3k": "C25890", "68k": "C36871",
}
TMP117_FP = "Package_SON:WSON-6-1EP_2x2mm_P0.65mm_EP1x1.6mm_NoPasteEP"   # see tools/fetch_libs.py
C100N = dict(value="100nF", fp=C0402, lcsc="C1525", mpn="CL05B104KO5NNNC")
C1U = dict(value="1uF", fp=C0402, lcsc="C52923", mpn="CL05A105KA5NQNC")
C10U = dict(value="10uF", fp=C0603, lcsc="C19702", mpn="CL10A106KP8NNNC")
C1U50 = dict(value="1uF/50V", fp=C0603, lcsc="C15849", mpn="CL10A105KB8NNNC")
C4U7 = dict(value="4.7uF/25V", fp=C0805, lcsc="C1779", mpn="CL21A475KAQNNNE")
C22U = dict(value="22uF/25V", fp=C0805, lcsc="C45783", mpn="CL21A226MAQNNNE")
SCHOTTKY = dict(value="MBR0530", fp=SOD123, lcsc="C82046", mpn="MBR0530T1G")
BUTTON = dict(value="TS-1187A", fp=TACT, lcsc="C318884", mpn="TS-1187A-B-A-B")


class Design:
    """Holds the sheet plus running reference counters."""

    def __init__(self, sheet: Sheet) -> None:
        self.s = sheet
        self._count: dict[str, int] = {}

    def ref(self, prefix: str) -> str:
        self._count[prefix] = self._count.get(prefix, 0) + 1
        return f"{prefix}{self._count[prefix]}"

    def res(self, value: str) -> dict:
        return dict(value=value, fp=R0402, lcsc=R[value], mpn=f"0402 {value} 1%")

    # shorthand for vertical two-pin parts: pin 1 up on `top`, pin 2 down on `bottom`
    def r(self, at, value, top, bottom, **kw) -> Part:
        return self.s.two("Device:R", self.ref("R"), at, top, bottom, **{**self.res(value), **kw})

    def c(self, at, spec, top, bottom="GND") -> Part:
        return self.s.two("Device:C", self.ref("C"), at, top, bottom, **spec)

    def title(self, at, text) -> None:
        self.s.text(at, text, size=2.2, bold=True)

    def note(self, at, text) -> None:
        self.s.text(at, text, size=1.1)


def usb_input(d: Design, ox: float, oy: float) -> None:
    s = d.s
    d.title((ox, oy), "USB-C INPUT (5 V sink, USB 2.0 data)")
    j1 = s.part("Connector:USB_C_Receptacle_USB2.0_16P", d.ref("J"), (ox + 22.86, oy + 41.91),
                value="TYPE-C-31-M-12", fp="Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12",
                lcsc="C165948", mpn="TYPE-C-31-M-12")
    s.connect(j1, "A4", "VBUS", 5.08)
    s.inline(j1, "A5", "Device:R", d.ref("R"), "GND", gap=2.54, **d.res("5.1k"))
    s.inline(j1, "B5", "Device:R", d.ref("R"), "GND", gap=17.78, **d.res("5.1k"))
    for pin in ("A6", "B6"):
        s.connect(j1, pin, "USB_DP")
    for pin in ("A7", "B7"):
        s.connect(j1, pin, "USB_DN")
    s.nc(j1, "A8", "B8")
    s.connect(j1, "A1", "GND")
    s.connect(j1, "SH", "GND")
    u1 = s.part("Power_Protection:USBLC6-2SC6", d.ref("U"), (ox + 81.28, oy + 49.53),
                value="USBLC6-2SC6", lcsc="C7519", mpn="USBLC6-2SC6")
    for pin, net in (("1", "USB_DP"), ("6", "USB_DP"), ("3", "USB_DN"), ("4", "USB_DN"),
                     ("5", "VBUS"), ("2", "GND")):
        s.connect(u1, pin, net)
    d.note((ox, oy + 77.5), "CC1/CC2 5.1k pull-downs request 5 V from any USB-C source.\n"
                             "USBLC6 clamps D+/D- and VBUS at the connector.")
    s.flag((ox + 66.04, oy + 12.7), "VBUS")
    s.flag((ox + 86.36, oy + 12.7), "GND")


def charger(d: Design, ox: float, oy: float) -> None:
    s = d.s
    d.title((ox, oy), "POWER PATH + 1S LI-ION CHARGER (runs with or without battery)")
    u2 = s.part("Battery_Management:BQ24074RGT", d.ref("U"), (ox + 48.26, oy + 41.91),
                value="BQ24074RGTR", lcsc="C54313", mpn="BQ24074RGTR")
    s.connect(u2, "IN", "VBUS")
    s.connect(u2, "VSS", "GND")
    s.connect(u2, "~{CE}", "GND")
    s.connect(u2, "EN2", "GND")
    s.nc(u2, "ITERM")
    s.connect(u2, "TMR", "CHG_TMR")
    s.inline(u2, "EN1", "Device:R", d.ref("R"), "VBUS", gap=7.62, **d.res("150k"))
    s.inline(u2, "ILIM", "Device:R", d.ref("R"), "GND", gap=2.54, **d.res("1.5k"))
    s.inline(u2, "ISET", "Device:R", d.ref("R"), "GND", gap=17.78, **d.res("3.3k"))
    s.connect(u2, "OUT", "VSYS")
    s.connect(u2, "BAT", "VBAT")
    s.inline(u2, "TS", "Device:R", d.ref("R"), "GND", gap=2.54, **d.res("10k"))
    s.connect(u2, "~{PGOOD}", "PGOOD_N")
    s.connect(u2, "~{CHG}", "CHG_N")
    d.c((ox + 10.16, oy + 22.86), C1U50, "VBUS")
    d.c((ox + 81.28, oy + 22.86), C10U, "VSYS")
    d.c((ox + 96.52, oy + 22.86), C10U, "VBAT")
    # status: PGOOD/CHG are open drain; the LED only lights while charging (USB present)
    d.r((ox + 10.16, oy + 78.74), "100k", "+3V3", "PGOOD_N")
    d.r((ox + 30.48, oy + 78.74), "100k", "+3V3", "CHG_N")
    d.r((ox + 50.8, oy + 78.74), "1k", "+3V3", "LED_A")
    s.two("Device:LED", d.ref("D"), (ox + 78.74, oy + 78.74), "CHG_N", "LED_A",
          value="RED", fp="LED_SMD:LED_0603_1608Metric", lcsc="C2286", mpn="KT-0603R")
    d.note((ox, oy + 89.0),
           "EN2=0, EN1=1: 500 mA USB input limit.  ISET 3.3k: 270 mA fast charge (0.3 W, kept low so the\n"
           "board stays cool).  TMR 68k: 9 h safety timer for that current.  ITERM open: 10 % termination.\n"
           "TS 10k: no pack NTC.  OUT = 4.4 V on USB, VBAT on battery.")


def battery(d: Design, ox: float, oy: float) -> None:
    s = d.s
    d.title((ox, oy), "BATTERY (1S LiPo, JST-PH)")
    j2 = s.part("airpuck:BATT_PH2", d.ref("J"), (ox + 10.16, oy + 20.32), value="B2B-PH-SM4-TB",
                lcsc="C160352", mpn="B2B-PH-SM4-TB(LF)(SN)")
    s.connect(j2, "BAT+", "BATT_CONN")
    s.connect(j2, "BAT-", "GND", 20.32)
    s.connect(j2, "MP", "GND")
    q1 = s.part("Transistor_FET:AO3401A", d.ref("Q"), (ox + 45.72, oy + 20.32), value="AO3401A",
                lcsc="C15127", mpn="AO3401A")
    s.connect(q1, "G", "GND")
    s.connect(q1, "D", "BATT_CONN")
    s.connect(q1, "S", "VBAT")
    d.r((ox + 10.16, oy + 48.26), "1M", "VBAT", "VBAT_SENSE")
    d.r((ox + 33.02, oy + 48.26), "1M", "VBAT_SENSE", "GND")
    d.c((ox + 55.88, oy + 48.26), C100N, "VBAT_SENSE")
    d.note((ox, oy + 64.5), "Q1: reverse-polarity protection (gate at GND).\nVBAT_SENSE = VBAT / 2 (2 uA divider).\nJ2 pin 2 = +, pin 1 = - : check the cell before plugging.")


def ldo(d: Design, ox: float, oy: float) -> None:
    s = d.s
    d.title((ox, oy), "3.3 V RAIL (2 uA Iq LDO)")
    u3 = s.part("airpuck:RT9080-33GJ5", d.ref("U"), (ox + 30.48, oy + 22.86), value="RT9080-33GJ5",
                lcsc="C841192", mpn="RT9080-33GJ5")
    s.connect(u3, "VIN", "VSYS")
    s.connect(u3, "EN", "VSYS")
    s.connect(u3, "VOUT", "+3V3")
    s.connect(u3, "GND", "GND")
    d.c((ox + 10.16, oy + 50.8), C10U, "VSYS")
    d.c((ox + 33.02, oy + 50.8), C10U, "+3V3")


def boost(d: Design, ox: float, oy: float) -> None:
    s = d.s
    d.title((ox, oy), "5 V BOOST + PM SENSOR (switched off between readings)")
    u4 = s.part("airpuck:TPS61023", d.ref("U"), (ox + 30.48, oy + 22.86), value="TPS61023DRLR",
                lcsc="C919459", mpn="TPS61023DRLR")
    s.connect(u4, "VIN", "VSYS")
    s.connect(u4, "EN", "PM_EN")
    s.connect(u4, "SW", "BOOST_SW")
    s.connect(u4, "VOUT", "5V_PM")
    s.connect(u4, "FB", "BOOST_FB")
    s.connect(u4, "GND", "GND")
    s.two("Device:L", d.ref("L"), (ox + 10.16, oy + 50.8), "VSYS", "BOOST_SW", value="1uH",
          fp="Inductor_SMD:L_1008_2520Metric", lcsc="C66001", mpn="SWPA252012S1R0MT")
    d.c((ox + 30.48, oy + 50.8), C10U, "VSYS")
    d.c((ox + 48.26, oy + 50.8), C22U, "5V_PM")
    d.r((ox + 66.04, oy + 50.8), "750k", "5V_PM", "BOOST_FB")
    d.r((ox + 88.9, oy + 50.8), "100k", "BOOST_FB", "GND")
    d.r((ox + 109.22, oy + 50.8), "100k", "PM_EN", "GND")
    j3 = s.part("airpuck:SPS30_ZH5", d.ref("J"), (ox + 149.86, oy + 22.86), value="B5B-ZR-SM4-TF",
                lcsc="C265440", mpn="B5B-ZR-SM4-TF(LF)(SN)")
    s.connect(j3, "VDD_5V", "5V_PM")
    s.inline(j3, "RX", "Device:R", d.ref("R"), "PM_TX", gap=17.78, **d.res("470"))
    s.inline(j3, "TX", "Device:R", d.ref("R"), "PM_RX", gap=35.56, **d.res("470"))
    s.connect(j3, "GND", "GND")
    s.connect(j3, "MP", "GND")
    d.note((ox, oy + 64.5),
           "VOUT = 0.595 V x (1 + 750k/100k) = 5.06 V.  EN low: output fully disconnected (SPS30 off).\n"
           "SPS30 SEL left open = UART (115200 8N1).  Cable must be wired pin 1 to pin 1.")


def mcu(d: Design, ox: float, oy: float) -> None:
    s = d.s
    d.title((ox, oy), "MCU: ESP32-C6-MINI-1 (Wi-Fi 6, BLE 5, PCB antenna)")
    u5 = s.part("RF_Module:ESP32-C6-MINI-1", d.ref("U"), (ox + 55.88, oy + 43.18),
                value="ESP32-C6-MINI-1-N4", lcsc="C5736265", mpn="ESP32-C6-MINI-1-N4")
    nets = {
        "3V3": "+3V3", "1": "GND", "EN": "EN",
        "IO0": "VBAT_SENSE", "IO1": "BTN_USER", "IO2": "PGOOD_N", "IO3": "CHG_N",
        "IO4": "PM_RX", "IO5": "PM_TX", "IO6": "I2C_SDA", "IO7": "I2C_SCL",
        "IO8": "STRAP_IO8", "IO9": "BOOT",
        "IO12": "USB_DN", "IO13": "USB_DP", "IO14": "PM_EN", "IO15": "IO15",
        "IO18": "EPD_MOSI", "IO19": "EPD_SCK", "IO20": "EPD_CS", "IO21": "EPD_DC",
        "IO22": "EPD_RST", "IO23": "EPD_BUSY", "RXD0": "UART0_RX", "TXD0": "UART0_TX",
    }
    for pin, net in nets.items():
        s.connect(u5, pin, net)
    d.c((ox + 96.52, oy + 20.32), C10U, "+3V3")
    d.c((ox + 109.22, oy + 20.32), C100N, "+3V3")
    d.note((ox, oy + 78.0),
           "IO0-IO7 are LP (deep-sleep) pins: battery ADC, button and charger status can wake the chip;\n"
           "IO6/IO7 double as LP-I2C, IO4/IO5 as LP-UART.  IO12/IO13: native USB Serial/JTAG.")


def straps(d: Design, ox: float, oy: float) -> None:
    s = d.s
    d.title((ox, oy), "RESET / BOOT / USER BUTTON / PULL-UPS")
    d.r((ox + 5.08, oy + 17.78), "10k", "+3V3", "EN")
    d.c((ox + 22.86, oy + 17.78), C1U, "EN")
    d.r((ox + 40.64, oy + 17.78), "10k", "+3V3", "BOOT")
    d.r((ox + 58.42, oy + 17.78), "10k", "+3V3", "STRAP_IO8")
    d.r((ox + 5.08, oy + 45.72), "100k", "+3V3", "BTN_USER")
    d.r((ox + 27.94, oy + 45.72), "4.7k", "+3V3", "I2C_SDA")
    d.r((ox + 50.8, oy + 45.72), "4.7k", "+3V3", "I2C_SCL")
    for index, (net, name) in enumerate((("EN", "RESET"), ("BOOT", "BOOT"), ("BTN_USER", "USER"))):
        sw = s.two("Switch:SW_Push", d.ref("SW"), (ox + 10.16 + index * 33.02, oy + 68.58), net, "GND",
                   **BUTTON)
        d.note((sw.at[0] - 5.0, sw.at[1] + 5.2), name)


def sensors(d: Design, ox: float, oy: float) -> None:
    s = d.s
    d.title((ox, oy), "CO2 + T/RH SENSORS (I2C)")
    d.note((ox, oy + 5.5), "SCD41 0x62 (CO2).  SHT45 0x44 (T/RH) sits at the free end of the isolation arm\n"
                           "and is fed through SHT_VDD / SHT_GND so only thin traces run along the arm.")
    u6 = s.part("Sensor_Gas:SCD41-D-R2", d.ref("U"), (ox + 12.7, oy + 30.48), value="SCD41-D-R2",
                lcsc="C3659294", mpn="SCD41-D-R2")
    s.connect(u6, "VDD", "+3V3")
    s.connect(u6, "GND", "GND")
    s.connect(u6, "SCL", "I2C_SCL")
    s.connect(u6, "SDA", "I2C_SDA")
    d.c((ox + 43.18, oy + 45.72), C10U, "+3V3")
    d.c((ox + 55.88, oy + 45.72), C100N, "+3V3")
    u7 = s.part("Sensor_Humidity:SHT4x", d.ref("U"), (ox + 22.86, oy + 71.12), value="SHT45-AD1B-R2",
                lcsc="C5221601", mpn="SHT45-AD1B-R2")
    s.connect(u7, "VDD", "SHT_VDD")
    s.connect(u7, "VSS", "SHT_GND")
    s.connect(u7, "SCL", "I2C_SCL")
    s.connect(u7, "SDA", "I2C_SDA")
    d.c((ox + 43.18, oy + 71.12), C100N, "SHT_VDD", "SHT_GND")


def epaper(d: Design, ox: float, oy: float) -> None:
    s = d.s
    d.title((ox, oy), "E-PAPER: GDEY0154D67 1.54in 200x200 (SSD1681), 24-pin FPC + panel drive supply")
    j4 = s.part("airpuck:EPD_FPC24", d.ref("J"), (ox + 40.64, oy + 40.64), value="FH12A-24S-0.5SH(55)",
                lcsc="C506794", mpn="FH12A-24S-0.5SH(55)")
    nets = {
        "GDR(2)": "EPD_GDR", "RESE(3)": "EPD_RESE", "VSH2(5)": "EPD_VSH2", "BS1(8)": "GND",
        "BUSY(9)": "EPD_BUSY", "RES#(10)": "EPD_RST", "D/C#(11)": "EPD_DC", "CS#(12)": "EPD_CS",
        "SCL(13)": "EPD_SCK", "SDA(14)": "EPD_MOSI", "VDDIO(15)": "+3V3", "VCI(16)": "+3V3",
        "VSS(17)": "GND", "VDD(18)": "EPD_VDD", "VSH1(20)": "EPD_VSH1", "VGH(21)": "EPD_PREVGH",
        "VSL(22)": "EPD_VSL", "VGL(23)": "EPD_PREVGL", "VCOM(24)": "EPD_VCOM", "SHELL": "GND",
    }
    rail_stub = {"BS1(8)": 22.86, "VDDIO(15)": 22.86, "VCI(16)": 30.48, "VSS(17)": 38.1}
    for pin, net in nets.items():
        s.connect(j4, pin, net, rail_stub.get(pin, 2.54))
    # panel boost stage (Good Display reference circuit)
    bx, by = ox + 73.66, oy + 22.86
    s.two("Device:L", d.ref("L"), (bx, by), "+3V3", "EPD_SW", value="47uH",
          fp="Inductor_SMD:L_Taiyo-Yuden_NR-30xx", lcsc="C83435", mpn="SWPA3015S470MT")
    d.c((bx + 15.24, by), C4U7, "+3V3")
    q2 = s.part("Transistor_FET:Si1308EDL", d.ref("Q"), (bx + 43.18, by), value="Si1308EDL",
                lcsc="C469327", mpn="SI1308EDL-T1-GE3")
    s.connect(q2, "G", "EPD_GDR")
    s.connect(q2, "D", "EPD_SW")
    s.connect(q2, "S", "EPD_RESE")
    s.two("Device:R", d.ref("R"), (bx + 66.04, by), "EPD_RESE", "GND", value="2.2R", fp=R0603,
          lcsc="C22939", mpn="0603WAF220KT5E")
    d.r((bx + 88.9, by), "1M", "EPD_GDR", "GND")
    row2 = by + 27.94
    s.two("Device:D_Schottky", d.ref("D"), (bx + 2.54, row2), "EPD_PREVGH", "EPD_SW", **SCHOTTKY)
    d.c((bx + 30.48, row2), C1U50, "EPD_PREVGH")
    s.two("Device:C", d.ref("C"), (bx + 53.34, row2), "EPD_SW", "EPD_CP", **C4U7)
    s.two("Device:D_Schottky", d.ref("D"), (bx + 81.28, row2), "GND", "EPD_CP", **SCHOTTKY)
    s.two("Device:D_Schottky", d.ref("D"), (bx + 119.38, row2), "EPD_CP", "EPD_PREVGL", **SCHOTTKY)
    row3 = by + 48.26
    for index, net in enumerate(("EPD_PREVGL", "EPD_VSH2", "+3V3", "EPD_VDD", "EPD_VSH1", "EPD_VSL",
                                 "EPD_VCOM")):
        d.c((bx + index * 20.32, row3), C1U50, net)
    d.note((bx, oy + 5.5),
           "Socket pad = 25 - panel pin: the tail folds through the board slot to the component side.\n"
           "BS1 low = 4-wire SPI.  Storage caps are 50 V parts (VGH +20 V, VGL -20 V).")


def test_points(d: Design, ox: float, oy: float) -> None:
    s = d.s
    d.title((ox, oy), "TEST POINTS / MECHANICAL")
    nets = ("+3V3", "GND", "VSYS", "VBAT", "5V_PM", "VBUS", "UART0_TX", "UART0_RX", "EN", "BOOT", "IO15")
    for index, net in enumerate(nets):
        col, row = index // 6, index % 6
        tp = s.part("Connector:TestPoint", d.ref("TP"), (ox + 5.08 + col * 30.48, oy + 10.16 + row * 7.62),
                    rot=90, value=net, fp=TP, hide_value=True, bom=False)
        s.connect(tp, "1", net)
    for index in range(4):
        s.part("Mechanical:MountingHole", d.ref("H"), (ox + 68.58, oy + 10.16 + index * 10.16),
               value="M2", fp="MountingHole:MountingHole_2.2mm_M2", hide_value=True, bom=False)
    for index in range(3):
        s.part("airpuck:Fiducial", d.ref("FID"), (ox + 83.82, oy + 12.7 + index * 12.7))


def accuracy(d: Design, ox: float, oy: float) -> None:
    """Parts added in rev B for measurement accuracy. Created last so earlier references keep their numbers."""
    s = d.s
    d.title((ox, oy), "ACCURACY: PRESSURE, BOARD-TEMPERATURE REFERENCE, SENSOR-ARM SUPPLY, CHARGE TIMER")
    d.note((ox, oy + 5.5),
           "DPS368 0x77: air pressure for the CO2 sensor's pressure compensation (altitude and weather).\n"
           "TMP117 0x48 at the root of the isolation arm: with the SHT45 at the tip it measures the heat\n"
           "flowing along the arm, which firmware removes. Its centre pad is left unsoldered (datasheet).\n"
           "R25 / R26 only rename the arm's supply nets so they route as thin, poorly conducting traces.")
    d.r((ox + 7.62, oy + 34.29), "10", "+3V3", "SHT_VDD")
    s.flag((ox + 15.24, oy + 46.99), "SHT_VDD")     # below R25's label, so the two texts do not overlap
    d.r((ox + 38.1, oy + 34.29), "0", "SHT_GND", "GND")
    s.flag((ox + 45.72, oy + 19.05), "SHT_GND")
    u8 = s.part("Sensor_Pressure:BMP280", d.ref("U"), (ox + 86.36, oy + 29.21), value="DPS368XTSA1",
                lcsc="C3232508", mpn="DPS368XTSA1")
    s.connect(u8, "VDD", "+3V3")
    s.connect(u8, "VDDIO", "+3V3", length=7.62)    # staggered: the two pins are only 2.54 mm apart
    s.connect(u8, "1", "GND")
    s.connect(u8, "7", "GND", length=7.62)
    s.connect(u8, "CSB", "+3V3")           # high = I2C
    s.connect(u8, "SDI", "I2C_SDA")
    s.connect(u8, "SCK", "I2C_SCL")
    s.nc(u8, "SDO")                        # open (internal pull-up) = address 0x77
    d.c((ox + 118.11, oy + 34.29), C100N, "+3V3")
    u9 = s.part("Sensor_Temperature:TMP117xxDRV", d.ref("U"), (ox + 157.48, oy + 34.29), value="TMP117AIDRVR",
                fp=TMP117_FP, lcsc="C699536", mpn="TMP117AIDRVR")
    s.connect(u9, "V+", "+3V3")
    s.connect(u9, "GND", "GND")
    s.connect(u9, "SCL", "I2C_SCL")
    s.connect(u9, "SDA", "I2C_SDA")
    s.connect(u9, "ADD0", "GND")           # address 0x48
    s.nc(u9, "ALERT")
    d.c((ox + 187.96, oy + 34.29), C100N, "+3V3")
    d.r((ox + 215.9, oy + 34.29), "68k", "CHG_TMR", "GND")


def build(sheet: Sheet) -> None:
    d = Design(sheet)
    sheet.setup_page(
        title="AirPuck indoor air-quality monitor",
        revision="B",
        date="2026-11-10",
        company="AirPuck",
        comments=[
            "CO2 (SCD41) / T+RH (SHT45) / pressure (DPS368) / PM2.5 (SPS30) / 1.54in e-paper / ESP32-C6",
            "USB-C power path charger, 1S LiPo, 4-layer board for JLCPCB assembly",
            "Generated by hw/gen/make_schematic.py",
        ],
        size_mm=(420.0, 355.0),            # A3 width, with a strip added along the bottom for rev B
    )
    usb_input(d, 20.32, 22.86)
    charger(d, 127.0, 22.86)
    battery(d, 271.78, 22.86)
    ldo(d, 347.98, 22.86)
    mcu(d, 20.32, 118.11)
    straps(d, 147.32, 118.11)
    boost(d, 236.22, 118.11)
    epaper(d, 20.32, 203.2)
    sensors(d, 241.3, 198.12)
    test_points(d, 312.42, 198.12)
    accuracy(d, 20.32, 292.1)
    sheet.flush()


def main() -> int:
    if SCH.exists():
        SCH.unlink()
    with api_server() as kicad:
        kicad.create_document(str(SCH), DocumentType.DOCTYPE_SCHEMATIC)
        kicad.load_all_libraries()
        kicad.wait_for_libraries()
        schematic = kicad.get_schematic()
        sheet = Sheet(kicad, schematic)
        build(sheet)
        schematic.save()
    touched = schpost.apply(SCH, sheet.specs)
    print(f"applied properties to {touched} symbols")
    print(f"wrote {SCH}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
