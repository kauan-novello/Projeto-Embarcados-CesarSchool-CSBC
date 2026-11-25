#pragma once

#include <stdint.h>

struct InverterReadings {
  float powerW;
  float dcPowerW;
  float dailyYieldWh;
  float totalYieldWh;
  float internalTempC;
  float gridFrequencyHz;
  int statusCode;
  float mpptVoltageV[3];
  float mpptCurrentA[3];
  bool valid;
};

void inverterSetup();
InverterReadings inverterRead();
