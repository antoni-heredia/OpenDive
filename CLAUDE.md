# CLAUDE.md

Guidance for Claude Code (claude.ai/code) when working in this repository. Code comments, UI and docs are in Spanish; commit messages in English.

## What this is

OpenDive (called DiveComputer until 2026-12-30): dive computer on an ESP32-S3 (Super Mini): depth and temperature (MS5837-30BA), Bühlmann ZHL-16C decompression, tilt-compensated compass, 160×128 ST7735 screen, dive log on microSD and a WiFi portal. **People may dive with it: anything touching decompression, depth or alerts needs a test in `test/`.**

## Commands

```bash
pio run                     # build (env esp32-s3-devkitc-1)
pio run -t upload           # flash
pio device monitor          # serial, 115200
pio test -e pc              # logic tests on the PC, no board needed (needs g++)
pio run -e i2c_scan-s3 -t upload         # I2C scanner, compass bus
pio run -e i2c_scan-s3-wire1 -t upload   # I2C scanner, pressure bus
```

## Source files

`deco.h`, `dive.h` and the parts marked *pure* compile without Arduino, so they are tested on the PC.

| File | Purpose |
|------|---------|
| `src/deco.h` | ZHL-16C engine: tissues, ceiling, NDL, stop plan |
| `src/dive.h` | Dive logic: surface pressure, ascent rate, safety stop, start/end, alerts, saved state. `DiveCore` ties it together |
| `src/ms5837.h` | Pressure sensor: checked maths (pure) and the Wire1 driver (Arduino) |
| `src/rv3028.h` | Clock of carrier board v4: register values (pure) and the Wire driver (Arduino) |
| `src/power.h` | Board v4 (pure): when the screen and WiFi go off, when to sleep, water or taps on GPIO 12 |
| `src/divelog.h` | Log format, statistics, JSON and UDDF (pure) and the SD part (Arduino) |
| `src/screen.h` | Drawing, only on top of `Adafruit_GFX` |
| `src/web.h` | Portal page, vanilla JS, no CDN. Looks like openHealth: ink interface, one colour per measure (`--d-…`), dark and light |
| `src/main.cpp` | Pins, tasks, HTTP handlers, WiFi, NVS |

`src/main.xxcpp` is the first prototype, kept for reference and not compiled. `src/i2c_scan.cpp` is the I2C scanner.

## Pins (ESP32-S3)

| GPIO | Signal |
|------|--------|
| 3 / 4 | SPI MOSI / SCLK (screen + microSD) |
| 5 / 6 | microSD MISO / CS |
| 9 / 10 / 11 | Screen RST / DC / CS |
| 1 / 2 | `Wire` SDA / SCL: compass + accelerometer (+ RV-3028 clock at 0x52 on board v4) |
| 8 / 13 | `Wire1` SDA / SCL: MS5837 |
| 48 | RGB LED on the module |
| 7 | Carrier boards: battery (half voltage) |
| 12 | Carrier boards: water contacts (low = wet). On v4 the accelerometer's INT1 also pulls it low (double tap) |
| 43 | v3: descent LED. v4: both edge LEDs — high = red, low = white, input = off |
| 44 | v3: 30 m LED. **v4: screen backlight, low = on.** Driving it as the v3 LED would black out the screen at 30 m |

Three sets of hardware run the same firmware, detected at boot (`setupBoard()`): the prototype (HMC5883 + LSM303 at 0x18), carrier board v3 and carrier board v4 (both with LSM303AGR: LIS2MDL at 0x1E, accelerometer at 0x19). v4 is the one whose clock answers at 0x52; if the clock is broken, the 100 k pull-up on GPIO 44 tells it from v3. The LSM303AGR axes are **left-handed** (datasheet fig. 2), which is why the remap in `calculateHeading()` is not a pure rotation: X down, Y left, Z towards the diver.

## Tasks

| Core | Task | Does |
|------|------|------|
| 0 | `depthTask` | Reads the MS5837 (~40 ms), feeds `DiveCore`, publishes `g_shared` |
| 1 | `loop()` | Compass, screen, alerts, SD, NVS, WiFi and HTTP |

On board v4 `depthTask` also does the sleeping: `loop()` turns everything off in `sleepAtSurface()` and waits, and `depthTask` calls `esp_light_sleep_start()` between readings until there is a reason to wake up.

Shared data goes through `g_shared` under `g_mutex`; `loop()` works on a `snapshot()`. `Wire` is only used from Core 1 and `Wire1` only from Core 0.

## Rules that must not be broken

