#pragma once

#include <Arduino.h>
#include "driver/gpio.h"

namespace config {
constexpr uint8_t kPumpRelayPin = 15;
constexpr bool kRelayActiveHigh = true; // Set false for an active-low relay.
constexpr uint8_t kMoisturePin = 34;
constexpr uint8_t kSoilTempPin = 32;

constexpr gpio_num_t kIrqPin = GPIO_NUM_33;
constexpr gpio_num_t kCePin = GPIO_NUM_17;
constexpr gpio_num_t kCsPin = GPIO_NUM_16;

constexpr uint8_t kXorKey = 0x5A;
constexpr uint8_t kRadioAddress[6] = "NODE1";
constexpr uint8_t kRadioChannel = 108;
// Set to the sender's command (for example, "SIRAM") to filter radio packets.
// If empty, every received packet activates the pump.
constexpr char kRadioCommand[] = "";

constexpr uint32_t kPumpDurationMs = 5000;
constexpr uint32_t kPumpCooldownMs = 60000;
constexpr uint32_t kSensorIntervalMs = 15000;
constexpr uint32_t kWifiConnectTimeoutMs = 10000;
constexpr uint16_t kHttpTimeoutMs = 5000;

constexpr int kMoistureDryAdc = 3000;
constexpr int kMoistureWetAdc = 1200;
// Readings outside this range indicate a disconnected or faulty sensor.
constexpr int kMoistureMinValidAdc = 200;
constexpr int kMoistureMaxValidAdc = 3900;
constexpr uint8_t kMoistureThresholdPercent = 40;
constexpr uint8_t kMoistureSampleCount = 16;
}
