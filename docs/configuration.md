# Configuration

## Backend

The backend reads these environment variables:

| Variable | Default | Purpose |
| --- | --- | --- |
| `PORT` | `3000` | TCP port used by the Express service. |
| `API_KEY` | Required; no default | Shared key required for `POST /api/data` and `PUT /api/settings`. |
| `DB_PATH` | `server/Backend/sensor.db` when started directly | SQLite database file path. |
| `RETENTION_DAYS` | `0` | Delete readings older than this many days; `0` disables deletion. |

The Docker image sets `DB_PATH=/app/data/sensor.db`. Compose persists that
directory in the `sensor-data` volume and requires `API_KEY` in the Compose
environment. Set `API_KEY` explicitly and use the same value in the ESP32
configuration. Set `RETENTION_DAYS` to a positive whole number to periodically
delete readings older than that period; `0` disables automatic retention.

Keep local secrets in an untracked environment file or deployment secret
manager. Do not publish `.env` files, API keys, or Wi-Fi credentials.

## ESP32 credentials and endpoint

In `firmware/refactoring/include`, create or update the private `secrets.h`
using the shape in `secrets.example.h`:

- `kWifiSsid` and `kWifiPassword`: Wi-Fi network credentials.
- `kServerEndpoint`: full backend URL ending in `/api/data`, for example
  `http://192.168.1.10:3000/api/data` when the backend is reachable directly.
- `kApiKeyHeader`: keep it as `X-API-Key` to match the server.
- `kApiKey`: the same value as backend `API_KEY`.

The firmware currently requires an `http://` endpoint. If using the Compose
stack, use the machine's reachable LAN address and the published frontend
port; Nginx proxies `/api/data` to the backend. A container-internal hostname
such as `backend` will not resolve from the ESP32.

## Firmware defaults and wiring constants

The current defaults in `firmware/refactoring/include/config.h` include:

| Setting | Default |
| --- | --- |
| Pump relay GPIO | 15; active-high |
| Soil moisture ADC GPIO | 34 |
| DS18B20 data GPIO | 32 |
| nRF24L01 IRQ / CE / CSN | 33 / 17 / 16 |
| nRF24L01 address / channel | `NODE1` / 108 |
| Moisture calibration dry / wet | ADC 3000 / 1200 |
| Valid moisture ADC range | 200–3900 |
| Moisture threshold | 40% |
| Pump duration | 5 seconds |
| Moisture-trigger cooldown | 60 seconds |
| Sensor interval | 15 seconds |

Confirm these values against the actual board wiring and relay module. The
relay polarity is configurable in code with `kRelayActiveHigh`; do not change
it without verifying the relay's electrical behavior.

The optional `kRadioCommand` is empty by default, which means every received
radio packet accepted by the configured radio pipe can trigger watering. Set
it to the expected command string to filter received packets. The XOR key in
the firmware is obfuscation, not cryptographic authentication.

## Dashboard pump settings

The dashboard offers:

- **Mode:** `moisture` or `schedule`.
- **Threshold:** integer percentage from 0 to 100; used in moisture mode.
- **Time 1–3:** schedule slots represented by minutes since midnight WIB.
  `-1` disables a slot. The browser presents these values as local clock times;
  the backend and firmware use WIB (UTC+7).
- **Run duration:** integer seconds from 1 to 60.
- **Dry / wet ADC:** integers from 200 to 3900 and must differ.
- **API key:** required when saving settings.

Values saved in the web UI are stored by the backend immediately. The ESP32
applies them after its next successful data upload and persists updated values
in its Preferences storage.

## Time behavior

The backend returns `now_s` as seconds since midnight WIB (0–86399). The
firmware uses this server-provided value as its schedule clock and advances it
using elapsed `millis()` time. It does not configure a separate network time
service in the current code.
