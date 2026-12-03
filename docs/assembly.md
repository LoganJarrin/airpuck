# Assembly and bring-up

The assembled board from JLCPCB carries everything except the parts below, which plug in.

## Parts to buy separately

| Qty | Part | Notes |
| --- | --- | --- |
| 1 | Good Display **GDEY0154D67** e-paper panel | 1.54", 200×200, black/white, 24-pin 0.5 mm FPC tail. Waveshare's bare 1.54" V2 panel is the same glass. |
| 1 | Sensirion **SPS30** particulate sensor | |
| 1 | Cable JST **ZHR-5 to ZHR-5**, 1.5 mm pitch, 5 wires, 60–100 mm | Must connect pin 1 to pin 1 (see the warning below). |
| 1 | 1S Li-polymer cell **603450** (6 × 34 × 50 mm, about 1200 mAh) with protection circuit and JST-PH 2 mm plug | Anything up to 35 × 50.5 × 6.8 mm fits. At least 300 mAh (charge current is 270 mA). |
| 4 | M2 × 6 mm self-tapping screws for plastic, pan head | Head diameter 4 mm or less. |
| 1 | Thin double-sided tape, 0.2–0.25 mm (for example 3M 9495LE), about 30 × 30 mm | Holds the display glass on the board. |
| 3 | Stick-on feet, 8 mm, at least 2 mm thick | Needed: they lift the puck so the floor vents of the sensor chamber can breathe. |
| | About 40 g of PETG or PLA | |

## Printing

All three parts print without supports, 0.2 mm layers, 3 perimeters, 20 % infill.

| File | Orientation |
| --- | --- |
| `mech/out/airpuck_base.stl` | as modelled, floor on the bed |
| `mech/out/airpuck_tray.stl` | as modelled, plate on the bed |
| `mech/out/airpuck_lid.stl` | upside down, outer face on the bed (gives the clean top surface) |

If the lid is too tight or too loose, change `FIT` in `mech/enclosure.py` (0.15 mm per side by
default) and run it again.

## Two things to check before plugging anything in

1. **Battery polarity.** JST-PH cells are not standardised. On the board, the `+` mark next to J2
   is the positive pin (the pin nearer the USB port). Compare it with the red wire of your cell. If they
   differ, lift the two crimp tabs in the plug with a pin and swap the wires. A reversed cell
   does no damage (Q1 blocks it) but the device will not run from it.
2. **PM sensor cable.** With a meter, confirm that pin 1 at one end is connected to pin 1 at the
   other (some double-ended cables are wired 1-to-5). On the board, J3 pin 1 is marked `5V` and
   pin 5 `GND`. A reversed cable puts 5 V on the sensor backwards.

## Assembly

1. **Flash the firmware** (see `fw/README.md`) with only USB connected. The board runs without
   a battery.
2. **Display.** Put tape on the back of the glass. The glass goes on the bare side of the board
   inside the four printed corner marks, tail towards the slot. Feed the tail down through the
   slot, fold it back under the board, flip up the latch of J4, push the tail in fully with its
   gold contacts facing away from the board, close the latch. Do not crease the tail: let it
   form a small loop round the slot edge.
3. **PM sensor.** Lay the SPS30 in the base pocket, label up, with its air openings against the
   two windows in the back wall. Plug the cable into the sensor and lead it forward.
4. **Tray.** Drop the tray over the four bosses (cable notch to the front). It holds the sensor down.
5. **Battery.** Lay the cell between the fences on the tray, lead towards the opening on the left.
6. **Connect** the battery to J2 and the sensor cable to J3 on the underside of the board, then
   lower the board onto the bosses (USB port into its window) and fit the four screws. Do not
   over-tighten: the screws cut their own thread in the plastic.
7. **Lid.** Line up the notch in the lid's inner ring with the key at the front of the base and
   press until it clicks. To open, pull up at the USB side.

## Bring-up checklist

Test pads are on the display side, right of the glass (labels are next to the pads).

| Step | Expect |
| --- | --- |
| USB only, no battery | `BUS` 5 V, `SYS` 4.4 V, `3V3` 3.3 V. The red LED may flicker: the charger is looking for a battery. |
| USB serial console | The board appears as a USB serial/JTAG device; boot log at any baud rate. |
| First boot | Display shows `---` then CO2 after about 6 s. CO2 reads high for the first minutes. |
| Battery fitted, USB removed | `BAT` 3.5–4.2 V, `SYS` about 50 mV lower, display keeps updating every 5 minutes. |
| Tap USER | Fan runs for about 18 s (`5V` pad at 5.0–5.1 V), PM2.5 value appears, display flashes once (full refresh). |
| Hold USER 3 s | Display shows `WI-FI SETUP`; run `tools/provision.py` (see `fw/README.md`) and the device restarts with Wi-Fi set. |
| Console line `tip ... root ... ->` | Every cycle the log shows the T/RH sensor (tip), the reference thermometer (root) and the corrected result. On battery after an hour the two raw readings should be within a few tenths of a degree. |
| Console line `pressure` in the cycle summary | 950–1050 hPa near sea level; about 12 hPa lower per 100 m of altitude. |
| Hold USER 10 s (outdoors or at an open window; not in the first 5 days after the board was made, while the CO2 sensor settles from soldering) | Display shows `CO2 CALIBRATION`, then after about 5 minutes `CO2 CALIBRATED` with the correction in ppm. |
| Charging | LED on, status bar shows `+nn%`; LED off when full. |

If the display stays blank: check that the tail is fully seated and the latch is closed, then
read the console — `panel stayed busy` means the panel is not answering. If the image is
upside down or mirrored, set `AIRPUCK_EPD_ROTATION` (see `fw/README.md`).

The device deep-sleeps between cycles even on USB, so the serial console drops between cycles.
To flash or watch it continuously: hold BOOT, tap RESET, release BOOT (ROM download mode), or
build with `AIRPUCK_STAY_AWAKE_ON_USB` for development.
