#pragma once
#include <cstdint>

class MappedInputManager {
 public:
  bool hasTouch() const { return false; }
  void update(bool = false) const {}
};
