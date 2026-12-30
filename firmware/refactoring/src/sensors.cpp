#include "sensors.h"

#include <Adafruit_BMP280.h>
#include <DallasTemperature.h>
#include <OneWire.h>

#include "app_state.h"
#include "config.h"
#include "pump.h"

namespace {
Adafruit_BMP280 bmp;
OneWire soilOneWire(config::kSoilTempPin);
DallasTemperature soilTemperatureSensor(&soilOneWire);
}

void setupSensors()
{
  pinMode(config::kMoisturePin, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(config::kMoisturePin, ADC_11db);

  appState.bmpReady = bmp.begin(0x76);
  if (!appState.bmpReady)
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
  appState.soilTempReady = soilTemperatureSensor.getDeviceCount() > 0;
  if (appState.soilTempReady)
  {
    soilTemperatureSensor.setResolution(11);
  }
  else
  {
    Serial.println("DS18B20 not found - check data wiring and 4.7k pull-up");
  }
}

void readBmp280()
{
  appState.airTemperatureC = NAN;
  appState.airPressureHpa = NAN;
  appState.altitudeM = NAN;

  if (!appState.bmpReady)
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

  appState.airTemperatureC = temperature;
  appState.airPressureHpa = pressure;
  appState.altitudeM = altitude;
  Serial.printf("BMP280: temperature=%.2f C, pressure=%.2f hPa, altitude=%.2f m\n",
                appState.airTemperatureC, appState.airPressureHpa, appState.altitudeM);
}

void readSoilTemperature()
{
  if (!appState.soilTempReady)
  {
    appState.soilTemperatureC = NAN;
    return;
  }

  soilTemperatureSensor.requestTemperatures();
  appState.soilTemperatureC = soilTemperatureSensor.getTempCByIndex(0);

  if (appState.soilTemperatureC == DEVICE_DISCONNECTED_C ||
      isnan(appState.soilTemperatureC))
  {
    appState.soilTemperatureC = NAN;
    Serial.println("DS18B20: sensor disconnected.");
    return;
  }

  Serial.printf("DS18B20 soil temperature: %.2f C\n", appState.soilTemperatureC);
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
  appState.soilMoistureAdc = moistureAdc;

  if (moistureAdc < config::kMoistureMinValidAdc ||
      moistureAdc > config::kMoistureMaxValidAdc)
  {
    appState.soilMoistureReady = false;
    Serial.printf("Soil moisture: invalid reading, ADC=%d\n", moistureAdc);
    return;
  }

  const int percent = map(moistureAdc,
                          appState.moistureDryAdc,
                          appState.moistureWetAdc,
                          0,
                          100);
  appState.soilMoisturePercent = static_cast<uint8_t>(constrain(percent, 0, 100));
  appState.soilMoistureReady = true;
  Serial.printf("Soil moisture: ADC=%d, approximately %d%%\n",
                moistureAdc, appState.soilMoisturePercent);
}

void checkMoistureAndPump()
{
  if (!appState.soilMoistureReady ||
      appState.soilMoisturePercent >= appState.moistureThreshold)
  {
    return;
  }

  if (appState.pumpHasRun &&
      millis() - appState.pumpStoppedTimeMs < config::kPumpCooldownMs)
  {
    Serial.println("Soil still dry, waiting for pump cooldown.");
    return;
  }

  Serial.printf("Soil moisture below threshold (%d%% < %d%%), activating water pump...\n",
                appState.soilMoisturePercent, appState.moistureThreshold);
  activateWaterPump(kReasonMoisture);
}
