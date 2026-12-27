#include <Arduino.h>

#include "app_state.h"
#include "config.h"
#include "pump.h"
#include "radio.h"
#include "sensors.h"
#include "server.h"
#include "settings.h"
#include "esp_sleep.h"

void setup()
{
  Serial.begin(115200);
  setCpuFrequencyMhz(80);

  pinMode(config::kPumpRelayPin, OUTPUT);
  setPumpRelay(false);
  pinMode(config::kIrqPin, INPUT_PULLUP);
  setupSensors();

  loadSettings();
  setupRadio();
  Serial.println("Setup complete.");
}

void loop()
{
  updateWaterPump();

  if (appState.firstSensorRead ||
      millis() - appState.lastSensorReadMs >= config::kSensorIntervalMs)
  {
    appState.firstSensorRead = false;
    appState.lastSensorReadMs = millis();
    Serial.println("Reading environmental sensors...");
    readBmp280();
    readSoilTemperature();
    readSoilMoisture();
    if (!appState.scheduleMode)
    {
      checkMoistureAndPump();
    }
    appState.serverUploadPending = true;
  }

  checkScheduleAndPump();

  if (appState.radioReady && processRadioData())
  {
    activateWaterPump(kReasonRadio);
    sendWaterplantStatus();
  }

  updateWaterPump();

  if (appState.serverUploadPending && !appState.waterPumpActive)
  {
    if (sendSensorDataToServer())
    {
      appState.pumpRanSinceUpload = false;
      appState.pumpReasonSinceUpload = 0;
    }
    appState.serverUploadPending = false;
  }

  if (appState.waterPumpActive)
  {
    delay(10);
    return;
  }

  const uint32_t elapsed = millis() - appState.lastSensorReadMs;
  if (elapsed < config::kSensorIntervalMs)
  {
    esp_sleep_enable_timer_wakeup(
        (config::kSensorIntervalMs - elapsed) * 1000ULL);
    Serial.println("Entering light sleep mode...");
    Serial.flush();
    esp_light_sleep_start();
  }
}
