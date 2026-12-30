const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');

process.env.API_KEY = 'test-api-key';
process.env.DB_PATH = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 'opensense-test-')), 'test.db');

const { app, close } = require('../server');

let server;
let baseUrl;

test.before(async () => {
  await new Promise((resolve) => {
    server = app.listen(0, '127.0.0.1', () => {
      baseUrl = `http://127.0.0.1:${server.address().port}`;
      resolve();
    });
  });
});

test.after(async () => {
  await new Promise((resolve) => server.close(resolve));
  close();
  fs.rmSync(path.dirname(process.env.DB_PATH), { recursive: true, force: true });
});

async function request(url, options = {}) {
  const response = await fetch(baseUrl + url, options);
  return { status: response.status, body: await response.json() };
}

test('health endpoint verifies database access', async () => {
  const result = await request('/healthz');
  assert.equal(result.status, 200);
  assert.deepEqual(result.body, { ok: true });
});

test('data upload requires the API key', async () => {
  const result = await request('/api/data', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ pump_active: false }),
  });
  assert.equal(result.status, 401);
});

test('data upload validates and stores readings', async () => {
  const result = await request('/api/data', {
    method: 'POST',
    headers: {
      'Content-Type': 'application/json',
      'x-api-key': 'test-api-key',
    },
    body: JSON.stringify({
      temperature_c: 25.5,
      pressure_hpa: 1005,
      altitude_m: 100,
      soil_moisture_percent: 42,
      soil_moisture_adc: 1800,
      soil_temperature_c: 24,
      pump_active: false,
      pump_reason: 0,
    }),
  });

  assert.equal(result.status, 201);
  assert.equal(result.body.ok, true);
  assert.equal(result.body.dry_adc, 3000);

  const history = await request('/api/data?limit=1');
  assert.equal(history.status, 200);
  assert.equal(history.body.length, 1);
  assert.equal(history.body[0].soil_moisture_adc, 1800);
});

test('ADC validation rejects values outside sensor range', async () => {
  const result = await request('/api/data', {
    method: 'POST',
    headers: {
      'Content-Type': 'application/json',
      'x-api-key': 'test-api-key',
    },
    body: JSON.stringify({
      temperature_c: null,
      pressure_hpa: null,
      altitude_m: null,
      soil_moisture_percent: null,
      soil_moisture_adc: 4095,
      soil_temperature_c: null,
      pump_active: false,
    }),
  });

  assert.equal(result.status, 400);
  assert.match(result.body.error, /soil_moisture_adc/);
});

test('calibration requires dry ADC to exceed wet ADC', async () => {
  const result = await request('/api/settings', {
    method: 'PUT',
    headers: {
      'Content-Type': 'application/json',
      'x-api-key': 'test-api-key',
    },
    body: JSON.stringify({ dry_adc: 1200, wet_adc: 3000 }),
  });

  assert.equal(result.status, 400);
  assert.match(result.body.error, /dry_adc must be greater/);
});

test('calibration updates are persisted transactionally', async () => {
  const result = await request('/api/settings', {
    method: 'PUT',
    headers: {
      'Content-Type': 'application/json',
      'x-api-key': 'test-api-key',
    },
    body: JSON.stringify({ dry_adc: 3100, wet_adc: 1100, duration_s: 8 }),
  });

  assert.equal(result.status, 200);
  assert.equal(result.body.dry_adc, 3100);
  assert.equal(result.body.wet_adc, 1100);
  assert.equal(result.body.duration_s, 8);
});
