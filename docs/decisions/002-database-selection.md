# 002. Database selection

- **Status:** As implemented
- **Decision area:** Persistence

## Context

The service needs to store periodic sensor readings and a small set of pump
configuration values. The current backend is a single Node.js process and the
provided container deployment attaches persistent storage to that service.

## Decision

Use SQLite through `better-sqlite3`. Store sensor history in
`sensor_readings` and current settings in the integer key/value table
`settings`. Enable write-ahead logging at backend startup. In Docker, keep the
database file under `/app/data` backed by the `sensor-data` named volume.

## Consequences

- No separate database service or database credentials are required.
- The database is a file and must be preserved and backed up as persistent
  state, especially when containers are recreated.
- The backend creates its schema and adds missing reading columns at startup;
  there is no dedicated migration runner.
- The current implementation does not define a retention policy, backup
  rotation, or horizontal multi-writer strategy.

## Scope note

This record documents the selection reflected by the current code and
deployment files. It does not claim that the repository contains an original
database evaluation or a historical approval record.
