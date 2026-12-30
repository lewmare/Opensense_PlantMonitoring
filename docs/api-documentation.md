# API documentation

The Express API is served on port 3000 by default. In the Compose deployment,
requests to `/api/*` go through Nginx to the backend. JSON request bodies are
limited to 10 KB.

## Authentication

`POST /api/data` and `PUT /api/settings` require the `x-api-key` request
header. Its value must match the backend `API_KEY`. The read endpoints do not
require a key.

## `POST /api/data`

Accept an ESP32 sensor reading, store it and return current settings.

**Request headers**

```http
Content-Type: application/json
x-api-key: <configured API_KEY>
```

**Request body**

```json
{
  "temperature_c": 23.4,
  "pressure_hpa": 1008.2,
  "altitude_m": 40.1,
  "soil_moisture_percent": 52,
  "soil_moisture_adc": 1940,
  "soil_temperature_c": 21.8,
  "pump_active": false,
  "pump_reason": 0
}
```

All five sensor fields (`temperature_c`, `pressure_hpa`, `altitude_m`,
`soil_moisture_percent`, `soil_temperature_c`) must be finite JSON numbers or
`null`. `pump_active` must be a boolean. `soil_moisture_percent`, when present,
must be a whole number from 0 to 100 or `null`. `soil_moisture_adc` is optional
and, when present, must be an integer from 200 to 3900 or `null`. `pump_reason` is
stored as a bitmask when it is an integer from 0 to 7; other values are
normalized to 0.

Pump-reason bits are:

| Bit | Meaning |
| --- | --- |
| 1 | Dry soil / moisture control |
| 2 | Scheduled watering |
| 4 | Radio command |

Bits can be combined. In firmware uploads, `pump_active` and `pump_reason`
describe a pump run since the previous successful upload rather than the
instantaneous relay state.

**Success:** `201 Created`

```json
{
  "ok": true,
  "id": 123,
  "mode": "moisture",
  "threshold": 40,
  "t1": 420,
  "t2": 1020,
  "t3": -1,
  "duration_s": 5,
  "dry_adc": 3000,
  "wet_adc": 1200,
  "now_s": 43200
}
```

`id` is the inserted reading ID. The remaining fields are the persisted
settings; `now_s` is the server's seconds since midnight WIB.

**Errors**

- `401 Unauthorized`: absent or invalid API key.
- `400 Bad Request`: invalid or missing required sensor values or invalid
  `pump_active`.
- Invalid `soil_moisture_adc`: `400 Bad Request` with a field-specific error.

## `GET /api/settings`

Return the current persisted pump configuration. No authentication is
required.

```json
{
  "mode": "moisture",
  "threshold": 40,
  "t1": 420,
  "t2": 1020,
  "t3": -1,
  "duration_s": 5,
  "dry_adc": 3000,
  "wet_adc": 1200
}
```

## `PUT /api/settings`

Update one or more settings. Requires the API key. Omitted values remain
unchanged.

```http
Content-Type: application/json
x-api-key: <configured API_KEY>
```

```json
{
  "mode": "schedule",
  "t1": 420,
  "t2": 1020,
  "t3": -1,
  "duration_s": 5
}
```

Validation:

| Field | Accepted value |
| --- | --- |
| `mode` | `moisture` or `schedule` |
| `threshold` | Integer 0–100 |
| `duration_s` | Integer 1–60 |
| `dry_adc`, `wet_adc` | Integer 200–3900; `dry_adc` must be greater than `wet_adc` |
| `t1`, `t2`, `t3` | Integer -1–1439; `-1` disables the slot |

**Success:** `200 OK`, returning the complete settings object as shown for
`GET /api/settings`.

**Errors:** `401 Unauthorized` for an invalid API key, or `400 Bad Request`
with an `error` message when a mode, range, or calibration constraint is
invalid.

## `GET /api/pump-event`

Return the most recent stored reading with `pump_active = 1`, or JSON `null`
if no such reading exists. No authentication is required.

```json
{
  "id": 123,
  "pump_reason": 2,
  "created_at": "2026-12-30 12:00:00"
}
```

`created_at` is stored in UTC. The dashboard interprets it as UTC and formats
it in the browser's locale/time zone.

## `GET /api/data`

Return recent readings ordered newest first by ID:

```http
GET /api/data?limit=50
```

`limit` defaults to 50. The backend clamps it to 1–1000; an absent or
non-numeric value falls back to 50. Each result includes the stored columns,
`created_at` in UTC, and `time_wib` calculated by adding seven hours.

## Related documentation

- [Database schema](database-schema.md)
- [Configuration](configuration.md)
