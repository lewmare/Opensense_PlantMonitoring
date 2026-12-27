#include <Arduino.h>
#include <HTTPClient.h>
#include <SPI.h>
#include <Wire.h>
#include <WiFi.h>
#include <Preferences.h>

#include <Adafruit_BMP280.h>
#include <DallasTemperature.h>
#include <OneWire.h>
#include <RF24.h>

#include "driver/gpio.h"
#include "esp_sleep.h"
#include "secrets.h"

namespace config {
constexpr uint8_t kPumpRelayPin = 15;
constexpr bool kRelayActiveHigh = true;  // false if your relay is active LOW
constexpr uint8_t kMoisturePin = 34;
constexpr uint8_t kSoilTempPin = 32;
constexpr gpio_num_t kIrqPin = GPIO_NUM_33;

constexpr uint8_t kXorKey = 0x5A;
constexpr uint8_t kRadioAddress[6] = "NODE1";
constexpr uint8_t kRadioChannel = 108;
// Set to the message from the sender node, e.g. "WATER".
// While empty, any packet will activate the pump (legacy behavior).
constexpr char kRadioCommand[] = "";

constexpr uint32_t kPumpDurationMs = 5000;
constexpr uint32_t kPumpCooldownMs = 60000;  // cooldown between automatic waterings
constexpr uint32_t kSensorIntervalMs = 15000;
constexpr uint32_t kWifiConnectTimeoutMs = 10000;
constexpr uint16_t kHttpTimeoutMs = 5000;

constexpr int kMoistureDryAdc = 3000;
constexpr int kMoistureWetAdc = 1200;
// Outside this range the sensor is considered faulty/disconnected (adjust during calibration)
constexpr int kMoistureMinValidAdc = 200;
constexpr int kMoistureMaxValidAdc = 3900;
constexpr uint8_t kMoistureThresholdPercent = 40;
constexpr uint8_t kMoistureSampleCount = 16;
}

Adafruit_BMP280 bmp;
OneWire soilOneWire(config::kSoilTempPin);
DallasTemperature soilTemperatureSensor(&soilOneWire);
RF24 radio(17, 16);  // CE, CSN

// Updated from server response
uint8_t moistureThreshold = config::kMoistureThresholdPercent;
bool scheduleMode = false;
int scheduleMinutes[3] = {420, 1020, -1};  // minutes since 00:00, -1 = off
uint32_t scheduleRunMs[3] = {0, 0, 0};
bool scheduleHasRun[3] = {false, false, false};
bool clockReady = false;  // clock obtained from server
uint32_t clockSyncSeconds = 0;
uint32_t clockSyncMs = 0;
uint32_t pumpDurationMs = config::kPumpDurationMs;
Preferences preferences;  // settings persist across restarts
bool radioReady = false;
bool bmpReady = false;
bool soilTempReady = false;
bool waterPumpActive = false;
bool pumpRanSinceUpload = false;
constexpr uint8_t kReasonMoisture = 1;
constexpr uint8_t kReasonSchedule = 2;
constexpr uint8_t kReasonRadio = 4;
uint8_t pumpReasonSinceUpload = 0;
bool pumpHasRun = false;
bool firstSensorRead = true;
bool serverUploadPending = false;
uint32_t pumpActivationTimeMs = 0;
uint32_t pumpStoppedTimeMs = 0;
uint32_t lastSensorReadMs = 0;
float airTemperatureC = NAN;
float airPressureHpa = NAN;
float altitudeM = NAN;
float soilTemperatureC = NAN;
uint8_t soilMoisturePercent = 0;
bool soilMoistureReady = false;

void setPumpRelay(bool on)
{
  digitalWrite(config::kPumpRelayPin,
               on == config::kRelayActiveHigh ? HIGH : LOW);
}

