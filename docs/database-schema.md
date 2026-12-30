# Database schema

The backend opens the SQLite database at `DB_PATH`. Without that variable it
uses `server/Backend/sensor.db`; the Docker image sets `/app/data/sensor.db`
inside the persistent `sensor-data` volume. The backend enables SQLite WAL
mode on startup.

The server creates the tables and performs additive compatibility migrations
when it starts. There is no separate migration command.

## `sensor_readings`

One row is inserted for every accepted `POST /api/data`.

| Column | Type | Constraints / meaning |
| --- | --- | --- |
| `id` | INTEGER | Primary key, auto-incrementing reading ID. |
| `temperature_c` | REAL | Air temperature in degrees Celsius; nullable when unavailable. |
| `pressure_hpa` | REAL | Air pressure in hPa; nullable when unavailable. |
| `altitude_m` | REAL | Estimated altitude in meters; nullable when unavailable. |
| `soil_moisture_percent` | INTEGER | Clamped soil-moisture percentage; nullable when unavailable. |
| `soil_moisture_adc` | INTEGER | Raw moisture ADC reading; nullable. |
| `soil_temperature_c` | REAL | Soil temperature in degrees Celsius; nullable when unavailable. |
| `pump_active` | INTEGER NOT NULL | 1 when the upload reports a pump run; otherwise 0. |
| `created_at` | TEXT NOT NULL | SQLite UTC timestamp, default `datetime('now')`. |
| `pump_reason` | INTEGER NOT NULL | Reason bitmask: 1 moisture, 2 schedule, 4 radio. Defaults to 0. |

Existing databases are upgraded on startup by adding `soil_moisture_adc` and
`pump_reason` if absent. `pump_reason` is added with a default of 0 for
historical rows.

The history API also returns `time_wib`, a query-time expression derived from
`created_at` by adding seven hours; `time_wib` is not a stored column.

## `settings`

Key/value table for the currently effective server configuration.

| Column | Type | Constraints / meaning |
| --- | --- | --- |
| `key` | TEXT | Primary key; setting name. |
| `value` | INTEGER NOT NULL | Integer setting value. |

Default rows inserted when absent:

| Key | Default | Meaning |
| --- | ---: | --- |
| `threshold` | 40 | Moisture-mode threshold in percent. |
| `schedule_mode` | 0 | 0 selects moisture mode; 1 selects schedule mode. |
| `duration_s` | 5 | Pump run duration in seconds. |
| `dry_adc` | 3000 | Raw moisture-sensor value representing dry soil. |
| `wet_adc` | 1200 | Raw moisture-sensor value representing wet soil. |
| `t1` | 420 | First scheduled time: minutes after midnight WIB; `-1` disables. |
| `t2` | 1020 | Second scheduled time: minutes after midnight WIB; `-1` disables. |
| `t3` | -1 | Third scheduled time; `-1` disables. |

`GET /api/settings` and the API response shape translate the integer
`schedule_mode` to `mode: "moisture"` or `"schedule"`.

## Data retention and backup

Automatic row retention is optional: set `RETENTION_DAYS` to a positive whole
number to delete rows older than that period on startup and after inserts.
`0`, the default, preserves all rows. The backend does not implement backup
rotation. Back up the SQLite database (and its WAL state consistently) before
moving or restoring it. In Docker, preserve the named volume when removing or
recreating containers.
