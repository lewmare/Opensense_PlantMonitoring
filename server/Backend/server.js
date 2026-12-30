const crypto = require('crypto');
const fs = require('fs');
const path = require('path');
const express = require('express');
const Database = require('better-sqlite3');

const PORT = Number.parseInt(process.env.PORT || '3000', 10);
const API_KEY = process.env.API_KEY;

if (!Number.isInteger(PORT) || PORT < 1 || PORT > 65535) {
  throw new Error('PORT must be a whole number from 1 to 65535');
}
if (!API_KEY) {
  throw new Error('API_KEY is required');
}

const dbPath = process.env.DB_PATH || path.join(__dirname, 'sensor.db');
fs.mkdirSync(path.dirname(dbPath), { recursive: true });

const db = new Database(dbPath);
db.pragma('journal_mode = WAL');
db.pragma('busy_timeout = 5000');

// ---------- Database ----------
db.exec(`
  CREATE TABLE IF NOT EXISTS sensor_readings (
    id                    INTEGER PRIMARY KEY AUTOINCREMENT,
    temperature_c         REAL,
    pressure_hpa          REAL,
    altitude_m            REAL,
    soil_moisture_percent INTEGER,
    soil_moisture_adc     INTEGER,
    soil_temperature_c    REAL,
    pump_active           INTEGER NOT NULL,
    pump_reason           INTEGER NOT NULL DEFAULT 0,
    created_at            TEXT NOT NULL DEFAULT (datetime('now'))
  );

  CREATE TABLE IF NOT EXISTS settings (
    key   TEXT PRIMARY KEY,
    value INTEGER NOT NULL
  );

  INSERT OR IGNORE INTO settings VALUES
    ('threshold', 40),
    ('schedule_mode', 0),
    ('duration_s', 5),
    ('dry_adc', 3000),
    ('wet_adc', 1200),
    ('t1', 420),
    ('t2', 1020),
    ('t3', -1);

  CREATE INDEX IF NOT EXISTS idx_sensor_readings_created_at
    ON sensor_readings(created_at);
  CREATE INDEX IF NOT EXISTS idx_sensor_readings_pump_active
    ON sensor_readings(pump_active, id DESC);
`);

const readingColumns = db.prepare('PRAGMA table_info(sensor_readings)').all();
if (!readingColumns.some((column) => column.name === 'soil_moisture_adc')) {
  db.exec('ALTER TABLE sensor_readings ADD COLUMN soil_moisture_adc INTEGER');
}
if (!readingColumns.some((column) => column.name === 'pump_reason')) {
  db.exec('ALTER TABLE sensor_readings ADD COLUMN pump_reason INTEGER NOT NULL DEFAULT 0');
}

const SENSOR_FIELDS = [
  'temperature_c',
  'pressure_hpa',
  'altitude_m',
  'soil_moisture_percent',
  'soil_temperature_c',
];

const insert = db.prepare(`
  INSERT INTO sensor_readings (
    ${SENSOR_FIELDS.join(', ')}, soil_moisture_adc, pump_active, pump_reason
  )
  VALUES (
    ${SENSOR_FIELDS.map((field) => '@' + field).join(', ')},
    @soil_moisture_adc, @pump_active, @pump_reason
  )
`);
const select = db.prepare(`
  SELECT *, datetime(created_at, '+7 hours') AS time_wib
  FROM sensor_readings
  ORDER BY id DESC
  LIMIT ?
`);

const RANGES = {
  threshold: [0, 100],
  duration_s: [1, 60],
  dry_adc: [200, 3900],
  wet_adc: [200, 3900],
  t1: [-1, 1439],
  t2: [-1, 1439],
  t3: [-1, 1439],
};
const saveSetting = db.prepare('UPDATE settings SET value = ? WHERE key = ?');

function getSettings() {
  const settings = Object.fromEntries(
    db.prepare('SELECT key, value FROM settings').all()
      .map((row) => [row.key, row.value]),
  );

  return {
    mode: settings.schedule_mode ? 'schedule' : 'moisture',
    threshold: settings.threshold,
    t1: settings.t1,
    t2: settings.t2,
    t3: settings.t3,
    duration_s: settings.duration_s,
    dry_adc: settings.dry_adc,
    wet_adc: settings.wet_adc,
  };
}

function apiKeyMatches(headerValue) {
  if (typeof headerValue !== 'string') return false;

  const supplied = Buffer.from(headerValue);
  const expected = Buffer.from(API_KEY);
  return supplied.length === expected.length && crypto.timingSafeEqual(supplied, expected);
}

function requireApiKey(req, res, next) {
  if (!apiKeyMatches(req.get('x-api-key'))) {
    return res.status(401).json({ error: 'Invalid API key' });
  }
  return next();
}

const retentionDaysText = process.env.RETENTION_DAYS || '0';
if (!/^\d+$/.test(retentionDaysText)) {
  throw new Error('RETENTION_DAYS must be a non-negative whole number');
}
const retentionDays = Number.parseInt(retentionDaysText, 10);
if (retentionDays > 0) {
  db.prepare(`
    DELETE FROM sensor_readings
    WHERE created_at < datetime('now', ?)
  `).run(`-${retentionDays} days`);
}

