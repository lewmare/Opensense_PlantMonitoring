# System architecture

## Overview

Plant Monitoring uses an ESP32 to read environmental and soil sensors, control a
water-pump relay, and periodically report readings to a Node.js service. A
browser dashboard displays recent readings and lets an operator update pump
settings. SQLite stores readings and settings on the server.

```text
BMP280 ─┐
DS18B20 ├──> ESP32 firmware ── HTTP + API key ──> Express API ──> SQLite
Moisture┘          │                                  ▲
                   ├── relay -> pump                  │ /api/* proxy
                   └── nRF24L01 radio                 │
                                                Nginx frontend
                                                      ▲
                                                   Browser
```

The current modular firmware is in `firmware/refactoring`; an earlier
monolithic implementation remains in `firmware/original`.

## Components and responsibilities

- **ESP32 firmware:** Samples the BMP280, DS18B20, and analog soil-moisture
  sensor; applies moisture or schedule control; drives the relay; accepts
  nRF24L01 radio commands; sends readings to the server. It is implemented
  with Arduino on PlatformIO.
- **Backend:** Express routes validate incoming measurements, persist them and
  pump settings in SQLite, and return settings to the ESP32 and dashboard.
- **Frontend:** `server/Frontend/index.html` fetches readings and settings from
  same-origin `/api` endpoints. Nginx proxies those requests to the backend.
- **Database:** SQLite stores historical readings and the current key/value
  settings. Docker Compose stores the database in a named volume.

## Data and control flows

1. The firmware reads sensors at startup and then approximately every
   15 seconds. Missing or invalid sensor measurements are represented as
   `null` in uploads.
2. In moisture mode, a valid moisture reading below the configured threshold
   can start the pump. In schedule mode, the firmware checks up to three
   configured times. A radio command can also activate the pump in either
   mode.
3. When a pump run ends, the firmware sends a JSON `POST /api/data` request
   over Wi-Fi with the configured API key. The server records the reading and
   returns the current settings and seconds since midnight in WIB (UTC+7).
4. The firmware applies settings in that response and stores changed settings
   in ESP32 Preferences. The dashboard polls readings and the latest pump
   event every five seconds.
5. Dashboard setting updates are sent to `PUT /api/settings`; the backend
   persists valid changes in SQLite. The ESP32 receives them on its next
   successful data upload.

`pump_active` in an uploaded reading represents whether a pump run occurred
since the previous successful upload; it is an event indicator, not a live
relay-state measurement.

## Deployment shape

In the provided Docker Compose deployment, Nginx serves the dashboard on the
configured host port and proxies `/api/` to the backend container. The backend
is not published as a host port by the Compose file. The database is stored in
the `sensor-data` named volume.

For local development, the backend can run directly under Node.js and the
static frontend can be served separately. Configure a reverse proxy or
otherwise make the dashboard's `/api` requests reach the backend.

## Related documentation

- [Installation](installation.md)
- [Configuration](configuration.md)
- [API documentation](api-documentation.md)
- [Database schema](database-schema.md)
- [Firmware documentation](firmware-documentation.md)
- [Architecture decision record](decisions/001-system-architecture.md)
