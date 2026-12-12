#pragma once

#include <cstdint>

namespace fp4 {
inline int toPixel(int32_t fp) { return static_cast<int>((fp + 8) >> 4); }
}  // namespace fp4

struct EpdFontData {
  bool is2Bit = false;
  int ascender = 0;
};

struct EpdGlyph {
  uint8_t width = 0;
  uint8_t height = 0;
  int left = 0;
  int top = 0;
  int advanceX = 0;
};

struct GlyphBitmapSource {
  enum Kind { FONT, SOLID };
  Kind index = FONT;
  const EpdFontData* font = nullptr;
};

class EpdFontFamily {
 public:
  enum Style : uint8_t { REGULAR = 0 };
  int8_t getKerning(uint32_t, uint32_t, Style = REGULAR) const { return 0; }
  const EpdGlyph* getGlyphMetrics(uint32_t, EpdGlyph&, Style = REGULAR, GlyphBitmapSource* = nullptr) const {
    return nullptr;
  }
};