- **Integrate measured time, never an assumed step.** `DiveCore::feed()` takes the real elapsed seconds. The old code added 0.1 s per loop while loops took ~0.14 s, so the no-stop limit came up to 40 % late.
- **Everything is computed in absolute pressure**, not metres; the surface pressure is measured (altitude).
- **A sensor failure is never silent.** Reads return `false`; after 3 s the screen shows it and tissues keep loading at the last good depth. `loop()` also flags a stalled `depthTask`.
- **Unknown surface time counts as zero.** Tissues are saved in NVS every 30 s while diving. The phone sends the time when the portal opens (`/api/hora`), and only then is the time spent switched off credited (`DecoEngine::creditGap`). Board v4 keeps the time while off, so it credits it at boot — unless the clock lost power (`PORF`) or is behind the last saved state: then it is unknown again.
- **The simulated dive is on purpose** (no sensor at boot → 30 m demo profile). It is labelled on screen and in the log, never saved as nitrogen, never exported in bulk, and never used if the last boot ended mid-dive.
- **Never sleep unless something can wake it up.** Board v4 sleeps only at the surface, with a working pressure sensor, no urgent alert, and once a double tap has been recognised on that unit (`toques` in NVS). While diving the screen is always on.
- **Anything done "once per second" at the surface must use the real elapsed time**: asleep, `feed()` is called every 3 s.
- A missing compass, accelerometer or SD card must not stop the rest.

## Power on board v4 (`src/power.h`)

Pressure is measured every 3 s while asleep; deeper than 0.4 m, a double tap, water or a lost sensor wake it up. Screen off after 1 min (dimmed for the last 10 s), WiFi off 5 min after the page was last used. First double tap: screen; second one: WiFi. CPU at 80 MHz whenever WiFi is off (all boards). It does not sleep while a computer is connected over USB; to flash it while asleep, tap it first. The tap threshold (`setupTaps()`) is a guess until tried in the real housing.

The RV-3028 leaves the factory with backup switchover disabled; `Rv3028::configure()` writes it to its EEPROM once.

## Behaviour constants (`src/dive.h`, `src/deco.h`)

Dive starts at 1 m and ends after 3 min above 0.7 m; under 1 min is discarded. Ascent alerts at 9 and 12 m/min over 8 s. Safety stop: 3 min between 3 and 6 m after reaching 10 m. Gradient factor 0.85 (single), stops every 3 m, plan at 9 m/min.

## Gas, oxygen and flying

- Air or one nitrox mix (22–40 %), chosen in the portal for the next dive (`DiveCore::setGas`). **It goes back to air** at power-on and 30 min after a dive that used it, because a mix left over from another bottle would make the no-stop limit too long. A reset underwater keeps it.
- The mix is only breathed underwater: at the surface tissues always off-gas on air.
- Alerts above ppO2 1.4 bar (the maximum depth shown for the mix) and 1.6 bar (urgent). `OxygenClock` is the NOAA CNS table; above 1.6 bar it is extrapolated.
- `NoFly` follows DAN: 12 h after a single dive, 18 h after several (within 48 h), 24 h after any decompression. Time spent switched off is credited only if there has been no dive since power-on.
- Not possible yet: switching gas underwater (no input) and trimix (needs 16 helium compartments).

## Dive log

`/buceos/00012.csv` (`t_s,prof_m,temp_c,rumbo_deg,ndl_min,techo_m`, one row every 5 s) and `/buceos/00012.txt` (`clave=valor`). Statistics are always computed from the rows. An old `/dive.csv` is split into this format at boot and kept as `/dive-antiguo.csv`.

## Portal

Open WiFi `Brujula-Calib`, http://192.168.4.1. Off during a dive, back when it ends.

| Endpoint | |
|----------|--|
| `GET /api/dives` | Summaries, with a mini profile |
| `GET /api/dive?id=N` | Samples |
| `GET /api/uddf[?id=N]` | UDDF of one dive, or of every real dive with a date |
| `GET /data?id=N` | Raw CSV |
| `POST /api/meta?id=N&location=&starttime=` | Place and local start time |
| `POST /api/hora?utc=&tz=` | Clock, seconds UTC and minutes of offset |
| `POST /api/gas?o2=` | Mix for the next dive: 0 (air) or 22–40. Refused while diving |
| `POST /api/nitrogeno` | Forget residual nitrogen, oxygen and the wait to fly |
| `POST /api/pantalla?giro=` | Rotate the picture 180° (0 or 1), remembered |
| `POST /clearlog` | Delete all dives |
| `/start` `/stop[?cancel=1]` `/reset` | Compass calibration |
| `GET /status` | Device status: sensors, gas, tissues (% of the limit), oxygen, seconds until flying, board (0, 3 or 4), clock, taps |
