# Installation

## Requirements

For local server development:

- Node.js and npm (Node.js 22 matches the backend container baseline).
- A network-accessible ESP32 if validating the full sensor-to-server flow.

For container deployment:

- Docker Engine and the Docker Compose plugin.

For firmware development:

- PlatformIO Core or the PlatformIO VS Code extension.
- An ESP32 DOIT DevKit V1 and the connected sensors / relay hardware.
- Wi-Fi access to the server and a configured API key.

## Run the backend locally

1. From the repository root, install the backend dependencies:

   ```sh
   cd server/Backend
   npm install
   ```

2. Set `API_KEY` to a non-default secret and optionally set `PORT` and
   `DB_PATH`. For example, in a shell:

   ```sh
   API_KEY='replace-with-a-private-key' PORT=3000 npm start
   ```

   Do not commit credentials or paste them into logs or issue reports. If
   `DB_PATH` is unset, the server creates `server/Backend/sensor.db`.

3. The service listens on `0.0.0.0` and defaults to port 3000. Confirm the
   process starts with `Server running on port ...`.

## Run with Docker Compose

1. From `server/`, provide an explicit `API_KEY` (and optionally `PORT`) in
   your environment or an untracked `.env` file.
2. Start the stack:

   ```sh
   docker compose up --build -d
   ```

3. Open `http://localhost:3000` unless a different `PORT` was configured.
   The frontend container serves the dashboard and proxies `/api/*` to the
   backend.
4. The SQLite database is kept in the Compose `sensor-data` named volume.
   Preserve that volume when upgrading if historical data must remain.
5. Stop the services with:

   ```sh
   docker compose down
   ```

   This does not remove the named volume. Do not add `--volumes` unless
   intentionally deleting persisted database data.

## Build and upload firmware

1. Open `firmware/refactoring` as the PlatformIO project.
2. Configure the private device settings described in
   [Configuration](configuration.md), including Wi-Fi, endpoint and API key.
3. Build and upload using PlatformIO:

   ```sh
   pio run
   pio run --target upload
   pio device monitor
   ```

   The configured serial monitor speed is 115200 baud. Select or configure the
   correct serial port if PlatformIO does not detect it.

4. Verify startup messages for sensor detection, radio initialization, Wi-Fi
   connectivity and successful HTTP responses.

## Hardware references

The project hardware files are the [KiCad schematic](../hardware/schematics/SimpleBoard.kicad_sch)
and [bill of materials](../hardware/bill-of-materials/PlantMonitoring_BOM.xlsx).
Check the actual board revision and component ratings before wiring or
powering a pump.
