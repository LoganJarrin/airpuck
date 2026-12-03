# AirPuck rev B — product specification

AirPuck is a battery-powered indoor air-quality monitor in a 76 mm desktop puck. It measures
CO2, temperature, relative humidity, air pressure and PM2.5, shows them on an e-paper display, and reports
them over Bluetooth LE and Wi-Fi. It charges and runs from USB-C, with or without the battery
fitted.

## 1. Requirements and how they are met

| Requirement | Solution |
| --- | --- |
| CO2 | Sensirion SCD41 photoacoustic NDIR sensor, 400–5000 ppm, ±(50 ppm + 5 %), with automatic self-calibration |
| Temperature, humidity | Sensirion SHT45 (±0.1 °C, ±1.0 %RH) at the free end of a slotted, copper-free arm of the board, in a vented chamber of the case. A TI TMP117 (±0.1 °C) at the arm's root measures the heat that still flows along the arm, and the firmware removes it (section 7) |
| Air pressure | Infineon DPS368 (±1 hPa absolute, ±0.06 hPa relative), read every cycle and passed to the CO2 sensor for its pressure compensation; also reported |
| PM2.5 | Sensirion SPS30 laser particle sensor (PM1/2.5/4/10), switched 5 V supply, fan runs only while sampling |
| E-paper display | Good Display GDEY0154D67, 1.54", 200×200, black/white, partial refresh, about 1 µA between updates |
| USB-C charging, runs with or without battery | TI BQ24074 power-path charger: the system rail is fed from USB directly, the battery only supplements it; 500 mA USB input limit, 270 mA charge current (kept low so the board stays cool) |
| Wi-Fi and Bluetooth, PCB antenna | Espressif ESP32-C6-MINI-1 module (Wi-Fi 6 2.4 GHz, BLE 5, on-module PCB antenna, pre-certified); the antenna end overhangs a notch in the board |
| Four-layer PCB, JLCPCB assembly | 70 mm round board, signal / ground / 3V3 / signal, every assembled part from the JLCPCB library with its LCSC number in the schematic |
| 3D-printable enclosure | Three FDM parts (base, battery tray, lid), no supports, four M2 screws, snap-on lid |
| Firmware | ESP-IDF application: duty-cycled measurement, BTHome v2 BLE broadcast, MQTT with Home Assistant discovery, setup over the USB cable, over-the-air updates with rollback, encrypted settings storage |

## 2. Key figures

| | |
| --- | --- |
| Size | Ø76 mm × 30 mm |
| Board | Ø70 mm, 1.6 mm, 4 layers, components on one side plus three buttons on the display side |
| Supply | USB-C 5 V (500 mA max), or 1S Li-polymer cell on JST-PH |
| Battery bay | 35 × 50.5 × 6.8 mm — fits a 603450 cell (about 1200 mAh) with protection circuit |
| Rails | VSYS 3.0–4.4 V, 3.3 V / 600 mA LDO (2 µA quiescent), 5 V boost for the PM sensor only |
| Measurement interval | 5 min on battery and on USB (CO2, T, RH, pressure); PM2.5 every 15 min; Wi-Fi report every 15 min on battery, every 5 min on USB |
| Radio | BLE advertising (BTHome v2) every cycle; Wi-Fi station + MQTT |
| Sleep current | about 0.23 mA average between cycles, 0.2 mA of it the SCD41 idling so that self-calibration keeps working |
| Battery life | about 19 days from 1200 mAh at the default schedule; 4 weeks with PM every 30 min (section 4) |
| Controls | USER button (tap: refresh now; hold 3 s: Wi-Fi setup; hold 10 s: outdoor CO2 calibration), RESET and BOOT under the lid |
| Indicators | e-paper status bar; red LED at the USB port while charging |

## 3. Architecture

```
 USB-C ──► ESD (USBLC6) ──► BQ24074 power path ──► VSYS ──► RT9080 LDO ──► 3V3 ──► ESP32-C6-MINI-1
   │  D+/D- native USB                │   ▲                  │                          │
   └──────────────────────────────────┼───┼──────────────────┼──────────────────────────┤ USB Serial/JTAG
                                      ▼   │                  └► TPS61023 boost ─► 5 V ─► SPS30 (UART)
                     reverse-polarity FET │                        (enable from MCU)
                        1S LiPo (JST-PH) ─┘
 ESP32-C6:  I2C ─► SCD41 (CO2) + SHT45 (T/RH) + TMP117 (reference) + DPS368 (pressure)
            SPI ─► SSD1681 e-paper via 24-pin FPC
            ADC ◄─ VBAT/2     GPIO ◄─ PGOOD, CHG, USER button (all on deep-sleep wake-capable pins)
```

Design decisions worth knowing:

- **Power path instead of a bare charger.** With a plain charger the load would sit across the
  cell, the device could not run without a battery, and charge termination would be unreliable.
- **LDO instead of a buck-boost.** The sensors need a quiet rail (SCD41: under 30 mV ripple) and
  the average load is under 2 mA, where a 2 µA-quiescent LDO beats a switcher. The cell is usable
  down to about 3.4 V, which is over 90 % of its capacity.
