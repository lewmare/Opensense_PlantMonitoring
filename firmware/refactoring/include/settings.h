#pragma once

#include <Arduino.h>

void loadSettings();
void applySettings(const String &response);
void checkScheduleAndPump();
