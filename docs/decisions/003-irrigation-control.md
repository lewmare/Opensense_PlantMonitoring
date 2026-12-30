# 003. Irrigation control

- **Status:** As implemented
- **Decision area:** Pump actuation

## Context

The firmware must support automatic watering from soil moisture, scheduled
watering, and an external radio trigger while operating with intermittent
Wi-Fi.

## Decision

Keep pump activation and duration enforcement on the ESP32. Support two
mutually exclusive automatic modes: moisture mode and schedule mode. A radio
command can request watering in either mode. Stop each pump run after the
configured duration (1–60 seconds, default five seconds). Suppress repeated
moisture-triggered runs for 60 seconds after a run.

Moisture percentage is mapped from configurable dry and wet ADC calibration
values. Invalid moisture ADC readings do not activate moisture-mode watering.
Schedule slots are minutes since midnight WIB; up to three slots are
supported, and the device receives the current time from the backend when an
upload succeeds.

## Consequences

- Basic irrigation decisions and pump shutoff do not depend on a live API
  request for each control cycle.
- Settings are managed centrally but are applied to the device after its next
  successful upload and retained in ESP32 Preferences.
- Schedule control depends on the device having received a valid server time.
- The cooldown applies to the moisture-trigger path; schedule and radio
  triggers are separate paths.
- An empty radio command filter accepts any received payload on the configured
  radio pipe as a watering request. The XOR byte transform is not
  authentication.

## Scope note

This record describes current firmware behavior; it does not establish that
these thresholds or timings were historically validated for every plant,
pump, or installation.