- **SPS30 on its own switched 5 V rail and on UART.** The boost converter disconnects its output
  when disabled, so the sensor draws nothing between samples, and an unpowered sensor cannot
  load the I2C bus that the other two sensors share.
- **SCD41 stays powered between single shots.** Power-cycling it would save about 0.2 mA but
  disables automatic self-calibration, which the sensor needs to stay accurate over years.
- **Every signal that must wake the device is on an LP pin** (GPIO0–7): the button, USB plug-in
  and the battery measurement.
- **Two thermometers instead of a fixed offset.** A fixed offset is only right for one heat load,
  and this board's heat load changes (charging, radio, PM fan). Measuring the temperature
  difference along the sensor arm gives the correction for whatever the load is.
- **Low charge current.** 270 mA instead of 445 mA roughly halves the charger's heat (about
  0.35 W at most) at the cost of a longer charge.
- **E-paper tail folds through a slot** to a top-contact socket on the component side, so the
  glass sits flat on the bare side of the board directly under the lid window.

## 4. Power budget on battery (3.7 V nominal)

| Consumer | Per event | Period | Average |
| --- | --- | --- | --- |
| SCD41 idle | 0.20 mA | continuous | 0.20 mA |
| SCD41 single shot | 77 mC | 5 min | 0.26 mA |
| MCU awake (measure, draw, BLE) | about 8 s, 65 mC | 5 min | 0.22 mA |
| E-paper refresh | about 1.5 mC | 5 min | 0.005 mA |
| Barometer and reference thermometer | 40 ms × 0.4 mA, 125 ms × 0.14 mA | 5 min | under 0.001 mA |
| SPS30 + boost (12 s warm-up, 5 s sampling) | 17 s × 80 mA | 15 min | 1.51 mA |
| Wi-Fi connect + MQTT publish | about 1.5 s × 100 mA | 15 min | 0.17 mA |
| Sleep: ESP32-C6 7 µA, LDO 2 µA, divider 2 µA, charger 6.5 µA, pull-ups, display 1 µA | | continuous | 0.02 mA |
| **Total** | | | **about 2.4 mA** |

1200 mAh × 0.9 usable ÷ 2.4 mA ≈ 19 days; with the PM sensor every 30 minutes instead of 15 it
is about 4 weeks, and without PM sampling about 2 months. The PM sensor dominates, so its
interval (`pm_every`) is the setting to change for longer life. Below 3.5 V the firmware stops
PM sampling and Wi-Fi; below 3.3 V it shows a "battery empty" screen and sleeps until USB power
appears.