void activateWaterPump(uint8_t reason)
{
  if (waterPumpActive)
  {
    return;
  }

  waterPumpActive = true;
  pumpRanSinceUpload = true;
  pumpReasonSinceUpload |= reason;
  serverUploadPending = true;  // report after pump stops
  Serial.printf("Pump reason: %s\n",
                reason == kReasonMoisture   ? "dry soil"
                : reason == kReasonSchedule ? "schedule"
                                            : "radio command");
  pumpActivationTimeMs = millis();
  setPumpRelay(true);
  Serial.printf("Water pump activated for %u seconds.\n",
                static_cast<unsigned>(pumpDurationMs / 1000));
}

void updateWaterPump()
{
  if (!waterPumpActive)
  {
    return;
  }

  if (millis() - pumpActivationTimeMs >= pumpDurationMs)
  {
    setPumpRelay(false);
    waterPumpActive = false;
    pumpHasRun = true;
    pumpStoppedTimeMs = millis();
    Serial.println("Water pump deactivated.");
  }
}

void sendWaterplantStatus()
{
  constexpr char kStatus[] = "WATERPLANT_ACTIVE";
  uint8_t payload[sizeof(kStatus)];

  for (size_t i = 0; i < sizeof(kStatus); ++i)
  {
    payload[i] = static_cast<uint8_t>(kStatus[i]) ^ config::kXorKey;
  }

  radio.stopListening();
  radio.openWritingPipe(config::kRadioAddress);
  const bool sent = radio.write(payload, sizeof(payload));
  radio.startListening();

  Serial.println(sent ? "Status sent: WATERPLANT_ACTIVE"
                      : "Failed to send waterplant status");
}

void readBmp280()
{
  airTemperatureC = NAN;
  airPressureHpa = NAN;
  altitudeM = NAN;

  if (!bmpReady)
  {
    Serial.println("BMP280 unavailable.");
    return;
  }

  const float temperature = bmp.readTemperature();
  const float pressure = bmp.readPressure() / 100.0F;
  const float altitude = bmp.readAltitude(1013.25F);

  if (isnan(temperature) || isnan(pressure) || isnan(altitude))
  {
    Serial.println("BMP280: invalid sensor reading.");
    return;
  }

  airTemperatureC = temperature;
  airPressureHpa = pressure;
  altitudeM = altitude;
  Serial.printf("BMP280: temperature=%.2f C, pressure=%.2f hPa, altitude=%.2f m\n",
                airTemperatureC, airPressureHpa, altitudeM);
}

void readSoilTemperature()
{
  if (!soilTempReady)
  {
    soilTemperatureC = NAN;
    return;
  }

  soilTemperatureSensor.requestTemperatures();
  soilTemperatureC = soilTemperatureSensor.getTempCByIndex(0);

  if (soilTemperatureC == DEVICE_DISCONNECTED_C || isnan(soilTemperatureC))
  {
    soilTemperatureC = NAN;
    Serial.println("DS18B20: sensor disconnected.");
    return;
  }

  Serial.printf("DS18B20 soil temperature: %.2f C\n", soilTemperatureC);
}

void readSoilMoisture()
{
  uint32_t moistureTotal = 0;

  for (uint8_t sample = 0; sample < config::kMoistureSampleCount; ++sample)
  {
    moistureTotal += analogRead(config::kMoisturePin);
    delay(2);
  }

  const int moistureAdc = moistureTotal / config::kMoistureSampleCount;

  if (moistureAdc < config::kMoistureMinValidAdc ||
      moistureAdc > config::kMoistureMaxValidAdc)
  {
    soilMoistureReady = false;
    Serial.printf("Soil moisture: invalid reading, ADC=%d\n", moistureAdc);
    return;
  }

  const int percent = map(moistureAdc,
                          config::kMoistureDryAdc,
                          config::kMoistureWetAdc,
                          0,
                          100);
  soilMoisturePercent = static_cast<uint8_t>(constrain(percent, 0, 100));
  soilMoistureReady = true;
  Serial.printf("Soil moisture: ADC=%d, approximately %d%%\n",
                moistureAdc, soilMoisturePercent);
}