// ---------- HTTP server ----------
const app = express();
app.disable('x-powered-by');
app.use(express.json({ limit: '10kb' }));

app.get('/healthz', (_req, res) => {
  try {
    db.prepare('SELECT 1').get();
    res.json({ ok: true });
  } catch {
    res.status(503).json({ ok: false });
  }
});

app.post('/api/data', requireApiKey, (req, res) => {
  const body = req.body ?? {};
  const sensorValid = SENSOR_FIELDS.every(
    (field) => body[field] === null || (typeof body[field] === 'number' && Number.isFinite(body[field])),
  );

  if (!sensorValid || typeof body.pump_active !== 'boolean') {
    return res.status(400).json({ error: 'Invalid data' });
  }

  if (body.soil_moisture_percent !== null &&
      (!Number.isInteger(body.soil_moisture_percent) ||
       body.soil_moisture_percent < 0 ||
       body.soil_moisture_percent > 100)) {
    return res.status(400).json({
      error: 'soil_moisture_percent must be a whole number from 0 to 100 or null',
    });
  }

  const moistureAdc = body.soil_moisture_adc;
  if (moistureAdc !== undefined && moistureAdc !== null &&
      (!Number.isInteger(moistureAdc) || moistureAdc < 200 || moistureAdc > 3900)) {
    return res.status(400).json({
      error: 'soil_moisture_adc must be an integer from 200 to 3900 or null',
    });
  }

  const reason = body.pump_reason;
  const row = {
    pump_active: body.pump_active ? 1 : 0,
    pump_reason: Number.isInteger(reason) && reason >= 0 && reason <= 7 ? reason : 0,
    soil_moisture_adc: moistureAdc ?? null,
  };
  for (const field of SENSOR_FIELDS) row[field] = body[field];

  const insertTransaction = db.transaction(() => insert.run(row));
  const result = insertTransaction();

  if (Number.isInteger(retentionDays) && retentionDays > 0) {
    db.prepare("DELETE FROM sensor_readings WHERE created_at < datetime('now', ?)").run(`-${retentionDays} days`);
  }

  res.status(201).json({
    ok: true,
    id: result.lastInsertRowid,
    ...getSettings(),
    now_s: (Math.floor(Date.now() / 1000) + 7 * 3600) % 86400,
  });
});

app.get('/api/settings', (_req, res) => res.json(getSettings()));

app.put('/api/settings', requireApiKey, (req, res) => {
  const body = req.body ?? {};

  if (body.mode !== undefined && !['moisture', 'schedule'].includes(body.mode)) {
    return res.status(400).json({ error: 'Mode must be moisture or schedule' });
  }

  for (const [key, [minimum, maximum]] of Object.entries(RANGES)) {
    const value = body[key];
    if (value !== undefined &&
        (!Number.isInteger(value) || value < minimum || value > maximum)) {
      return res.status(400).json({
        error: `${key} must be a whole number from ${minimum} to ${maximum}`,
      });
    }
  }

  const current = Object.fromEntries(
    db.prepare('SELECT key, value FROM settings').all()
      .map((row) => [row.key, row.value]),
  );
  const dryAdc = body.dry_adc ?? current.dry_adc;
  const wetAdc = body.wet_adc ?? current.wet_adc;

  if (dryAdc === wetAdc) {
    return res.status(400).json({ error: 'dry_adc and wet_adc must be different' });
  }
  if (dryAdc <= wetAdc) {
    return res.status(400).json({
      error: 'dry_adc must be greater than wet_adc for this moisture sensor polarity',
    });
  }

  const updateTransaction = db.transaction(() => {
    if (body.mode !== undefined) {
      saveSetting.run(body.mode === 'schedule' ? 1 : 0, 'schedule_mode');
    }
    for (const key of Object.keys(RANGES)) {
      if (body[key] !== undefined) saveSetting.run(body[key], key);
    }
  });
  updateTransaction();

  res.json(getSettings());
});

const lastPump = db.prepare(`
  SELECT id, pump_reason, created_at
  FROM sensor_readings
  WHERE pump_active = 1
  ORDER BY id DESC
  LIMIT 1
`);
app.get('/api/pump-event', (_req, res) => {
  res.json(lastPump.get() ?? null);
});

app.get('/api/data', (req, res) => {
  const rawLimit = req.query.limit;
  const parsedLimit = typeof rawLimit === 'string' && /^\d+$/.test(rawLimit)
    ? Number.parseInt(rawLimit, 10)
    : 50;
  const limit = Math.min(Math.max(parsedLimit, 1), 1000);
  res.json(select.all(limit));
});

app.use((error, _req, res, _next) => {
  if (error instanceof SyntaxError && 'body' in error) {
    return res.status(400).json({ error: 'Invalid JSON body' });
  }
  console.error(error);
  return res.status(500).json({ error: 'Internal server error' });
});

function close() {
  db.close();
}

if (require.main === module) {
  const server = app.listen(PORT, '0.0.0.0', () => {
    console.log(`Server running on port ${PORT}`);
  });

  for (const signal of ['SIGINT', 'SIGTERM']) {
    process.once(signal, () => {
      server.close(() => {
        close();
        process.exit(0);
      });
    });
  }
}

module.exports = { app, db, close, getSettings };