On USB power the device keeps the same 5-minute cycle and deep-sleeps between cycles, so it adds
no heat of its own while charging; it reports over Wi-Fi every cycle. A full charge takes about
5 hours at 270 mA (the charger's safety timer is set to about 9 hours to match).

## 5. Mechanical concept

Top to bottom: lid with the display window → e-paper glass on the board's display side → board,
components facing down → battery on a printed tray → SPS30 on the enclosure floor.

- The SPS30's inlet and outlet face a recess in the back wall, below the USB-C port, with a wall
  between the two openings so exhaust air is not drawn back in.
- CO2 and T/RH sensors sit at the front-left edge, as far as the board allows from the charger
  (back-right) and the radio module (right). The CO2 sensor has three side vents. The T/RH
  sensor's arm ends in a chamber walled off from the rest of the case, with five side vents and
  four floor vents, so room air flows past it rather than air warmed inside the case. The floor
  vents need the stick-on feet so the puck stands clear of the desk.
- The antenna end of the module overhangs a board notch on the right; there is only plastic near it.
- The lid snaps into the base and presses the board edge onto its ledge; the four M2 screws
  take the USB plug forces.

## 6. Firmware behaviour

1. Wake (timer, button, or USB plug-in), read battery and charger state, decide the plan for
   this cycle (`schedule_plan`).
2. Read the reference thermometer, the SHT45 and the barometer first, before anything has warmed
   the board. Pass the pressure to the SCD41, start its single shot (5 s), optionally run the SPS30.
3. Draw the screen (partial refresh; full refresh once an hour and on user action).
4. Advertise the readings as BTHome v2 for 1.5 s; Home Assistant and other BTHome receivers pick
   them up without pairing.
5. Every third cycle: join Wi-Fi, publish JSON to `airpuck/<id>/state` (Home Assistant discovery
   records are published once), disconnect.
6. Deep sleep until the next cycle, on USB as on battery. (A development option keeps it awake
   on USB so the serial console stays connected.)

Wi-Fi and the MQTT broker are set up by holding the USER button for 3 s and running
`tools/provision.py` on a computer connected by USB, so no credentials cross the radio (Bluetooth
setup with a phone app is a build option). Settings and Wi-Fi credentials are stored encrypted.
Updates can be offered over MQTT and are installed only when their SHA-256 matches; a new image
that fails to complete a cycle rolls back. Holding the button for 10 s starts the
outdoor CO2 calibration (section 7). If the readings it takes are far above outdoor air (an
occupied room), it refuses and says so instead of calibrating to the wrong level.

## 7. Accuracy notes

These are the sensor makers' datasheet figures.

| Quantity | Sensor | Datasheet accuracy | Drift |
| --- | --- | --- | --- |
| CO2, 400–1000 ppm | SCD41 | ±(50 ppm + 2.5 % of reading) | none added for five years if it sees fresh air weekly; after that typically ±(5 ppm + 0.5 % of reading) per year |
| CO2, 1001–2000 ppm | SCD41 | ±(50 ppm + 3 % of reading) | |
| CO2, 2001–5000 ppm | SCD41 | ±(40 ppm + 5 % of reading) | |
| CO2 repeatability | SCD41 | ±10 ppm | |
| PM1 and PM2.5, 0–100 µg/m³ | SPS30 | ±(5 µg/m³ + 5 % of reading) | ±1.25 µg/m³ per year |
| PM1 and PM2.5, 100–1000 µg/m³ | SPS30 | ±10 % of reading | ±1.25 % of reading per year |
| PM4 and PM10, 0–100 µg/m³ | SPS30 | ±25 µg/m³ (estimated, not measured directly) | |
| Temperature | SHT45 | ±0.1 °C typical | |
| Relative humidity | SHT45 | ±1.0 %RH typical | below 0.2 %RH per year |
| Board-temperature reference | TMP117 | ±0.1 °C (−20 to 50 °C) | ±0.03 °C after 1000 h at 150 °C |
| Air pressure | DPS368 | ±1 hPa absolute, ±0.06 hPa relative | |

What moves the real device away from those figures:

- **CO2, pressure:** the barometer's reading is passed to the CO2 sensor every cycle, so altitude
  and weather are compensated. This is station pressure, not pressure reduced to sea level.
- **CO2, calibration:** the SCD41 corrects itself by assuming the lowest reading of each week is
  fresh air. The firmware sets that reference to 425 ppm (the sensor's built-in 400 ppm is out of
  date; configurable). It needs about a week of use to settle, and a room that never airs out
  will slowly read low. For a known-good start, hold the button for 10 s with the puck outdoors or
  at a wide-open window: it takes five readings a minute apart and calibrates to the reference.
- **Temperature and humidity:** anything inside a closed case reads warm unless the heat is dealt
  with. Rev B does three things. The sensor sits at the free end of a slotted arm of bare board,
  so little heat reaches it; it sits in its own vented chamber; and a second precise thermometer
  at the root of the arm measures the heat that still flows along it. In steady state the tip
  reads high by k × (root − tip), and the firmware subtracts exactly that, then refers the
  humidity to the corrected temperature and reports the dew point, which does not depend on where
  it is read. The ratio k starts at 0.5, from a heat-flow model of the arm, and the firmware
  refines it on its own while USB is connected: within an hour the room hardly changes, but the
  board warms after plug-in and cools as the charge current tapers off,
  and that change is enough to measure k. Hours in which the board's temperature barely moves,
  or the room warms around an idle device, are ignored. The board also produces less heat than in
  rev A: lower charge current, and deep sleep on USB. A fixed trim (`AIRPUCK_TEMP_OFFSET_CENTI`)
  remains for anyone who compares against a trusted thermometer. The correction is least reliable
  in the first half hour after USB is plugged in, before the board's heat has settled.
- **PM:** the SPS30 counts particles optically and converts to mass with an assumed particle
  density, so smoke, dust and cooking aerosols read with different errors. It is factory-calibrated
  against a TSI DustTrak, itself an optical instrument. PM4 and PM10 are estimates from the
  small-particle count. The fan runs for 17 s per reading, which the datasheet's start-up times
  cover down to about 100 particles/cm³; in cleaner air raise `AIRPUCK_PM_WARMUP_SECONDS` to 30.

## 8. Uses

The hardware is a general room-air sensor node, so the same unit serves several jobs:

- **Ventilation check:** CO2 is a direct measure of how much exhaled air is in a room. Bedrooms,
  offices, classrooms and meeting rooms are the common cases.
- **Home automation trigger:** Home Assistant picks up the Bluetooth broadcast (BTHome) or the
  MQTT topics without custom code, so a fan, air purifier or ventilation unit can follow CO2 or PM.
- **Particle sources:** cooking, candles, 3D printers, workshops, and outdoor smoke coming indoors.
- **Climate logging:** temperature, humidity, dew point and pressure for comfort, mould risk,
  instruments, stored goods or a simple weather trend.
- **Portable survey:** about 19 days on a charge, so it can be carried between rooms or left
  somewhere without power.
- **Other firmware:** the ESP32-C6 radio also supports Thread and Zigbee (IEEE 802.15.4). A Matter,
  Thread or Zigbee sensor is possible on the same board; the current firmware does not include it.

What it is not:

- **Not a safety alarm.** It has no carbon monoxide, gas or certified smoke detection.
- **No VOC, NOx, formaldehyde or radon sensing.**
- **Not for outdoors or condensing humidity.** The case is vented and unsealed.
- **Not a reference instrument.** Do not use it for regulatory or workplace compliance measurements.
