# 001. System architecture

- **Status:** As implemented
- **Decision area:** Firmware, API, dashboard, deployment

## Context

The project needs local sensor acquisition and irrigation control, historical
storage, and a browser interface for viewing readings and changing settings.

## Decision

Use an ESP32 running Arduino firmware for device-side sensing and pump
control, an Express service for the JSON API, SQLite for readings and
configuration, and a static dashboard served by Nginx. In the provided
Compose deployment, Nginx proxies `/api/` requests to the backend and a named
volume persists the database.

## Consequences

- The device can make local moisture and schedule decisions without requiring
  a server round trip for every pump decision.
- The ESP32 synchronizes its schedule clock and receives updated settings
  through successful data uploads.
- The browser and device use a shared HTTP API, while the SQLite database
  remains on the server.
- The current device client supports plain HTTP only. The API key is
  therefore not protected by transport encryption; deployment should remain
  on a trusted network until secure transport is added.
- The repository contains both a modular firmware tree and an earlier
  monolithic implementation. The modular tree is the documented build target.

## Scope note

This record describes the architecture visible in the repository; it does not
assert that this was the original historical design rationale.
