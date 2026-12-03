# AirPuck firmware

ESP-IDF application for the ESP32-C6-MINI-1 on the AirPuck rev B board.

```
fw/
  main/                     hardware layer and application
    app_main.c              measurement cycle, sleep, setup mode
    power.c  sensors.c  epd.c  settings.c  net_wifi.c  ble.c  provisioning.c
    board.h                 pin map
  components/airpuck_core/  hardware-independent logic (also compiled and tested on a PC)
    sensirion.c  sps30.c    sensor wire formats (CRC, SHDLC framing)
    bthome.c                BLE advertisement encoding
    schedule.c  readings.c  duty-cycle plan, air-quality levels, battery curve
    fb.c  ui.c  fonts.c     framebuffer, screen layouts, generated bitmap fonts
  test/host/                unit tests for airpuck_core (plain C, run on the PC)
  dist/                     prebuilt image for flashing without the toolchain
```

## Flash the prebuilt image

No toolchain needed, only `esptool` (a small Python package):

```bash
pip install esptool
esptool.py --chip esp32c6 --port /dev/cu.usbmodem* write_flash 0x0 fw/dist/airpuck-revB-merged.bin
```

The board enumerates as a USB serial/JTAG device as soon as USB-C is plugged in. If it does not
(blank chip, or firmware asleep between cycles, which it is on USB too), hold BOOT, tap RESET,
release BOOT and try again.

## Build from source

Built and tested with **ESP-IDF v5.5.6** (target `esp32c6`).

```bash
. $IDF_PATH/export.sh
cd fw
idf.py set-target esp32c6
idf.py build
idf.py -p /dev/cu.usbmodem* flash monitor
```

Settings are under `idf.py menuconfig` → *AirPuck*:

| Option | Default | Meaning |
| --- | --- | --- |
| `AIRPUCK_CYCLE_SECONDS` | 300 | measurement interval, on battery and on USB |
| `AIRPUCK_PM_WARMUP_SECONDS` | 12 | fan run time before PM samples are used |
| `AIRPUCK_BLE_WINDOW_MS` | 1500 | BLE advertising time per cycle |
| `AIRPUCK_TEMP_OFFSET_CENTI` | 0 | fine temperature trim after the automatic heat-flow correction, 0.01 °C |
| `AIRPUCK_FRESH_AIR_PPM` | 425 | outdoor CO2 reference for self-calibration and the 10-s calibration |
| `AIRPUCK_STAY_AWAKE_ON_USB` | off | development only: stay awake on USB so the console stays up (adds heat) |
| `AIRPUCK_EPD_ROTATION` | 0 | turn the screen by 90/180/270° if it comes up rotated |
| `AIRPUCK_MQTT_URI` | empty | default broker, e.g. `mqtts://user:pass@broker.example:8883`. Prefer `mqtts://`: `mqtt://` sends the password and readings unencrypted |
| `AIRPUCK_PROV_POP` | empty | fixed setup PIN; empty means each device makes up its own 8-digit PIN and shows it on the setup screen |

## Host tests

```bash
cd fw/test/host
make            # build and run
make coverage   # with clang source coverage
```

The tests cover the Sensirion CRC and conversions against the datasheet examples, the CO2
sensor's pressure, calibration and fresh-air helpers, the DPS368 coefficient layout and pressure
formula, the TMP117 conversion, the humidity physics and heat-flow correction, the estimator that
learns the sensor arm's thermal ratio (against simulated CC/CV charges with board and sensor lag,
noise, room drift, unplugging and a room warming around an idle device), the guard that stops an
indoor "outdoor" calibration, that every message line fits on the display, SPS30 frame encoding/decoding including byte stuffing and
error paths, both BTHome payloads, the wake-up planner, the battery curve and the screen renderer (the renderer also writes
`build/screen_*.pbm` so the layout can be looked at).

## Using it

- **Bluetooth:** every cycle the device broadcasts a BTHome v2 advertisement named `AirPuck`
  with battery, temperature, humidity, PM2.5 and CO2, then switches to a second packet with
  pressure and dew point. Home Assistant's Bluetooth integration discovers it on its own and
  merges the two.
- **Wi-Fi:** hold USER for 3 s. The display shows a name (`AirPuck-XXXXXX`) and PIN. Open
  Espressif's *ESP BLE Provisioning* app (iOS/Android), pick the device, enter the PIN and your
  Wi-Fi credentials. To set the MQTT broker at the same time, send its URI to the custom
  endpoint `mqtt` (`esp_prov.py --custom_data`), or set `AIRPUCK_MQTT_URI` at build time.
- **MQTT:** state is published as JSON to `airpuck/<id>/state`; Home Assistant discovery
  records go to `homeassistant/sensor/airpuck_<id>/…/config` once after each cold start.
- **MQTT fields:** `co2`, `temperature`, `humidity`, `dew_point`, `pressure`, `pm1`, `pm25`,
  `pm10`, `battery`, `battery_mv`, `usb`, `charging`, and `heat_correction` (how much the
  heat-flow correction removed this cycle, for checking it).
- **Button:** tap = measure everything now and refresh the whole screen; hold 3 s = Wi-Fi setup;
  hold 10 s = outdoor CO2 calibration (put the puck outdoors or at a wide-open window first).

## Verification

The core logic is unit-tested on a PC and the whole application compiles and links for the
ESP32-C6 with no warnings. The settings most likely to need adjusting on a new board are listed in
`docs/design-notes.md` (display orientation and busy polarity, SPS30 warm-up time).
