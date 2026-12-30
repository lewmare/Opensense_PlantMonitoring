#pragma once

#include <Arduino.h>

#include "config.h"

struct AppState {
  uint8_t moistureThreshold = config::kMoistureThresholdPercent;
  int moistureDryAdc = config::kMoistureDryAdc;
  int moistureWetAdc = config::kMoistureWetAdc;
  bool scheduleMode = false;
  int scheduleMinutes[3] = {420, 1020, -1};
  uint32_t scheduleRunMs[3] = {0, 0, 0};
  bool scheduleHasRun[3] = {false, false, false};
  bool clockReady = false;
  uint32_t clockSyncSeconds = 0;
  uint32_t clockSyncMs = 0;
  uint32_t pumpDurationMs = config::kPumpDurationMs;
  bool radioReady = false;
  bool bmpReady = false;
  bool soilTempReady = false;
  bool waterPumpActive = false;
  bool pumpRanSinceUpload = false;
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
  int soilMoistureAdc = -1;
  uint8_t soilMoisturePercent = 0;
  bool soilMoistureReady = false;
};

extern AppState appState;

constexpr uint8_t kReasonMoisture = 1;
constexpr uint8_t kReasonSchedule = 2;
constexpr uint8_t kReasonRadio = 4;
