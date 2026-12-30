# Firmware documentation

## Project and build target

Use the modular PlatformIO project in `firmware/refactoring`. It targets the
ESP32 DOIT DevKit V1 with the Arduino framework. The earlier
`firmware/original` project keeps a monolithic implementation; avoid editing
both unless intentionally maintaining both variants.

Build, upload and monitor from the modular project directory:

```sh
pio run
pio run --target upload
pio device monitor
```

The serial monitor is configured for 115200 baud.

## Source modules

| File | Responsibility |
| --- | --- |
| `src/main.cpp` | Initializes peripherals and coordinates sensor reads, control checks, uploads, and light sleep. |
| `src/sensors.cpp` | Initializes BMP280 and DS18B20, samples moisture ADC, maps calibration to percentage, and checks moisture-triggered watering. |
| `src/pump.cpp` | Sets relay output, tracks pump runs/reasons, and stops the pump after the configured duration. |
| `src/settings.cpp` | Applies server settings and WIB clock values; persists settings in ESP32 Preferences; evaluates schedule slots. |
| `src/server.cpp` | Connects to Wi-Fi, builds the JSON sensor payload, posts readings, and applies the response. |
| `src/radio.cpp` | Receives nRF24L01 packets, optionally filters the command, and sends a watering status response. |
| `include/config.h` | Hardware pins, radio parameters, timing, and default moisture calibration/control values. |
| `include/app_state.h` | Shared runtime state and pump-reason bit definitions. |
| `include/secrets.example.h` | Template shape for private Wi-Fi and server credentials. |

## Sensor behavior

- **BMP280:** Initialized at I²C address `0x76`. Reads air temperature,
  pressure and estimated altitude. A missing device or invalid reading is
  reported as unavailable.
- **DS18B20:** OneWire data pin GPIO 32. The firmware uses the first detected
  device and 11-bit resolution. A 4.7 kΩ pull-up is noted in startup
  diagnostics.
- **Soil moisture:** Analog input GPIO 34, 12-bit ADC. Each reported value is
  an average of 16 readings. Values outside 200–3900 are considered invalid.
  Calibration maps dry ADC to 0% and wet ADC to 100%; the output is clamped
  to 0–100%.

Invalid soil-moisture values do not trigger moisture-mode watering. Other
sensor fields are uploaded as `null` where not available.

## Pump control

The relay is on GPIO 15 and is configured active-high by default. The pump
turns off after the configured duration, even if a trigger remains active.
Moisture-triggered watering is suppressed for 60 seconds after a run. That
cooldown check is specific to the moisture-trigger path.

Reasons are combined as a bitmask: 1 for low soil moisture, 2 for schedule,
and 4 for radio. Moisture and schedule modes are mutually exclusive for
automatic control, but radio activation is checked in either mode.

## Schedule clock

The firmware does not use a battery-backed clock or standalone NTP in the
current implementation. After a successful server response containing
`now_s`, it tracks elapsed time locally and checks up to three schedule
slots. Slots are minutes since midnight WIB; `-1` disables a slot. A schedule
trigger is accepted within the two-minute window after its target time.

## Radio

The nRF24L01 uses CE GPIO 17, CSN GPIO 16, IRQ GPIO 33, address `NODE1`,
channel 108 and 1 Mbps data rate. Incoming payload bytes are XORed with the
configured key. When `kRadioCommand` is empty, every received payload on the
configured pipe can request watering. This is not a secure or authenticated
radio protocol; use a command filter and a trusted radio environment where
appropriate.

## Private configuration and security

Configure `secrets.h` locally with Wi-Fi credentials, the backend endpoint
ending in `/api/data`, and the same API key configured on the backend. Do not
publish these values. The code only accepts an `http://` endpoint, so the API
key and readings are not encrypted in transit.

Refer to [Configuration](configuration.md) for all defaults and
[Troubleshooting](troubleshooting.md) for serial diagnostics.
