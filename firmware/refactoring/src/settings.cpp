#include "settings.h"

#include <Preferences.h>

#include "app_state.h"
#include "config.h"
#include "pump.h"

namespace {
Preferences preferences;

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
}

void applySettings(const String &response)
{
  const int nowSeconds = readJsonInt(response, "now_s", 0, 86399);
  if (nowSeconds >= 0)
  {
    appState.clockSyncSeconds = nowSeconds;
    appState.clockSyncMs = millis();
    appState.clockReady = true;
  }

  const int threshold = readJsonInt(response, "threshold", 0, 100);
  const int duration = readJsonInt(response, "duration_s", 1, 60);
  if (threshold < 0 || duration < 0)
  {
    return;
  }

  const bool hasDryAdc = response.indexOf("\"dry_adc\":") >= 0;
  const bool hasWetAdc = response.indexOf("\"wet_adc\":") >= 0;
  const int dryAdc = hasDryAdc
                         ? readJsonInt(response, "dry_adc",
                                       config::kMoistureMinValidAdc,
                                       config::kMoistureMaxValidAdc)
                         : appState.moistureDryAdc;
  const int wetAdc = hasWetAdc
                         ? readJsonInt(response, "wet_adc",
                                       config::kMoistureMinValidAdc,
                                       config::kMoistureMaxValidAdc)
                         : appState.moistureWetAdc;
  if (dryAdc < 0 || wetAdc < 0 || dryAdc == wetAdc)
  {
    Serial.println("Server returned invalid soil moisture calibration; keeping previous values.");
    return;
  }

  const bool newScheduleMode =
      response.indexOf("\"mode\":\"schedule\"") >= 0;
  const uint32_t newDurationMs = duration * 1000UL;
  const char *keys[3] = {"t1", "t2", "t3"};
  bool changed = newScheduleMode != appState.scheduleMode ||
                 newDurationMs != appState.pumpDurationMs ||
                 threshold != appState.moistureThreshold ||
                 dryAdc != appState.moistureDryAdc ||
                 wetAdc != appState.moistureWetAdc;

  for (int i = 0; i < 3; ++i)
  {
    const int minutes = readJsonInt(response, keys[i], -1, 1439);
    if (minutes != appState.scheduleMinutes[i])
    {
      appState.scheduleMinutes[i] = minutes;
      appState.scheduleHasRun[i] = false;
      changed = true;
    }
  }

  if (!changed)
  {
    return;
  }

  appState.scheduleMode = newScheduleMode;
  appState.pumpDurationMs = newDurationMs;
  appState.moistureThreshold = threshold;
  appState.moistureDryAdc = dryAdc;
  appState.moistureWetAdc = wetAdc;

  preferences.putBool("schedule", appState.scheduleMode);
  preferences.putUInt("duration", appState.pumpDurationMs);
  preferences.putUChar("threshold", appState.moistureThreshold);
  preferences.putInt("dry_adc", appState.moistureDryAdc);
  preferences.putInt("wet_adc", appState.moistureWetAdc);
  preferences.putBytes("times", appState.scheduleMinutes,
                       sizeof(appState.scheduleMinutes));
  Serial.println("Settings updated from server.");
}

void loadSettings()
{
  preferences.begin("waterplant", false);
  appState.scheduleMode = preferences.getBool("schedule", appState.scheduleMode);
  appState.pumpDurationMs = preferences.getUInt("duration", appState.pumpDurationMs);
  appState.moistureThreshold =
      preferences.getUChar("threshold", appState.moistureThreshold);
  const int dryAdc = preferences.getInt("dry_adc", appState.moistureDryAdc);
  const int wetAdc = preferences.getInt("wet_adc", appState.moistureWetAdc);
  if (dryAdc >= config::kMoistureMinValidAdc &&
      dryAdc <= config::kMoistureMaxValidAdc &&
      wetAdc >= config::kMoistureMinValidAdc &&
      wetAdc <= config::kMoistureMaxValidAdc &&
      dryAdc != wetAdc)
  {
    appState.moistureDryAdc = dryAdc;
    appState.moistureWetAdc = wetAdc;
  }
  if (preferences.getBytesLength("times") == sizeof(appState.scheduleMinutes))
  {
    preferences.getBytes("times", appState.scheduleMinutes,
                         sizeof(appState.scheduleMinutes));
  }
}

void checkScheduleAndPump()
{
  if (!appState.scheduleMode || !appState.clockReady ||
      appState.waterPumpActive)
  {
    return;
  }

  const uint32_t now =
      (appState.clockSyncSeconds +
       (millis() - appState.clockSyncMs) / 1000) % 86400;

  for (int i = 0; i < 3; ++i)
  {
    if (appState.scheduleMinutes[i] < 0)
    {
      continue;
    }

    const uint32_t late =
        (now + 86400 - appState.scheduleMinutes[i] * 60) % 86400;
    if (late < 120 &&
        (!appState.scheduleHasRun[i] ||
         millis() - appState.scheduleRunMs[i] > 180000UL))
    {
      appState.scheduleHasRun[i] = true;
      appState.scheduleRunMs[i] = millis();
      activateWaterPump(kReasonSchedule);
      return;
    }
  }
}
