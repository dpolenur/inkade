#pragma once
#include <HalStorage.h>
#include <Print.h>

class PngToBmpConverter {
 public:
  static bool pngFileToBmpStream(HalFile&, Print& bmpOut, bool = true, bool = false) {
    return bmpOut.write(reinterpret_cast<const uint8_t*>("BM"), 2) == 2;
  }
  static bool pngFileTo1BitBmpStreamWithSize(HalFile& src, Print& bmpOut, int, int) {
    return src.size() > 0 && bmpOut.write(reinterpret_cast<const uint8_t*>("BM"), 2) == 2;
  }
};
