#pragma once

#include <chrono>
#include <cstdint>

inline uint32_t millis() {
  static const auto kStart = std::chrono::steady_clock::now();
  const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - kStart);
  return static_cast<uint32_t>(elapsed.count());
}

inline void delay(uint32_t) {}
