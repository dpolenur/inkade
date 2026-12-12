#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>

class HalMemory {
 public:
  struct HeapStats {
    size_t freeBytes = 0;
    size_t totalBytes = 0;
    size_t minFreeBytes = 0;
    size_t largestBlockBytes = 0;
  };
  struct PsramDeleter {
    void operator()(uint8_t* p) const { std::free(p); }
  };
  using PsramBuffer = std::unique_ptr<uint8_t, PsramDeleter>;

  static HeapStats getDefaultHeap() { return {}; }
  static HeapStats getInternalHeap() { return {}; }
  static HeapStats getPsramHeap() { return {}; }

  static PsramBuffer allocatePsram(size_t bytes) {
    return PsramBuffer(static_cast<uint8_t*>(std::malloc(bytes)));
  }
};