void checkMoistureAndPump()
{
  if (!soilMoistureReady ||
      soilMoisturePercent >= moistureThreshold)
  {
    return;
  }

  if (pumpHasRun && millis() - pumpStoppedTimeMs < config::kPumpCooldownMs)
  {
    Serial.println("Soil still dry, waiting for pump cooldown.");
    return;
  }

  Serial.printf("Soil moisture below threshold (%d%% < %d%%), activating water pump...\n",
                soilMoisturePercent, moistureThreshold);
  activateWaterPump(kReasonMoisture);
}

void appendJsonFloat(String &json, const char *key, float value)
{
  json += '"';
  json += key;
  json += "\":";

  if (isnan(value))
  {
    json += "null";
  }
  else
  {
    json += String(value, 2);
  }
}

String buildSensorPayload()
{
  String json;
  json.reserve(192);
  json += '{';
  appendJsonFloat(json, "temperature_c", airTemperatureC);
  json += ',';
  appendJsonFloat(json, "pressure_hpa", airPressureHpa);
  json += ',';
  appendJsonFloat(json, "altitude_m", altitudeM);
  json += ",\"soil_moisture_percent\":";
  json += soilMoistureReady ? String(soilMoisturePercent) : String("null");
  json += ',';
  appendJsonFloat(json, "soil_temperature_c", soilTemperatureC);
  json += ",\"pump_active\":";
  json += pumpRanSinceUpload ? "true" : "false";
  json += ",\"pump_reason\":";
  json += String(pumpReasonSinceUpload);
  json += '}';
  return json;
}

