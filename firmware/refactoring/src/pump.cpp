#include "pump.h"

#include "app_state.h"
#include "config.h"

void setPumpRelay(bool on)
{
  digitalWrite(config::kPumpRelayPin,
               on == config::kRelayActiveHigh ? HIGH : LOW);
}

void activateWaterPump(uint8_t reason)
{
  if (appState.waterPumpActive)
  {
    return;
  }

  appState.waterPumpActive = true;
  appState.pumpRanSinceUpload = true;
  appState.pumpReasonSinceUpload |= reason;
  appState.serverUploadPending = true;
  Serial.printf("Pump reason: %s\n",
                reason == kReasonMoisture   ? "dry soil"
                : reason == kReasonSchedule ? "schedule"
                                            : "radio command");
  appState.pumpActivationTimeMs = millis();
  setPumpRelay(true);
  Serial.printf("Water pump activated for %u seconds.\n",
                static_cast<unsigned>(appState.pumpDurationMs / 1000));
}

void updateWaterPump()
{
  if (!appState.waterPumpActive)
  {
    return;
  }

  if (millis() - appState.pumpActivationTimeMs >= appState.pumpDurationMs)
  {
    setPumpRelay(false);
    appState.waterPumpActive = false;
    appState.pumpHasRun = true;
    appState.pumpStoppedTimeMs = millis();
    Serial.println("Water pump deactivated.");
  }
}
