# SCWeather

ESP32 firmware for a WEMOS ESP-WROOM-32 attached to a TAOBAO Weather Station 5 board over UART2.

## What this project currently includes

- UART ingest on RX `GPIO17` and TX `GPIO16`
- Multi-format parser for WS5 serial and status frames
- Prometheus scrape endpoint at `/metrics`
- Browser control panel at `/`
- JSON state endpoint at `/api/state`
- Make targets for build, flash, serial monitoring, and port discovery
- Copilot instruction files for project continuity

## Stack choice

This project uses PlatformIO with the Arduino framework on ESP32 because it gives you:

- predictable local builds
- easy serial upload and monitor workflows
- a simple built-in web server for `/` and `/metrics`
- clean support for later growth into OTA, sensors, or persistent config

## Hardware assumptions

- ESP32 dev board compatible with `board = esp32dev`
- WS5 serial output connected to `GPIO17` as RX and `GPIO16` as TX
- WS5 UART speed defaults to `9600`; override in `include/local_config.h` if needed

## First-run setup

1. Install PlatformIO CLI.
2. Copy `include/local_config.example.h` to `include/local_config.h`.
3. Set your Wi-Fi credentials in `include/local_config.h`.
4. Build the firmware:

```sh
make build
```

5. Flash it:

```sh
make upload PORT=/dev/ttyUSB0
```

6. Watch logs:

```sh
make monitor PORT=/dev/ttyUSB0
```

7. Open the device IP in a browser, then scrape `/metrics` from Prometheus.

If Wi-Fi is not configured or station join fails, the ESP32 starts a fallback access point named `SCWeather-Setup`.

## Current parser behavior

The parser supports multiple frame families observed on the wire:

1. Labeled tokens such as:

```text
WD=270,WS=4.2,LUX=1234,RAIN=0.0,HUM=58.2,TEMP=21.7
```

2. Generic positional numeric frames with at least five values, interpreted as:

```text
wind_direction_deg, wind_speed_m_s, lux, rainfall_mm, humidity_pct[, temperature_c, battery_v]
```

The latest successfully parsed raw frame is preserved and exposed on `/api/state` and the control panel.

3. WS5 compact frames in the documented form:

```text
A4095B000C0000D0000E0000F0000G0000H0000I0000J0000K0000L0244M352N09821O00008*5B
```

Current WS5 mapping:

- `B` -> wind direction:
	- `0..15`: 16-point direction index (`22.5 * B` degrees)
	- otherwise: treated as direct degrees (for payloads like `B270`)
- `D` -> realtime wind speed (`D / 10` m/s)
- `I` -> minute rainfall (`I / 10` mm)
- `L` -> temperature (`L / 10` C)
- `M` -> humidity (`M / 10` %)
- `N` -> air pressure (`N / 10` hPa)
- `O` -> light raw channel (currently exposed as `lux`)

Additional parsed line types:

- `BH1750: <value>` -> `lux`
- APRS weather payload lines containing `_ddd/sss...` weather segment
- `BMP280: ...` -> temperature and pressure
- `SHT2X : ...` -> temperature and humidity

Known light behavior notes:

- If light hardware is missing or unavailable, WS5 may emit placeholders like `O.....` and/or `BH1750: no link`.
- In that case `lux` remains `null` by design instead of inventing a value.

Temperature is exposed as both Celsius and Fahrenheit in `/api/state` and the control panel.

The API also includes `recentParseErrors` as a rolling buffer of the last 5 parse-failed frames for troubleshooting.

The ESP32 activity LED pulses briefly whenever a serial frame is processed. Default pin is `GPIO2`, configurable with `WS5_ACTIVITY_LED_PIN`, `WS5_ACTIVITY_LED_PULSE_MS`, and `WS5_ACTIVITY_LED_ACTIVE_HIGH`.

`/api/state` includes both WS5 environmental temperature (`temperatureC`/`temperatureF`) and ESP32 internal die temperature (`esp32InternalTemperatureC`/`esp32InternalTemperatureF`) as separate fields.

The UART ingest path also exposes debugging state so you can distinguish between:

- no bytes arriving at all
- bytes arriving without newline termination
- a likely baud or framing mismatch causing non-printable byte counts to rise

Buffered serial data is flushed after a short idle timeout, not only on newline, so partially framed ASCII protocols still show up in the UI and `/api/state`.

## Dashboard and API

The root dashboard (`/`) currently shows:

- weather cards: wind direction, wind speed, lux, rainfall, humidity, WS5 temperature (C/F), WS5 pressure
- device panel: Wi-Fi mode/IP/RSSI, uptime, expanded heap view (free/min/total/max alloc/used/used%)
- ESP32 internal temperature (C/F), separate from WS5 ambient readings
- parser telemetry and recent parse errors

`/api/state` is the machine-readable source for all dashboard values.

## Prometheus metrics

Examples exposed at `/metrics`:

- `esp32_uptime_seconds`
- `esp32_heap_size_bytes`
- `esp32_free_heap_bytes`
- `esp32_min_free_heap_bytes`
- `esp32_max_alloc_heap_bytes`
- `esp32_used_heap_bytes`
- `esp32_used_heap_percent`
- `esp32_wifi_connected`
- `esp32_wifi_rssi_dbm`
- `esp32_internal_temperature_celsius`
- `esp32_internal_temperature_fahrenheit`
- `scweather_frames_received_total`
- `scweather_frames_parsed_total`
- `scweather_parse_errors_total`
- `scweather_frame_buffer_overflows_total`
- `scweather_serial_bytes_received_total`
- `scweather_serial_printable_bytes_received_total`
- `scweather_serial_non_printable_bytes_received_total`
- `scweather_serial_idle_flush_total`
- `scweather_wind_direction_degrees`
- `scweather_wind_speed_meters_per_second`
- `scweather_lux`
- `scweather_rainfall_millimeters`
- `scweather_humidity_percent`
- `scweather_temperature_celsius`
- `scweather_temperature_fahrenheit`
- `scweather_air_pressure_hpa`

## Useful commands

```sh
make serial-list
make build
make upload PORT=/dev/ttyUSB0
make monitor PORT=/dev/ttyUSB0
make clean
```

## Next refinement

Likely next improvements:

- optional checksum validation and checksum error counters for compact `A...*XX` frames
- optional per-source frame counters (BMP280/SHT2X/compact/APRS)
- richer light sensor diagnostics when BH1750 intermittently links/unlinks
