const path = require('path');
const express = require('express');
const Database = require('better-sqlite3');

const PORT = process.env.PORT || 3000;
const API_KEY = process.env.API_KEY || 'secret123'; // must match the ESP32

// ---------- Database ----------
const db = new Database(process.env.DB_PATH || path.join(__dirname, 'sensor.db'));
db.pragma('journal_mode = WAL');
db.exec(`
  CREATE TABLE IF NOT EXISTS sensor_readings (
    id                    INTEGER PRIMARY KEY AUTOINCREMENT,
    temperature_c         REAL,
    pressure_hpa          REAL,
    altitude_m            REAL,
    soil_moisture_percent INTEGER,
    soil_temperature_c    REAL,
    pump_active           INTEGER NOT NULL,
    created_at            TEXT NOT NULL DEFAULT (datetime('now'))  -- UTC
  );
`);

// Values may be null if a sensor fails to read
const SENSOR_FIELDS = [
  'temperature_c',
  'pressure_hpa',
  'altitude_m',
  'soil_moisture_percent',
  'soil_temperature_c',
];

// pump_reason: 1 = dry soil, 2 = schedule, 4 = radio (can be combined as a bitmask)
const columns = db.prepare('PRAGMA table_info(sensor_readings)').all();
if (!columns.some((c) => c.name === 'pump_reason')) {
  db.exec('ALTER TABLE sensor_readings ADD COLUMN pump_reason INTEGER NOT NULL DEFAULT 0');
}

const insert = db.prepare(`
  INSERT INTO sensor_readings (${SENSOR_FIELDS.join(', ')}, pump_active, pump_reason)
  VALUES (${SENSOR_FIELDS.map((f) => '@' + f).join(', ')}, @pump_active, @pump_reason)
`);
const select = db.prepare(`
  SELECT *, datetime(created_at, '+7 hours') AS time_wib
  FROM sensor_readings ORDER BY id DESC LIMIT ?
`);

// Pump settings (schedule_mode: 0 = moisture, 1 = schedule)
db.exec(`
  CREATE TABLE IF NOT EXISTS settings (key TEXT PRIMARY KEY, value INTEGER NOT NULL);
  INSERT OR IGNORE INTO settings VALUES
    ('threshold', 60), ('schedule_mode', 0), ('duration_s', 5),
    -- minutes since 00:00 WIB (420 = 07:00), -1 = unused
    ('t1', 420), ('t2', 1020), ('t3', -1);
`);
const RANGES = { threshold: [0, 100], duration_s: [1, 60], t1: [-1, 1439], t2: [-1, 1439], t3: [-1, 1439] };
const saveSetting = db.prepare('UPDATE settings SET value = ? WHERE key = ?');

function getSettings() {
  const s = Object.fromEntries(
    db.prepare('SELECT key, value FROM settings').all().map((r) => [r.key, r.value])
  );
  return {
    mode: s.schedule_mode ? 'schedule' : 'moisture',
    threshold: s.threshold,
    t1: s.t1,
    t2: s.t2,
    t3: s.t3,
    duration_s: s.duration_s,
  };
}

// ---------- Server ----------
const app = express();
app.use(express.json({ limit: '10kb' }));

// Receive data from ESP32
app.post('/api/data', (req, res) => {
  if (req.get('x-api-key') !== API_KEY) {
    return res.status(401).json({ error: 'Invalid API key' });
  }

  const body = req.body ?? {};
  const sensorValid = SENSOR_FIELDS.every(
    (f) => body[f] === null || Number.isFinite(body[f])
  );
  if (!sensorValid || typeof body.pump_active !== 'boolean') {
    return res.status(400).json({ error: 'Invalid data' });
  }

  const reason = body.pump_reason;
  const row = {
    pump_active: body.pump_active ? 1 : 0,
    pump_reason: Number.isInteger(reason) && reason >= 0 && reason <= 7 ? reason : 0,
  };
  for (const f of SENSOR_FIELDS) row[f] = body[f];

  const result = insert.run(row);
  console.log('Incoming data:', row);
  res.status(201).json({
    ok: true,
    id: result.lastInsertRowid,
    ...getSettings(),
    // seconds since 00:00 WIB (UTC+7), used by ESP32 as clock
    now_s: Math.floor(Date.now() / 1000 + 7 * 3600) % 86400,
  });
});

// View and update pump settings
app.get('/api/settings', (req, res) => res.json(getSettings()));

app.put('/api/settings', (req, res) => {
  if (req.get('x-api-key') !== API_KEY) {
    return res.status(401).json({ error: 'Invalid API key' });
  }
  const body = req.body ?? {};
  if (body.mode !== undefined && !['moisture', 'schedule'].includes(body.mode)) {
    return res.status(400).json({ error: 'Mode must be moisture or schedule' });
  }
  for (const [key, [min, max]] of Object.entries(RANGES)) {
    const v = body[key];
    if (v !== undefined && (!Number.isInteger(v) || v < min || v > max)) {
      return res.status(400).json({ error: `${key} must be a whole number from ${min} to ${max}` });
    }
  }
  if (body.mode !== undefined) saveSetting.run(body.mode === 'schedule' ? 1 : 0, 'schedule_mode');
  for (const key of Object.keys(RANGES)) {
    if (body[key] !== undefined) saveSetting.run(body[key], key);
  }
  res.json(getSettings());
});

// Most recent watering event
const lastPump = db.prepare(
  'SELECT id, pump_reason, created_at FROM sensor_readings WHERE pump_active = 1 ORDER BY id DESC LIMIT 1'
);
app.get('/api/pump-event', (req, res) => res.json(lastPump.get() ?? null));

// View latest readings: /api/data?limit=20
app.get('/api/data', (req, res) => {
  const limit = Math.min(Math.max(parseInt(req.query.limit, 10) || 50, 1), 1000);
  res.json(select.all(limit));
});

app.listen(PORT, '0.0.0.0', () => {
  console.log(`Server running on port ${PORT}`);
});