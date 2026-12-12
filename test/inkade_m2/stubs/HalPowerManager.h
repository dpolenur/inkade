#pragma once

struct HalPowerManagerStub {
  int getBatteryPercentage() const { return 92; }
};
inline HalPowerManagerStub powerManager;
