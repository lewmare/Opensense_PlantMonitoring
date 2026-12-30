#include "server.h"

#include <HTTPClient.h>
#include <WiFi.h>

#include "app_state.h"
#include "config.h"
#include "secrets.h"
#include "settings.h"
#include "pump.h"

namespace {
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
  json.reserve(224);
  json += '{';
  appendJsonFloat(json, "temperature_c", appState.airTemperatureC);
  json += ',';
  appendJsonFloat(json, "pressure_hpa", appState.airPressureHpa);
  json += ',';
  appendJsonFloat(json, "altitude_m", appState.altitudeM);
  json += ",\"soil_moisture_percent\":";
  json += appState.soilMoistureReady
              ? String(appState.soilMoisturePercent)
              : String("null");
  json += ",\"soil_moisture_adc\":";
  json += appState.soilMoistureAdc >= 0
              ? String(appState.soilMoistureAdc)
              : String("null");
  json += ',';
  appendJsonFloat(json, "soil_temperature_c", appState.soilTemperatureC);
  json += ",\"pump_active\":";
  json += appState.pumpRanSinceUpload ? "true" : "false";
  json += ",\"pump_reason\":";
  json += String(appState.pumpReasonSinceUpload);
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
}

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
