#pragma once

#include <cstdint>

class HalDisplay {
 public:
  enum RefreshMode { FULL_REFRESH, HALF_REFRESH, FAST_REFRESH };
  enum class GrayscaleMode : uint8_t { Overlay = 0, Absolute = 1 };
};
