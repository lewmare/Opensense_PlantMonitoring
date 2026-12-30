# Troubleshooting

## Dashboard cannot reach the server

- Confirm the backend is running and listening on its configured port.
- With Docker Compose, check that both `backend` and `frontend` services are
  running and open the host port set by `PORT` (3000 by default).
- Test the backend route from a machine that can reach it, for example
  `GET /api/settings`.
- Check the Nginx container logs if the dashboard loads but `/api/*` calls
  fail.

The dashboard checks readings every five seconds and displays a connection
message when its requests fail.

## No readings or stale readings

- Check ESP32 serial output at 115200 baud.
- Verify that the configured server URL is reachable from the ESP32's Wi-Fi
  network and ends in `/api/data`.
- Confirm the ESP32 and backend use the same `API_KEY`.
- The firmware requires `http://` and reports when the endpoint, API key,
  Wi-Fi SSID, or server connection is not configured.
- The dashboard marks the latest reading stale when it is more than one
  minute old.
- If upload fails, verify server logs and check that SQLite's parent directory
  is writable and the Docker volume is mounted.

## API returns 401 or 400

- `401`: check the `x-api-key` header and ensure the backend and ESP32
  configurations match.
- `400` from `POST /api/data`: verify the required sensor fields are numbers
  or `null`, `pump_active` is boolean, and ADC is null or an integer from 0
  through 4095.
- `400` from `PUT /api/settings`: check each integer range, the mode spelling,
  and that dry and wet ADC calibration values differ.

## Sensor values are absent or implausible

- **BMP280:** Confirm power, I²C wiring, and that the module responds at
  address `0x76`. The firmware reports `BMP280 sensor not detected!` when
  initialization fails.
- **DS18B20:** Check the data wiring and 4.7 kΩ pull-up. A disconnected sensor
  is uploaded as unavailable.
- **Moisture sensor:** Check GPIO 34 and the sensor power/wiring. ADC readings
  below 200 or above 3900 are treated as invalid. Use the dashboard
  calibration controls with real dry and wet readings; the two ADC values
  must differ.

## Pump does not run

- In moisture mode, confirm valid soil readings and that measured moisture is
  below the configured threshold. A recently completed moisture-triggered
  run may still be within its 60-second cooldown.
- In schedule mode, check the selected mode, enabled time slots, and WIB
  schedule clock. The firmware only synchronizes its clock from a successful
  server response and triggers within two minutes after a configured time.
- Radio triggers require a detected nRF24L01 and a received payload. If
  `kRadioCommand` is non-empty, the payload must match it.
- Check relay wiring and polarity against `kRelayActiveHigh`, GPIO 15, and the
  actual relay module. Observe electrical safety precautions when testing a
  pump.

The dashboard's pump indicator is based on the most recent uploaded pump
event; it does not display live relay state.

## Settings do not take effect on the ESP32

- The dashboard persists the setting on the backend, but the device receives
  it only after its next successful sensor upload.
- Check that the device and server are using the same API key and that
  `POST /api/data` succeeds.
- Calibration must be within 200–3900 and dry and wet values must differ.
- The firmware stores changed settings in ESP32 Preferences. Rebooting should
  preserve previously applied values.

## Radio or firmware build issues

- If radio startup reports `nRF24L01 not detected!`, check module supply,
  SPI wiring, CE/CSN pins and the IRQ wiring.
- Resolve PlatformIO dependency or board errors from the project directory
  `firmware/refactoring`; verify that PlatformIO is using
  `esp32doit-devkit-v1`.
- Do not share full serial logs if they contain Wi-Fi SSIDs, private network
  details, or credentials.
