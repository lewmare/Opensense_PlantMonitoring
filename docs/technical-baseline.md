# Technical baseline

This document records the stack and operational characteristics visible in
the current source tree. It is not a guarantee of production capacity or
hardware qualification.

## Software

| Area | Baseline |
| --- | --- |
| ESP32 firmware | Arduino framework, PlatformIO `espressif32`, board `esp32doit-devkit-v1` |
| Firmware libraries | RF24 1.6.x, Adafruit BMP280 3.x, DallasTemperature 4.x, OneWire 2.3.x |
| Server runtime | Node.js; the backend container uses Node.js 22 |
| HTTP API | Express 5.x |
| Database | SQLite via `better-sqlite3` 12.x |
| Dashboard / proxy | Static HTML, CSS, JavaScript and Nginx Alpine |
| Container orchestration | Docker Compose |

Dependency ranges are defined in `firmware/refactoring/platformio.ini` and
`server/Backend/package.json`. Check those files before assuming an exact
resolved version.

## Runtime characteristics

- The firmware samples sensors on a nominal 15-second interval, uses a
  10-second Wi-Fi connection timeout and a 5-second HTTP timeout, and performs
  light sleep between loop iterations when the pump is not active.
- Sensor readings can be `null` when the associated sensor is unavailable or
  gives an invalid value.
- The moisture ADC input uses 12-bit resolution. A 16-sample average is mapped
  between configured dry and wet calibration values and clamped to 0–100%.
- Pump duration defaults to five seconds and is configurable from one to
  60 seconds. Moisture-triggered runs observe a 60-second cooldown.
- Backend JSON request bodies are limited to 10 KB. Read-history requests
  return at most 1,000 records.
- SQLite is set to write-ahead logging (WAL) mode by the backend.
- The current firmware HTTP client accepts an `http://` endpoint; HTTPS is not
  implemented in that client.

## Repository layout

- `server/Backend/`: Express service and its container build definition.
- `server/Frontend/`: dashboard and Nginx reverse-proxy configuration.
- `firmware/refactoring/`: modular PlatformIO firmware.
- `firmware/original/`: earlier monolithic firmware.
- `hardware/`: KiCad schematic and bill of materials.
- `docs/`: project, operational, and decision documentation.

## Baseline limitations to account for

- The HTTP API key is transmitted over plain HTTP when using the current
  firmware. Keep the service on a trusted network; do not expose it directly
  to the public internet without adding an appropriate secured transport and
  access controls.
- There is no authentication on dashboard read endpoints. The API key protects
  sensor uploads and setting updates only.
- Both local server startup and Docker Compose require `API_KEY`; there is no
  fallback key. Set the same value in the ESP32 firmware and deployment; see
  [Configuration](configuration.md).
- The repository includes both an earlier and a modular firmware tree. Use
  `firmware/refactoring` for the PlatformIO instructions in this documentation
  unless maintaining the older version intentionally.

## Related decisions

- [System architecture](decisions/001-system-architecture.md)
- [Database selection](decisions/002-database-selection.md)
- [Irrigation control](decisions/003-irrigation-control.md)
