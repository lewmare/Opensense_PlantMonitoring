#pragma once

#include <Arduino.h>

void setPumpRelay(bool on);
void activateWaterPump(uint8_t reason);
void updateWaterPump();