void disconnectWifi()
{
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

bool connectToWifi()
{
  if (WiFi.status() == WL_CONNECTED)
  {
    return true;
  }

  if (strlen(secrets::kWifiSsid) == 0)
  {
    Serial.println("Wi-Fi SSID is not configured; skipping server upload.");
    return false;
  }

  WiFi.mode(WIFI_STA);
  WiFi.begin(secrets::kWifiSsid, secrets::kWifiPassword);
  Serial.printf("Connecting to Wi-Fi: %s\n", secrets::kWifiSsid);

  const uint32_t startedAt = millis();
  while (WiFi.status() != WL_CONNECTED &&
         millis() - startedAt < config::kWifiConnectTimeoutMs)
  {
    updateWaterPump();
    delay(100);
  }

  if (WiFi.status() != WL_CONNECTED)
  {
    Serial.println("Wi-Fi connection timed out; server upload skipped.");
    disconnectWifi();
    return false;
  }

  Serial.print("Wi-Fi connected, IP: ");
  Serial.println(WiFi.localIP());
  return true;
}

// Extracts an integer from the server response, or -1 if missing or out of range
int readJsonInt(const String &json, const char *key, int minimum, int maximum)
{
  const String marker = String("\"") + key + "\":";
  const int position = json.indexOf(marker);
  if (position < 0)
  {
    return -1;
  }

  const int value = json.substring(position + marker.length()).toInt();
  return (value >= minimum && value <= maximum) ? value : -1;
}

void applySettings(const String &response)
{
  // Sync clock
  const int nowSeconds = readJsonInt(response, "now_s", 0, 86399);
  if (nowSeconds >= 0)
  {
    clockSyncSeconds = nowSeconds;
    clockSyncMs = millis();
    clockReady = true;
  }

  const int threshold = readJsonInt(response, "threshold", 0, 100);
  const int duration = readJsonInt(response, "duration_s", 1, 60);
  if (threshold < 0 || duration < 0)
  {
    return;
  }

  const bool newScheduleMode =
      response.indexOf("\"mode\":\"schedule\"") >= 0;
  const uint32_t newDurationMs = duration * 1000UL;
  const char *keys[3] = {"t1", "t2", "t3"};
  bool changed = newScheduleMode != scheduleMode ||
                 newDurationMs != pumpDurationMs ||
                 threshold != moistureThreshold;

  for (int i = 0; i < 3; ++i)
  {
    // -1 means the schedule slot is unused
    const int minutes = readJsonInt(response, keys[i], -1, 1439);
    if (minutes != scheduleMinutes[i])
    {
      scheduleMinutes[i] = minutes;
      scheduleHasRun[i] = false;
      changed = true;
    }
  }

  if (!changed)
  {
    return;
  }

  scheduleMode = newScheduleMode;
  pumpDurationMs = newDurationMs;
  moistureThreshold = threshold;

  preferences.putBool("schedule", scheduleMode);
  preferences.putUInt("duration", pumpDurationMs);
  preferences.putUChar("threshold", moistureThreshold);
  preferences.putBytes("times", scheduleMinutes, sizeof(scheduleMinutes));
  Serial.println("Settings updated from server.");
}

void loadSettings()
{
  preferences.begin("waterplant", false);
  scheduleMode = preferences.getBool("schedule", scheduleMode);
  pumpDurationMs = preferences.getUInt("duration", pumpDurationMs);
  moistureThreshold = preferences.getUChar("threshold", moistureThreshold);
  if (preferences.getBytesLength("times") == sizeof(scheduleMinutes))
  {
    preferences.getBytes("times", scheduleMinutes, sizeof(scheduleMinutes));
  }
}

void checkScheduleAndPump()
{
  if (!scheduleMode || !clockReady || waterPumpActive)
  {
    return;
  }

  const uint32_t now =
      (clockSyncSeconds + (millis() - clockSyncMs) / 1000) % 86400;

  for (int i = 0; i < 3; ++i)
  {
    if (scheduleMinutes[i] < 0)
    {
      continue;
    }

    // Valid within 2 minutes after the scheduled time, once per trigger
    const uint32_t late = (now + 86400 - scheduleMinutes[i] * 60) % 86400;
    if (late < 120 &&
        (!scheduleHasRun[i] || millis() - scheduleRunMs[i] > 180000UL))
    {
      scheduleHasRun[i] = true;
      scheduleRunMs[i] = millis();
      activateWaterPump(kReasonSchedule);
      return;
    }
  }
}

// true only if the server accepted the data
bool sendSensorDataToServer()
{
  const String endpoint = secrets::kServerEndpoint;
  if (!endpoint.startsWith("http://"))
  {
    Serial.println("HTTP endpoint is not configured as http://; server upload skipped.");
    return false;
  }

  if (strlen(secrets::kApiKey) == 0)
  {
    Serial.println("API key is not configured; server upload skipped.");
    return false;
  }

  if (!connectToWifi())
  {
    return false;
  }

  HTTPClient http;
  http.setConnectTimeout(config::kHttpTimeoutMs);
  http.setTimeout(config::kHttpTimeoutMs);

  if (!http.begin(endpoint))
  {
    Serial.println("Failed to initialize HTTP client.");
    disconnectWifi();
    return false;
  }

  http.addHeader("Content-Type", "application/json");
  http.addHeader(secrets::kApiKeyHeader, secrets::kApiKey);
  const int responseCode = http.POST(buildSensorPayload());
  const bool accepted = responseCode >= 200 && responseCode < 300;

  if (responseCode > 0)
  {
    Serial.printf("Server HTTP response: %d\n", responseCode);
    if (!accepted)
    {
      Serial.println("Server rejected sensor data.");
    }
  }
  else
  {
    Serial.printf("HTTP upload failed: %s\n",
                  http.errorToString(responseCode).c_str());
  }

  if (accepted)
  {
    applySettings(http.getString());
  }

  http.end();
  disconnectWifi();
  return accepted;
}

// true if a valid watering command was received
bool processRadioData()
{
  bool txOk = false;
  bool txFailed = false;
  bool rxReady = false;
  radio.whatHappened(txOk, txFailed, rxReady);

  bool commandReceived = false;
  while (radio.available())
  {
    const uint8_t length = radio.getDynamicPayloadSize();
    if (length < 1 || length > 32)
    {
      radio.flush_rx();
      break;
    }

    char message[33] = {0};
    radio.read(message, length);

    for (uint8_t i = 0; i < length; ++i)
    {
      message[i] ^= config::kXorKey;
    }

    Serial.printf("Received: %s\n", message);
    // strcmp stops at '\0', so the sender may or may not include it
    if (strlen(config::kRadioCommand) == 0 ||
        strcmp(message, config::kRadioCommand) == 0)
    {
      commandReceived = true;
    }
  }

  return commandReceived;
}

void setupRadio()
{
  radioReady = radio.begin();
  if (!radioReady)
  {
    Serial.println("nRF24L01 not detected! Continuing without radio.");
    return;
  }

  radio.setChannel(config::kRadioChannel);
  radio.setDataRate(RF24_1MBPS);
  radio.setPALevel(RF24_PA_LOW);
  radio.enableDynamicPayloads();
  radio.maskIRQ(true, true, false);
  radio.openReadingPipe(1, config::kRadioAddress);
  radio.startListening();

  gpio_wakeup_enable(config::kIrqPin, GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
}

void setup()
{
  Serial.begin(115200);
  setCpuFrequencyMhz(80);

  pinMode(config::kPumpRelayPin, OUTPUT);
  setPumpRelay(false);
  pinMode(config::kIrqPin, INPUT_PULLUP);
  pinMode(config::kMoisturePin, INPUT);

  analogReadResolution(12);
  analogSetPinAttenuation(config::kMoisturePin, ADC_11db);

  bmpReady = bmp.begin(0x76);
  if (!bmpReady)
  {
    Serial.println("BMP280 sensor not detected!");
  }
  else
  {
    bmp.setSampling(
        Adafruit_BMP280::MODE_NORMAL,
        Adafruit_BMP280::SAMPLING_X2,
        Adafruit_BMP280::SAMPLING_X16,
        Adafruit_BMP280::FILTER_X16,
        Adafruit_BMP280::STANDBY_MS_500);
  }

  soilTemperatureSensor.begin();
  soilTempReady = soilTemperatureSensor.getDeviceCount() > 0;
  if (soilTempReady)
  {
    soilTemperatureSensor.setResolution(11);
  }
  else
  {
    Serial.println("DS18B20 not found - check data wiring and 4.7k pull-up");
  }

  loadSettings();
  setupRadio();
  Serial.println("Setup complete.");
}

void loop()
{
  updateWaterPump();

  if (firstSensorRead ||
      millis() - lastSensorReadMs >= config::kSensorIntervalMs)
  {
    firstSensorRead = false;
    lastSensorReadMs = millis();
    Serial.println("Reading environmental sensors...");
    readBmp280();
    readSoilTemperature();
    readSoilMoisture();
    if (!scheduleMode)
    {
      checkMoistureAndPump();
    }
    serverUploadPending = true;
  }

  checkScheduleAndPump();

  if (radioReady && processRadioData())
  {
    activateWaterPump(kReasonRadio);
    sendWaterplantStatus();
  }

  updateWaterPump();

  if (serverUploadPending && !waterPumpActive)
  {
    if (sendSensorDataToServer())
    {
      pumpRanSinceUpload = false;
      pumpReasonSinceUpload = 0;
    }
    serverUploadPending = false;
  }

  if (waterPumpActive)
  {
    delay(10);
    return;
  }

  // Sleep only for the remaining time until the next reading
  const uint32_t elapsed = millis() - lastSensorReadMs;
  if (elapsed < config::kSensorIntervalMs)
  {
    esp_sleep_enable_timer_wakeup(
        (config::kSensorIntervalMs - elapsed) * 1000ULL);
    Serial.println("Entering light sleep mode...");
    Serial.flush();
    esp_light_sleep_start();
  }
}