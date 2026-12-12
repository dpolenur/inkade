#include "AppDisplayPipeline.h"

#include <BitmapHelpers.h>
#include <EpdFontFamily.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalMemory.h>
#include <InflateStream.h>
#include <Logging.h>
#include <Utf8.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "InkadeArena.h"

namespace {
// 4x4 Bayer ordered dithering thresholds (values 1..16 compared against 0..15 gray level).
constexpr uint8_t kBayer4x4[4][4] = {
    {1, 9, 3, 11},
    {13, 5, 15, 7},
    {4, 12, 2, 10},
    {16, 8, 14, 6},
};

// Classic 5x7 column-major ASCII font (0x20..0x7E)
constexpr uint8_t kFont5x7[][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00},  // ' '
    {0x00, 0x00, 0x5F, 0x00, 0x00},  // '!'
    {0x00, 0x07, 0x00, 0x07, 0x00},  // '"'
    {0x14, 0x7F, 0x14, 0x7F, 0x14},  // '#'
    {0x24, 0x2A, 0x7F, 0x2A, 0x12},  // '$'
    {0x23, 0x13, 0x08, 0x64, 0x62},  // '%'
    {0x36, 0x49, 0x55, 0x22, 0x50},  // '&'
    {0x00, 0x05, 0x03, 0x00, 0x00},  // '''
    {0x00, 0x1C, 0x22, 0x41, 0x00},  // '('
    {0x00, 0x41, 0x22, 0x1C, 0x00},  // ')'
    {0x14, 0x08, 0x3E, 0x08, 0x14},  // '*'
    {0x08, 0x08, 0x3E, 0x08, 0x08},  // '+'
    {0x00, 0x50, 0x30, 0x00, 0x00},  // ','
    {0x08, 0x08, 0x08, 0x08, 0x08},  // '-'
    {0x00, 0x60, 0x60, 0x00, 0x00},  // '.'
    {0x20, 0x10, 0x08, 0x04, 0x02},  // '/'
    {0x3E, 0x51, 0x49, 0x45, 0x3E},  // '0'
    {0x00, 0x42, 0x7F, 0x40, 0x00},  // '1'
    {0x42, 0x61, 0x51, 0x49, 0x46},  // '2'
    {0x21, 0x41, 0x45, 0x4B, 0x31},  // '3'
    {0x18, 0x14, 0x12, 0x7F, 0x10},  // '4'
    {0x27, 0x45, 0x45, 0x45, 0x39},  // '5'
    {0x3C, 0x4A, 0x49, 0x49, 0x30},  // '6'
    {0x01, 0x71, 0x09, 0x05, 0x03},  // '7'
    {0x36, 0x49, 0x49, 0x49, 0x36},  // '8'
    {0x06, 0x49, 0x49, 0x29, 0x1E},  // '9'
    {0x00, 0x36, 0x36, 0x00, 0x00},  // ':'
    {0x00, 0x56, 0x36, 0x00, 0x00},  // ';'
    {0x08, 0x14, 0x22, 0x41, 0x00},  // '<'
    {0x14, 0x14, 0x14, 0x14, 0x14},  // '='
    {0x00, 0x41, 0x22, 0x14, 0x08},  // '>'
    {0x02, 0x01, 0x51, 0x09, 0x06},  // '?'
    {0x32, 0x49, 0x79, 0x41, 0x3E},  // '@'
    {0x7E, 0x11, 0x11, 0x11, 0x7E},  // 'A'
    {0x7F, 0x49, 0x49, 0x49, 0x36},  // 'B'
    {0x3E, 0x41, 0x41, 0x41, 0x22},  // 'C'
    {0x7F, 0x41, 0x41, 0x22, 0x1C},  // 'D'
    {0x7F, 0x49, 0x49, 0x49, 0x41},  // 'E'
    {0x7F, 0x09, 0x09, 0x09, 0x01},  // 'F'
    {0x3E, 0x41, 0x49, 0x49, 0x7A},  // 'G'
    {0x7F, 0x08, 0x08, 0x08, 0x7F},  // 'H'
    {0x00, 0x41, 0x7F, 0x41, 0x00},  // 'I'
    {0x20, 0x40, 0x41, 0x3F, 0x01},  // 'J'
    {0x7F, 0x08, 0x14, 0x22, 0x41},  // 'K'
    {0x7F, 0x40, 0x40, 0x40, 0x40},  // 'L'
    {0x7F, 0x02, 0x0C, 0x02, 0x7F},  // 'M'
    {0x7F, 0x04, 0x08, 0x10, 0x7F},  // 'N'
    {0x3E, 0x41, 0x41, 0x41, 0x3E},  // 'O'
    {0x7F, 0x09, 0x09, 0x09, 0x06},  // 'P'
    {0x3E, 0x41, 0x51, 0x21, 0x5E},  // 'Q'
    {0x7F, 0x09, 0x19, 0x29, 0x46},  // 'R'
    {0x46, 0x49, 0x49, 0x49, 0x31},  // 'S'
    {0x01, 0x01, 0x7F, 0x01, 0x01},  // 'T'
    {0x3F, 0x40, 0x40, 0x40, 0x3F},  // 'U'
    {0x1F, 0x20, 0x40, 0x20, 0x1F},  // 'V'
    {0x3F, 0x40, 0x38, 0x40, 0x3F},  // 'W'
    {0x63, 0x14, 0x08, 0x14, 0x63},  // 'X'
    {0x07, 0x08, 0x70, 0x08, 0x07},  // 'Y'
    {0x61, 0x51, 0x49, 0x45, 0x43},  // 'Z'
    {0x00, 0x7F, 0x41, 0x41, 0x00},  // '['
    {0x02, 0x04, 0x08, 0x10, 0x20},  // '\'
    {0x00, 0x41, 0x41, 0x7F, 0x00},  // ']'
    {0x04, 0x02, 0x01, 0x02, 0x04},  // '^'
    {0x40, 0x40, 0x40, 0x40, 0x40},  // '_'
    {0x00, 0x01, 0x02, 0x04, 0x00},  // '`'
    {0x20, 0x54, 0x54, 0x54, 0x78},  // 'a'
    {0x7F, 0x48, 0x44, 0x44, 0x38},  // 'b'
    {0x38, 0x44, 0x44, 0x44, 0x20},  // 'c'
    {0x38, 0x44, 0x44, 0x48, 0x7F},  // 'd'
    {0x38, 0x54, 0x54, 0x54, 0x18},  // 'e'
    {0x08, 0x7E, 0x09, 0x01, 0x02},  // 'f'
    {0x0C, 0x52, 0x52, 0x52, 0x3E},  // 'g'
    {0x7F, 0x08, 0x04, 0x04, 0x78},  // 'h'
    {0x00, 0x44, 0x7D, 0x40, 0x00},  // 'i'
    {0x20, 0x40, 0x44, 0x3D, 0x00},  // 'j'
    {0x7F, 0x10, 0x28, 0x44, 0x00},  // 'k'
    {0x00, 0x41, 0x7F, 0x40, 0x00},  // 'l'
    {0x7C, 0x04, 0x18, 0x04, 0x78},  // 'm'
    {0x7C, 0x08, 0x04, 0x04, 0x78},  // 'n'
    {0x38, 0x44, 0x44, 0x44, 0x38},  // 'o'
    {0x7C, 0x14, 0x14, 0x14, 0x08},  // 'p'
    {0x08, 0x14, 0x14, 0x18, 0x7C},  // 'q'
    {0x7C, 0x08, 0x04, 0x04, 0x08},  // 'r'
    {0x48, 0x54, 0x54, 0x54, 0x20},  // 's'
    {0x04, 0x3F, 0x44, 0x40, 0x20},  // 't'
    {0x3C, 0x40, 0x40, 0x20, 0x7C},  // 'u'
    {0x1C, 0x20, 0x40, 0x20, 0x1C},  // 'v'
    {0x3C, 0x40, 0x30, 0x40, 0x3C},  // 'w'
    {0x44, 0x28, 0x10, 0x28, 0x44},  // 'x'
    {0x0C, 0x50, 0x50, 0x50, 0x3C},  // 'y'
    {0x44, 0x64, 0x54, 0x4C, 0x44},  // 'z'
    {0x00, 0x08, 0x36, 0x41, 0x00},  // '{'
    {0x00, 0x00, 0x7F, 0x00, 0x00},  // '|'
    {0x00, 0x41, 0x36, 0x08, 0x00},  // '}'
    {0x08, 0x04, 0x08, 0x10, 0x08},  // '~'
};

uint16_t readU16Le(const uint8_t* p) { return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8); }
uint32_t readU32Le(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}
int32_t readI32Le(const uint8_t* p) { return static_cast<int32_t>(readU32Le(p)); }
uint32_t readU32Be(const uint8_t* p) {
  return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

uint8_t rgbToGray4(uint8_t r, uint8_t g, uint8_t b) {
  const uint32_t lum = (77u * r + 150u * g + 29u * b) >> 8;
  return static_cast<uint8_t>(std::min<uint32_t>(15u, lum >> 4));
}

void setSpritePixel(uint8_t* pxBuf, uint8_t* alphaBuf, int w, int x, int y, uint8_t gray4, bool opaque) {
  const size_t idx = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
  const size_t byteIdx = idx >> 1;
  if ((idx & 1u) == 0u) {
    pxBuf[byteIdx] = static_cast<uint8_t>((pxBuf[byteIdx] & 0xF0u) | (gray4 & 0x0Fu));
  } else {
    pxBuf[byteIdx] = static_cast<uint8_t>((pxBuf[byteIdx] & 0x0Fu) | ((gray4 & 0x0Fu) << 4));
  }
  if (alphaBuf && opaque) {
    alphaBuf[idx >> 3] |= static_cast<uint8_t>(0x80u >> (idx & 7u));
  }
}

uint8_t paethPredictor(int a, int b, int c) {
  const int p = a + b - c;
  const int pa = std::abs(p - a);
  const int pb = std::abs(p - b);
  const int pc = std::abs(p - c);
  if (pa <= pb && pa <= pc) return static_cast<uint8_t>(a);
  if (pb <= pc) return static_cast<uint8_t>(b);
  return static_cast<uint8_t>(c);
}

uint8_t read4bppFromFlat(const uint8_t* buf, int physW, int px, int py) {
  const size_t idx = static_cast<size_t>(py) * static_cast<size_t>(physW) + static_cast<size_t>(px);
  const uint8_t b = buf[idx >> 1];
  return (idx & 1u) == 0u ? (b & 0x0Fu) : ((b >> 4) & 0x0Fu);
}
}  // namespace

void AppDisplayPipeline::Sprite::release() {
  if (ownerArena) {
    if (pixels4bpp) ownerArena->free(pixels4bpp);
    if (alpha1bpp) ownerArena->free(alpha1bpp);
  }
  pixels4bpp = nullptr;
  alpha1bpp = nullptr;
  ownerArena = nullptr;
  width = 0;
  height = 0;
  hasAlpha = false;
}

AppDisplayPipeline::~AppDisplayPipeline() { deinit(); }

bool AppDisplayPipeline::init(int physicalWidth, int physicalHeight) {
  deinit();
  if (physicalWidth <= 0 || physicalHeight <= 0) return false;
  physW_ = physicalWidth;
  physH_ = physicalHeight;
  virtualW_ = 0;
  virtualH_ = 0;
  updateVirtualMapping();

  const size_t totalPixels = static_cast<size_t>(physW_) * static_cast<size_t>(physH_);
  bufferBytes_ = (totalPixels + 1u) / 2u;

  HalMemory::PsramBuffer back = HalMemory::allocatePsram(bufferBytes_);
  HalMemory::PsramBuffer front = HalMemory::allocatePsram(bufferBytes_);
  if (back && front) {
    backBuffer_ = back.release();
    frontBuffer_ = front.release();
    ownsPsramBuffers_ = true;
    ownsMallocBuffers_ = false;
  } else {
    back.reset();
    front.reset();
#if defined(SIMULATOR) || defined(INKADE_HOST_TEST)
    backBuffer_ = static_cast<uint8_t*>(std::malloc(bufferBytes_));
    frontBuffer_ = static_cast<uint8_t*>(std::malloc(bufferBytes_));
    if (backBuffer_ && frontBuffer_) {
      ownsPsramBuffers_ = false;
      ownsMallocBuffers_ = true;
    } else {
      std::free(backBuffer_);
      std::free(frontBuffer_);
      backBuffer_ = nullptr;
      frontBuffer_ = nullptr;
      LOG_ERR("DISP", "Failed to allocate %u byte display buffers", static_cast<unsigned>(bufferBytes_ * 2));
      return false;
    }
#else
    LOG_ERR("DISP", "Failed to allocate %u byte PSRAM display buffers", static_cast<unsigned>(bufferBytes_ * 2));
    return false;
#endif
  }

  std::memset(backBuffer_, 0xFF, bufferBytes_);
  std::memset(frontBuffer_, 0xFF, bufferBytes_);
  stats_ = RefreshStats{};
  markAllDirty();
  return true;
}

bool AppDisplayPipeline::resize(int physicalWidth, int physicalHeight) {
  if (physicalWidth == physW_ && physicalHeight == physH_ && isInitialized()) return true;
  const int savedVw = virtualW_;
  const int savedVh = virtualH_;
  const int savedAutoClean = autoCleanInterval_;
  if (!init(physicalWidth, physicalHeight)) return false;
  autoCleanInterval_ = savedAutoClean;
  if (savedVw > 0 && savedVh > 0) {
    setVirtualSize(savedVw, savedVh);
  }
  return true;
}

void AppDisplayPipeline::deinit() {
  if (ownsPsramBuffers_) {
    if (backBuffer_) {
      HalMemory::PsramBuffer b(backBuffer_);
      b.reset();
    }
    if (frontBuffer_) {
      HalMemory::PsramBuffer f(frontBuffer_);
      f.reset();
    }
  } else if (ownsMallocBuffers_) {
    std::free(backBuffer_);
    std::free(frontBuffer_);
  }
  backBuffer_ = nullptr;
  frontBuffer_ = nullptr;
  ownsPsramBuffers_ = false;
  ownsMallocBuffers_ = false;
  bufferBytes_ = 0;
  physW_ = 0;
  physH_ = 0;
  hasDirty_ = false;
  toastText_.clear();
}

void AppDisplayPipeline::updateVirtualMapping() {
  if (virtualW_ > 0 && virtualH_ > 0 && physW_ > 0 && physH_ > 0) {
    scale_ = std::max(1, std::min(physW_ / virtualW_, physH_ / virtualH_));
    offsetX_ = (physW_ - virtualW_ * scale_) / 2;
    offsetY_ = (physH_ - virtualH_ * scale_) / 2;
  } else {
    scale_ = 1;
    offsetX_ = 0;
    offsetY_ = 0;
  }
}

bool AppDisplayPipeline::setVirtualSize(int width, int height) {
  if (width <= 0 || height <= 0) {
    virtualW_ = 0;
    virtualH_ = 0;
  } else {
    virtualW_ = width;
    virtualH_ = height;
  }
  updateVirtualMapping();
  markAllDirty();
  return true;
}

void AppDisplayPipeline::markDirtyPhysicalRect(int px, int py, int pw, int ph) {
  if (pw <= 0 || ph <= 0 || physW_ <= 0 || physH_ <= 0) return;
  const int x0 = std::max(0, px);
  const int y0 = std::max(0, py);
  const int x1 = std::min(physW_ - 1, px + pw - 1);
  const int y1 = std::min(physH_ - 1, py + ph - 1);
  if (x0 > x1 || y0 > y1) return;

  if (!hasDirty_) {
    dirtyMinX_ = x0;
    dirtyMinY_ = y0;
    dirtyMaxX_ = x1;
    dirtyMaxY_ = y1;
    hasDirty_ = true;
  } else {
    dirtyMinX_ = std::min(dirtyMinX_, x0);
    dirtyMinY_ = std::min(dirtyMinY_, y0);
    dirtyMaxX_ = std::max(dirtyMaxX_, x1);
    dirtyMaxY_ = std::max(dirtyMaxY_, y1);
  }
}

void AppDisplayPipeline::markAllDirty() {
  if (physW_ > 0 && physH_ > 0) {
    dirtyMinX_ = 0;
    dirtyMinY_ = 0;
    dirtyMaxX_ = physW_ - 1;
    dirtyMaxY_ = physH_ - 1;
    hasDirty_ = true;
  }
}

void AppDisplayPipeline::setPhysicalPixel(int px, int py, uint8_t color) {
  if (px < 0 || py < 0 || px >= physW_ || py >= physH_) return;
  const uint8_t c = color & 0x0Fu;
  const size_t idx = static_cast<size_t>(py) * static_cast<size_t>(physW_) + static_cast<size_t>(px);
  const size_t byteIdx = idx >> 1;
  if ((idx & 1u) == 0u) {
    backBuffer_[byteIdx] = static_cast<uint8_t>((backBuffer_[byteIdx] & 0xF0u) | c);
  } else {
    backBuffer_[byteIdx] = static_cast<uint8_t>((backBuffer_[byteIdx] & 0x0Fu) | (c << 4));
  }
}

uint8_t AppDisplayPipeline::getPhysicalPixel(int px, int py) const {
  if (px < 0 || py < 0 || px >= physW_ || py >= physH_) return 15;
  return read4bppFromFlat(backBuffer_, physW_, px, py);
}

void AppDisplayPipeline::drawScaledLogicalPixel(int lx, int ly, uint8_t color) {
  const int lw = logicalWidth();
  const int lh = logicalHeight();
  if (lx < 0 || ly < 0 || lx >= lw || ly >= lh) return;
  if (scale_ == 1 && offsetX_ == 0 && offsetY_ == 0) {
    setPhysicalPixel(lx, ly, color);
    markDirtyPhysicalRect(lx, ly, 1, 1);
    return;
  }
  const int px0 = offsetX_ + lx * scale_;
  const int py0 = offsetY_ + ly * scale_;
  for (int dy = 0; dy < scale_; ++dy) {
    for (int dx = 0; dx < scale_; ++dx) {
      setPhysicalPixel(px0 + dx, py0 + dy, color);
    }
  }
  markDirtyPhysicalRect(px0, py0, scale_, scale_);
}

void AppDisplayPipeline::clear(uint8_t color) {
  if (!backBuffer_) return;
  const uint8_t c = color > 15 ? 15 : color;
  const uint8_t packed = static_cast<uint8_t>(c | (c << 4));
  std::memset(backBuffer_, packed, bufferBytes_);
  markAllDirty();
}

void AppDisplayPipeline::setPixel(int x, int y, uint8_t color) {
  if (!backBuffer_) return;
  drawScaledLogicalPixel(x, y, color > 15 ? 15 : color);
}

int AppDisplayPipeline::getPixel(int x, int y) const {
  if (!backBuffer_) return -1;
  if (x < 0 || y < 0 || x >= logicalWidth() || y >= logicalHeight()) return -1;
  return getPhysicalPixel(offsetX_ + x * scale_, offsetY_ + y * scale_);
}

void AppDisplayPipeline::drawLine(int x1, int y1, int x2, int y2, uint8_t color) {
  if (!backBuffer_) return;
  const uint8_t c = color > 15 ? 15 : color;
  int dx = std::abs(x2 - x1);
  int sx = (x1 < x2) ? 1 : -1;
  int dy = -std::abs(y2 - y1);
  int sy = (y1 < y2) ? 1 : -1;
  int err = dx + dy;
  while (true) {
    drawScaledLogicalPixel(x1, y1, c);
    if (x1 == x2 && y1 == y2) break;
    const int e2 = 2 * err;
    if (e2 >= dy) {
      err += dy;
      x1 += sx;
    }
    if (e2 <= dx) {
      err += dx;
      y1 += sy;
    }
  }
}

void AppDisplayPipeline::drawRect(int x, int y, int w, int h, uint8_t color, bool filled) {
  if (!backBuffer_ || w <= 0 || h <= 0) return;
  const uint8_t c = color > 15 ? 15 : color;
  if (filled) {
    const int x0 = std::max(0, x);
    const int y0 = std::max(0, y);
    const int x1 = std::min(logicalWidth() - 1, x + w - 1);
    const int y1 = std::min(logicalHeight() - 1, y + h - 1);
    if (x0 > x1 || y0 > y1) return;
    const int px0 = offsetX_ + x0 * scale_;
    const int py0 = offsetY_ + y0 * scale_;
    const int pw = (x1 - x0 + 1) * scale_;
    const int ph = (y1 - y0 + 1) * scale_;
    for (int py = py0; py < py0 + ph; ++py) {
      for (int px = px0; px < px0 + pw; ++px) {
        setPhysicalPixel(px, py, c);
      }
    }
    markDirtyPhysicalRect(px0, py0, pw, ph);
    return;
  }
  drawLine(x, y, x + w - 1, y, c);
  drawLine(x, y + h - 1, x + w - 1, y + h - 1, c);
  if (h > 2) {
    drawLine(x, y + 1, x, y + h - 2, c);
    drawLine(x + w - 1, y + 1, x + w - 1, y + h - 2, c);
  }
}

void AppDisplayPipeline::drawRoundRect(int x, int y, int w, int h, int radius, uint8_t color, bool filled) {
  if (!backBuffer_ || w <= 0 || h <= 0) return;
  const int r = std::clamp(radius, 0, std::min(w, h) / 2);
  if (r <= 0) {
    drawRect(x, y, w, h, color, filled);
    return;
  }
  const uint8_t c = color > 15 ? 15 : color;

  if (filled) {
    drawRect(x + r, y, w - 2 * r, h, c, true);
    int cxL = x + r;
    int cxR = x + w - r - 1;
    int cyT = y + r;
    int cyB = y + h - r - 1;
    for (int dy = -r; dy <= 0; ++dy) {
      int dx = 0;
      while ((dx + 1) * (dx + 1) + dy * dy <= r * r) ++dx;
      drawLine(cxL - dx, cyT + dy, cxL, cyT + dy, c);
      drawLine(cxR, cyT + dy, cxR + dx, cyT + dy, c);
      drawLine(cxL - dx, cyB - dy, cxL, cyB - dy, c);
      drawLine(cxR, cyB - dy, cxR + dx, cyB - dy, c);
    }
    drawRect(x, y + r + 1, r, h - 2 * r - 2, c, true);
    drawRect(x + w - r, y + r + 1, r, h - 2 * r - 2, c, true);
    return;
  }

  drawLine(x + r, y, x + w - r - 1, y, c);
  drawLine(x + r, y + h - 1, x + w - r - 1, y + h - 1, c);
  drawLine(x, y + r, x, y + h - r - 1, c);
  drawLine(x + w - 1, y + r, x + w - 1, y + h - r - 1, c);

  int px = r;
  int py = 0;
  int err = 1 - r;
  const int cxL = x + r;
  const int cxR = x + w - r - 1;
  const int cyT = y + r;
  const int cyB = y + h - r - 1;
  while (px >= py) {
    drawScaledLogicalPixel(cxL - px, cyT - py, c);
    drawScaledLogicalPixel(cxL - py, cyT - px, c);
    drawScaledLogicalPixel(cxR + px, cyT - py, c);
    drawScaledLogicalPixel(cxR + py, cyT - px, c);
    drawScaledLogicalPixel(cxL - px, cyB + py, c);
    drawScaledLogicalPixel(cxL - py, cyB + px, c);
    drawScaledLogicalPixel(cxR + px, cyB + py, c);
    drawScaledLogicalPixel(cxR + py, cyB + px, c);
    ++py;
    if (err < 0) {
      err += 2 * py + 1;
    } else {
      --px;
      err += 2 * (py - px + 1);
    }
  }
}

void AppDisplayPipeline::drawCircle(int cx, int cy, int radius, uint8_t color, bool filled) {
  if (!backBuffer_ || radius < 0) return;
  const uint8_t c = color > 15 ? 15 : color;
  if (radius == 0) {
    drawScaledLogicalPixel(cx, cy, c);
    return;
  }

  int x = radius;
  int y = 0;
  int err = 1 - radius;
  while (x >= y) {
    if (filled) {
      drawLine(cx - x, cy + y, cx + x, cy + y, c);
      drawLine(cx - x, cy - y, cx + x, cy - y, c);
      drawLine(cx - y, cy + x, cx + y, cy + x, c);
      drawLine(cx - y, cy - x, cx + y, cy - x, c);
    } else {
      drawScaledLogicalPixel(cx + x, cy + y, c);
      drawScaledLogicalPixel(cx - x, cy + y, c);
      drawScaledLogicalPixel(cx + x, cy - y, c);
      drawScaledLogicalPixel(cx - x, cy - y, c);
      drawScaledLogicalPixel(cx + y, cy + x, c);
      drawScaledLogicalPixel(cx - y, cy + x, c);
      drawScaledLogicalPixel(cx + y, cy - x, c);
      drawScaledLogicalPixel(cx - y, cy - x, c);
    }
    ++y;
    if (err < 0) {
      err += 2 * y + 1;
    } else {
      --x;
      err += 2 * (y - x + 1);
    }
  }
}

void AppDisplayPipeline::drawTriangle(int x1, int y1, int x2, int y2, int x3, int y3, uint8_t color, bool filled) {
  if (!backBuffer_) return;
  const uint8_t c = color > 15 ? 15 : color;
  if (!filled) {
    drawLine(x1, y1, x2, y2, c);
    drawLine(x2, y2, x3, y3, c);
    drawLine(x3, y3, x1, y1, c);
    return;
  }

  if (y1 > y2) {
    std::swap(y1, y2);
    std::swap(x1, x2);
  }
  if (y2 > y3) {
    std::swap(y2, y3);
    std::swap(x2, x3);
  }
  if (y1 > y2) {
    std::swap(y1, y2);
    std::swap(x1, x2);
  }
  if (y1 == y3) {
    const int minX = std::min({x1, x2, x3});
    const int maxX = std::max({x1, x2, x3});
    drawLine(minX, y1, maxX, y1, c);
    return;
  }

  const auto interpX = [](int xa, int ya, int xb, int yb, int y) -> int {
    if (yb == ya) return xa;
    return xa + (xb - xa) * (y - ya) / (yb - ya);
  };

  for (int y = y1; y <= y3; ++y) {
    const int xa = interpX(x1, y1, x3, y3, y);
    const int xb = (y < y2) ? interpX(x1, y1, x2, y2, y) : interpX(x2, y2, x3, y3, y);
    drawLine(std::min(xa, xb), y, std::max(xa, xb), y, c);
  }
}

int AppDisplayPipeline::drawText(int x, int y, const char* utf8, int fontId, int textScale, uint8_t color,
                                 GfxRenderer* renderer) {
  if (!backBuffer_ || !utf8 || utf8[0] == '\0') return 0;
  const uint8_t fg = color > 15 ? 15 : color;

  if (fontId >= 0 && renderer != nullptr && renderer->ensureFontLoaded(fontId)) {
    const auto& fontMap = renderer->getFontMap();
    auto it = fontMap.find(fontId);
    if (it != fontMap.end()) {
      const EpdFontFamily& family = it->second;
      renderer->ensureSdCardFontReady(fontId, utf8);
      int32_t advanceFp = 0;
      int penX = x;
      const int ascender = renderer->getFontAscenderSize(fontId);
      const int baseY = y + ascender;
      const auto* ptr = reinterpret_cast<const unsigned char*>(utf8);
      uint32_t prevCp = 0;
      uint32_t cp = 0;
      while ((cp = utf8NextCodepoint(&ptr)) != 0) {
        if (prevCp != 0) {
          advanceFp += family.getKerning(prevCp, cp);
        }
        penX = x + fp4::toPixel(advanceFp);
        EpdGlyph scratch{};
        GlyphBitmapSource source{};
        const EpdGlyph* glyph = family.getGlyphMetrics(cp, scratch, EpdFontFamily::REGULAR, &source);
        if (glyph) {
          const uint8_t* bmp = renderer->getGlyphBitmap(source, glyph);
          const int gw = glyph->width;
          const int gh = glyph->height;
          const int gx0 = penX + glyph->left;
          const int gy0 = baseY - glyph->top;
          if (source.index == GlyphBitmapSource::SOLID) {
            drawRect(gx0, gy0, gw, gh, fg, true);
          } else if (bmp) {
            const bool twoBit = source.font && source.font->is2Bit;
            for (int gy = 0; gy < gh; ++gy) {
              for (int gx = 0; gx < gw; ++gx) {
                const int bitIdx = gy * gw + gx;
                if (twoBit) {
                  const uint8_t lvl = (bmp[bitIdx >> 2] >> (6 - (bitIdx & 3) * 2)) & 3u;
                  if (lvl == 0) continue;
                  if (lvl == 3) {
                    drawScaledLogicalPixel(gx0 + gx, gy0 + gy, fg);
                  } else {
                    const int bg = getPixel(gx0 + gx, gy0 + gy);
                    const int b = bg >= 0 ? bg : 15;
                    const uint8_t blended = static_cast<uint8_t>((b * (3 - lvl) + fg * lvl) / 3);
                    drawScaledLogicalPixel(gx0 + gx, gy0 + gy, blended);
                  }
                } else {
                  const bool ink = ((bmp[bitIdx >> 3] >> (7 - (bitIdx & 7))) & 1u) != 0;
                  if (ink) {
                    drawScaledLogicalPixel(gx0 + gx, gy0 + gy, fg);
                  }
                }
              }
            }
          }
          advanceFp += glyph->advanceX;
        }
        prevCp = cp;
      }
      return fp4::toPixel(advanceFp);
    }
  }

  // Fallback / "mono": crisp built-in 5x7 ASCII pixel font scaled by textScale
  const int sc = std::max(1, textScale);
  int curX = x;
  const int charAdvance = 6 * sc;
  for (const auto* p = reinterpret_cast<const unsigned char*>(utf8); *p != '\0'; ++p) {
    unsigned char ch = *p;
    if (ch < 0x20 || ch > 0x7E) ch = '?';
    const uint8_t* cols = kFont5x7[ch - 0x20];
    for (int col = 0; col < 5; ++col) {
      const uint8_t bits = cols[col];
      for (int row = 0; row < 7; ++row) {
        if (bits & (1u << row)) {
          if (sc == 1) {
            drawScaledLogicalPixel(curX + col, y + row, fg);
          } else {
            drawRect(curX + col * sc, y + row * sc, sc, sc, fg, true);
          }
        }
      }
    }
    curX += charAdvance;
  }
  return curX - x;
}

void AppDisplayPipeline::measureText(const char* utf8, int fontId, int textScale, GfxRenderer* renderer, int& outW,
                                       int& outH) const {
  if (!utf8 || utf8[0] == '\0') {
    outW = 0;
    outH = (fontId >= 0 && renderer) ? renderer->getLineHeight(fontId) : (8 * std::max(1, textScale));
    return;
  }
  if (fontId >= 0 && renderer != nullptr && renderer->ensureFontLoaded(fontId)) {
    outW = renderer->getTextWidth(fontId, utf8);
    outH = renderer->getLineHeight(fontId);
    return;
  }
  const int sc = std::max(1, textScale);
  size_t len = 0;
  const auto* ptr = reinterpret_cast<const unsigned char*>(utf8);
  while (utf8NextCodepoint(&ptr) != 0) ++len;
  outW = static_cast<int>(len) * 6 * sc;
  outH = 8 * sc;
}

bool AppDisplayPipeline::loadImage(const uint8_t* fileBytes, size_t fileLen, InkadeArena& arena,
                                   Sprite& outSprite) const {
  outSprite.release();
  if (!fileBytes || fileLen < 8) return false;

  // Try BMP ("BM")
  if (fileBytes[0] == 'B' && fileBytes[1] == 'M' && fileLen >= 54) {
    const uint32_t pixOffset = readU32Le(fileBytes + 10);
    const uint32_t dibSize = readU32Le(fileBytes + 14);
    if (dibSize < 40 || pixOffset >= fileLen) return false;
    const int32_t w = readI32Le(fileBytes + 18);
    const int32_t hSigned = readI32Le(fileBytes + 22);
    const uint16_t bpp = readU16Le(fileBytes + 28);
    const uint32_t compression = readU32Le(fileBytes + 30);
    const bool topDown = hSigned < 0;
    const int32_t h = topDown ? -hSigned : hSigned;
    if (w <= 0 || h <= 0 || w > 512 || h > 512 || compression != 0) return false;
    if (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32) return false;

    const size_t totalPx = static_cast<size_t>(w) * static_cast<size_t>(h);
    const size_t pxBytes = (totalPx + 1u) / 2u;
    const bool hasAlpha = (bpp == 32);
    const size_t alphaBytes = hasAlpha ? ((totalPx + 7u) / 8u) : 0;

    uint8_t* pxBuf = static_cast<uint8_t*>(arena.alloc(pxBytes));
    uint8_t* alphaBuf = hasAlpha ? static_cast<uint8_t*>(arena.alloc(alphaBytes)) : nullptr;
    if (!pxBuf || (hasAlpha && !alphaBuf)) {
      arena.free(pxBuf);
      arena.free(alphaBuf);
      return false;
    }
    std::memset(pxBuf, 0xFF, pxBytes);
    if (alphaBuf) std::memset(alphaBuf, 0, alphaBytes);

    const uint8_t* palette = fileBytes + 14 + dibSize;
    const size_t paletteAvail = (pixOffset > 14 + dibSize) ? (pixOffset - 14 - dibSize) / 4u : 0;
    const size_t rowStride = ((static_cast<size_t>(w) * bpp + 31u) / 32u) * 4u;
    if (pixOffset + rowStride * static_cast<size_t>(h) > fileLen) {
      arena.free(pxBuf);
      arena.free(alphaBuf);
      return false;
    }

    for (int y = 0; y < h; ++y) {
      const int srcRowIdx = topDown ? y : (h - 1 - y);
      const uint8_t* row = fileBytes + pixOffset + static_cast<size_t>(srcRowIdx) * rowStride;
      for (int x = 0; x < w; ++x) {
        uint8_t gray4 = 15;
        bool opaque = true;
        if (bpp == 1) {
          const uint8_t idx = (row[x >> 3] >> (7 - (x & 7))) & 1u;
          if (idx < paletteAvail) {
            gray4 = rgbToGray4(palette[idx * 4 + 2], palette[idx * 4 + 1], palette[idx * 4 + 0]);
          } else {
            gray4 = idx ? 15 : 0;
          }
        } else if (bpp == 4) {
          const uint8_t idx = (x & 1) ? (row[x >> 1] & 0x0Fu) : (row[x >> 1] >> 4);
          if (idx < paletteAvail) {
            gray4 = rgbToGray4(palette[idx * 4 + 2], palette[idx * 4 + 1], palette[idx * 4 + 0]);
          } else {
            gray4 = idx;
          }
        } else if (bpp == 8) {
          const uint8_t idx = row[x];
          if (idx < paletteAvail) {
            gray4 = rgbToGray4(palette[idx * 4 + 2], palette[idx * 4 + 1], palette[idx * 4 + 0]);
          } else {
            gray4 = idx >> 4;
          }
        } else if (bpp == 24) {
          gray4 = rgbToGray4(row[x * 3 + 2], row[x * 3 + 1], row[x * 3 + 0]);
        } else if (bpp == 32) {
          gray4 = rgbToGray4(row[x * 4 + 2], row[x * 4 + 1], row[x * 4 + 0]);
          opaque = row[x * 4 + 3] >= 128;
        }
        setSpritePixel(pxBuf, alphaBuf, w, x, y, gray4, opaque);
      }
    }

    outSprite.width = static_cast<uint16_t>(w);
    outSprite.height = static_cast<uint16_t>(h);
    outSprite.hasAlpha = hasAlpha;
    outSprite.pixels4bpp = pxBuf;
    outSprite.alpha1bpp = alphaBuf;
    outSprite.ownerArena = &arena;
    return true;
  }

  // Try PNG
  static constexpr uint8_t kPngSig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  if (std::memcmp(fileBytes, kPngSig, 8) != 0) return false;

  uint32_t w = 0;
  uint32_t h = 0;
  uint8_t bitDepth = 0;
  uint8_t colorType = 0;
  uint8_t interlace = 0;
  uint8_t palette[256 * 3] = {};
  size_t paletteEntries = 0;
  uint8_t trns[256];
  std::memset(trns, 0xFF, sizeof(trns));
  bool hasTrns = false;

  std::vector<uint8_t> idatConcat;
  size_t pos = 8;
  while (pos + 12 <= fileLen) {
    const uint32_t chunkLen = readU32Be(fileBytes + pos);
    const uint8_t* type = fileBytes + pos + 4;
    if (pos + 12 + chunkLen > fileLen) return false;
    const uint8_t* data = fileBytes + pos + 8;

    if (std::memcmp(type, "IHDR", 4) == 0 && chunkLen >= 13) {
      w = readU32Be(data);
      h = readU32Be(data + 4);
      bitDepth = data[8];
      colorType = data[9];
      interlace = data[12];
      if (w == 0 || h == 0 || w > 512 || h > 512 || interlace != 0) return false;
      if (colorType != 0 && colorType != 2 && colorType != 3 && colorType != 4 && colorType != 6) return false;
      if (bitDepth != 1 && bitDepth != 2 && bitDepth != 4 && bitDepth != 8) return false;
    } else if (std::memcmp(type, "PLTE", 4) == 0) {
      paletteEntries = std::min<size_t>(256, chunkLen / 3);
      std::memcpy(palette, data, paletteEntries * 3);
    } else if (std::memcmp(type, "tRNS", 4) == 0) {
      hasTrns = true;
      const size_t n = std::min<size_t>(sizeof(trns), chunkLen);
      std::memcpy(trns, data, n);
    } else if (std::memcmp(type, "IDAT", 4) == 0) {
      if (idatConcat.size() + chunkLen > 512 * 1024) return false;
      idatConcat.insert(idatConcat.end(), data, data + chunkLen);
    } else if (std::memcmp(type, "IEND", 4) == 0) {
      break;
    }
    pos += 12 + chunkLen;
  }

  if (w == 0 || h == 0 || idatConcat.empty()) return false;

  const uint32_t channels = (colorType == 0 || colorType == 3) ? 1
                            : (colorType == 4)                 ? 2
                            : (colorType == 2)                 ? 3
                                                               : 4;
  const uint32_t bppBits = channels * bitDepth;
  const size_t scanlineBytes = (static_cast<size_t>(w) * bppBits + 7u) / 8u;
  const size_t filterStep = std::max<size_t>(1, bppBits / 8u);
  const size_t rawBytes = (scanlineBytes + 1u) * static_cast<size_t>(h);
  if (rawBytes > 512 * 1024) return false;

  uint8_t* raw = static_cast<uint8_t*>(arena.alloc(rawBytes));
  if (!raw) return false;

  InflateStream inflater;
  if (!inflater.init(true)) {
    arena.free(raw);
    return false;
  }
  inflater.setZlibWrapped();
  inflater.setSource(idatConcat.data(), idatConcat.size());
  const bool inflatedOk = inflater.read(raw, rawBytes);
  inflater.deinit();
  if (!inflatedOk) {
    arena.free(raw);
    return false;
  }

  const size_t totalPx = static_cast<size_t>(w) * static_cast<size_t>(h);
  const size_t pxBytes = (totalPx + 1u) / 2u;
  const bool needAlpha = (colorType == 4 || colorType == 6 || (colorType == 3 && hasTrns));
  const size_t alphaBytes = needAlpha ? ((totalPx + 7u) / 8u) : 0;
  uint8_t* pxBuf = static_cast<uint8_t*>(arena.alloc(pxBytes));
  uint8_t* alphaBuf = needAlpha ? static_cast<uint8_t*>(arena.alloc(alphaBytes)) : nullptr;
  if (!pxBuf || (needAlpha && !alphaBuf)) {
    arena.free(pxBuf);
    arena.free(alphaBuf);
    arena.free(raw);
    return false;
  }
  std::memset(pxBuf, 0xFF, pxBytes);
  if (alphaBuf) std::memset(alphaBuf, 0, alphaBytes);

  uint8_t* prevRow = nullptr;
  for (uint32_t y = 0; y < h; ++y) {
    uint8_t* rowHdr = raw + static_cast<size_t>(y) * (scanlineBytes + 1u);
    const uint8_t filterType = rowHdr[0];
    uint8_t* row = rowHdr + 1;
    for (size_t i = 0; i < scanlineBytes; ++i) {
      const uint8_t a = (i >= filterStep) ? row[i - filterStep] : 0;
      const uint8_t b = prevRow ? prevRow[i] : 0;
      const uint8_t c = (prevRow && i >= filterStep) ? prevRow[i - filterStep] : 0;
      switch (filterType) {
        case 0:
          break;
        case 1:
          row[i] = static_cast<uint8_t>(row[i] + a);
          break;
        case 2:
          row[i] = static_cast<uint8_t>(row[i] + b);
          break;
        case 3:
          row[i] = static_cast<uint8_t>(row[i] + ((static_cast<int>(a) + static_cast<int>(b)) >> 1));
          break;
        case 4:
          row[i] = static_cast<uint8_t>(row[i] + paethPredictor(a, b, c));
          break;
        default:
          arena.free(pxBuf);
          arena.free(alphaBuf);
          arena.free(raw);
          return false;
      }
    }

    for (uint32_t x = 0; x < w; ++x) {
      uint8_t gray4 = 15;
      bool opaque = true;
      if (colorType == 0) {
        if (bitDepth == 8) {
          gray4 = row[x] >> 4;
        } else {
          const uint32_t ppByte = 8 / bitDepth;
          const uint8_t shift = static_cast<uint8_t>((ppByte - 1 - (x % ppByte)) * bitDepth);
          const uint8_t mask = static_cast<uint8_t>((1u << bitDepth) - 1u);
          const uint8_t sample = (row[x / ppByte] >> shift) & mask;
          gray4 = static_cast<uint8_t>(sample * 15u / mask);
        }
      } else if (colorType == 3) {
        uint8_t idx = 0;
        if (bitDepth == 8) {
          idx = row[x];
        } else {
          const uint32_t ppByte = 8 / bitDepth;
          const uint8_t shift = static_cast<uint8_t>((ppByte - 1 - (x % ppByte)) * bitDepth);
          const uint8_t mask = static_cast<uint8_t>((1u << bitDepth) - 1u);
          idx = (row[x / ppByte] >> shift) & mask;
        }
        if (idx < paletteEntries) {
          gray4 = rgbToGray4(palette[idx * 3], palette[idx * 3 + 1], palette[idx * 3 + 2]);
          if (hasTrns) opaque = trns[idx] >= 128;
        }
      } else if (colorType == 2) {
        gray4 = rgbToGray4(row[x * 3], row[x * 3 + 1], row[x * 3 + 2]);
      } else if (colorType == 4) {
        gray4 = row[x * 2] >> 4;
        opaque = row[x * 2 + 1] >= 128;
      } else if (colorType == 6) {
        gray4 = rgbToGray4(row[x * 4], row[x * 4 + 1], row[x * 4 + 2]);
        opaque = row[x * 4 + 3] >= 128;
      }
      setSpritePixel(pxBuf, alphaBuf, static_cast<int>(w), static_cast<int>(x), static_cast<int>(y), gray4, opaque);
    }
    prevRow = row;
  }

  arena.free(raw);
  outSprite.width = static_cast<uint16_t>(w);
  outSprite.height = static_cast<uint16_t>(h);
  outSprite.hasAlpha = needAlpha;
  outSprite.pixels4bpp = pxBuf;
  outSprite.alpha1bpp = alphaBuf;
  outSprite.ownerArena = &arena;
  return true;
}

void AppDisplayPipeline::drawSprite(const Sprite& sprite, int x, int y, bool flipX, bool flipY, int transparentColor) {
  if (!backBuffer_ || !sprite.pixels4bpp || sprite.width == 0 || sprite.height == 0) return;
  for (int sy = 0; sy < sprite.height; ++sy) {
    const int srcY = flipY ? (sprite.height - 1 - sy) : sy;
    for (int sx = 0; sx < sprite.width; ++sx) {
      const int srcX = flipX ? (sprite.width - 1 - sx) : sx;
      const size_t idx = static_cast<size_t>(srcY) * sprite.width + srcX;
      if (sprite.hasAlpha && sprite.alpha1bpp) {
        const bool opaque = ((sprite.alpha1bpp[idx >> 3] >> (7 - (idx & 7))) & 1u) != 0;
        if (!opaque) continue;
      }
      const uint8_t b = sprite.pixels4bpp[idx >> 1];
      const uint8_t c = (idx & 1u) == 0u ? (b & 0x0Fu) : ((b >> 4) & 0x0Fu);
      if (transparentColor >= 0 && c == (transparentColor & 0x0Fu)) continue;
      drawScaledLogicalPixel(x + sx, y + sy, c);
    }
  }
}

void AppDisplayPipeline::setToastOverlay(const char* text) {
  toastText_ = text ? text : "";
}

void AppDisplayPipeline::clearToastOverlay() {
  toastText_.clear();
}

bool AppDisplayPipeline::computeChangedPhysicalBounds(int& outMinX, int& outMinY, int& outMaxX, int& outMaxY) const {
  if (!hasDirty_ || dirtyMinX_ > dirtyMaxX_ || dirtyMinY_ > dirtyMaxY_) return false;
  const int x0 = std::max(0, dirtyMinX_);
  const int y0 = std::max(0, dirtyMinY_);
  const int x1 = std::min(physW_ - 1, dirtyMaxX_);
  const int y1 = std::min(physH_ - 1, dirtyMaxY_);

  int cMinX = physW_;
  int cMinY = physH_;
  int cMaxX = -1;
  int cMaxY = -1;

  for (int py = y0; py <= y1; ++py) {
    for (int px = x0; px <= x1; ++px) {
      if (read4bppFromFlat(backBuffer_, physW_, px, py) != read4bppFromFlat(frontBuffer_, physW_, px, py)) {
        cMinX = std::min(cMinX, px);
        cMinY = std::min(cMinY, py);
        cMaxX = std::max(cMaxX, px);
        cMaxY = std::max(cMaxY, py);
      }
    }
  }

  if (cMaxX < cMinX || cMaxY < cMinY) return false;
  outMinX = cMinX;
  outMinY = cMinY;
  outMaxX = cMaxX;
  outMaxY = cMaxY;
  return true;
}

void AppDisplayPipeline::copyBackToFront(int minX, int minY, int maxX, int maxY) {
  for (int py = minY; py <= maxY; ++py) {
    for (int px = minX; px <= maxX; ++px) {
      const size_t idx = static_cast<size_t>(py) * static_cast<size_t>(physW_) + static_cast<size_t>(px);
      const size_t byteIdx = idx >> 1;
      const uint8_t c = read4bppFromFlat(backBuffer_, physW_, px, py);
      if ((idx & 1u) == 0u) {
        frontBuffer_[byteIdx] = static_cast<uint8_t>((frontBuffer_[byteIdx] & 0xF0u) | c);
      } else {
        frontBuffer_[byteIdx] = static_cast<uint8_t>((frontBuffer_[byteIdx] & 0x0Fu) | (c << 4));
      }
    }
  }
}

void AppDisplayPipeline::blitPhysicalToBw(GfxRenderer& renderer, int minX, int minY, int maxX, int maxY) const {
  if (minX > maxX || minY > maxY) {
    minX = 0;
    minY = 0;
    maxX = physW_ - 1;
    maxY = physH_ - 1;
  }
  if (minX == 0 && minY == 0 && maxX == physW_ - 1 && maxY == physH_ - 1) {
    renderer.clearScreen(0xFF);
  }
  for (int py = minY; py <= maxY; ++py) {
    const uint8_t* bayerRow = kBayer4x4[py & 3];
    for (int px = minX; px <= maxX; ++px) {
      const uint8_t gray = read4bppFromFlat(frontBuffer_, physW_, px, py);
      bool blackInk = false;
      if (gray == 0) {
        blackInk = true;
      } else if (gray < 15) {
        blackInk = (gray < bayerRow[px & 3]);
      }
      renderer.drawPixel(px, py, blackInk);
    }
  }
  drawToastIntoRenderer(renderer);
}

void AppDisplayPipeline::blitFrontToGrayPlane(GfxRenderer& renderer, bool msb, bool absolute) const {
  renderer.clearScreen(absolute ? 0xFF : 0x00);
  for (int py = 0; py < physH_; ++py) {
    for (int px = 0; px < physW_; ++px) {
      const uint8_t gray4 = read4bppFromFlat(frontBuffer_, physW_, px, py);
      // Map 0..15 -> 2-bit level: 0=black, 1=dark gray, 2=light gray, 3=white
      const uint8_t level = (gray4 <= 2) ? 0 : (gray4 <= 7) ? 1 : (gray4 <= 12) ? 2 : 3;
      const auto pixel = grayPlanePixel(level, msb, absolute);
      if (pixel.write) {
        renderer.drawPixel(px, py, pixel.black);
      }
    }
  }
}

void AppDisplayPipeline::drawToastIntoRenderer(GfxRenderer& renderer) const {
  if (toastText_.empty()) return;
  const int boxW = std::min(physW_ - 24, std::max(140, static_cast<int>(toastText_.size()) * 9 + 24));
  const int boxH = 34;
  const int bx = (physW_ - boxW) / 2;
  const int by = physH_ - boxH - 14;
  renderer.fillRect(bx, by, boxW, boxH, true);
  renderer.drawRect(bx + 2, by + 2, boxW - 4, boxH - 4, false);
  const auto& fonts = renderer.getFontMap();
  if (!fonts.empty()) {
    const int fontId = fonts.begin()->first;
    const int tw = renderer.getTextWidth(fontId, toastText_.c_str());
    const int th = renderer.getLineHeight(fontId);
    renderer.drawText(fontId, bx + std::max(6, (boxW - tw) / 2), by + std::max(2, (boxH - th) / 2),
                      toastText_.c_str(), false);
  }
}

AppDisplayPipeline::RefreshOutcome AppDisplayPipeline::present(GfxRenderer* renderer, RefreshHint hint) {
  if (!isInitialized()) return RefreshOutcome::SkippedUnchanged;

  int cMinX = 0, cMinY = 0, cMaxX = -1, cMaxY = -1;
  const bool changed = computeChangedPhysicalBounds(cMinX, cMinY, cMaxX, cMaxY);

  if (!changed && hint != RefreshHint::FullClean) {
    hasDirty_ = false;
    dirtyMinX_ = 0;
    dirtyMinY_ = 0;
    dirtyMaxX_ = -1;
    dirtyMaxY_ = -1;
    ++stats_.skippedCount;
    return RefreshOutcome::SkippedUnchanged;
  }

  if (changed) {
    copyBackToFront(cMinX, cMinY, cMaxX, cMaxY);
    lastPresentedMinX_ = cMinX;
    lastPresentedMinY_ = cMinY;
    lastPresentedMaxX_ = cMaxX;
    lastPresentedMaxY_ = cMaxY;
  } else {
    lastPresentedMinX_ = 0;
    lastPresentedMinY_ = 0;
    lastPresentedMaxX_ = physW_ - 1;
    lastPresentedMaxY_ = physH_ - 1;
  }

  hasDirty_ = false;
  dirtyMinX_ = 0;
  dirtyMinY_ = 0;
  dirtyMaxX_ = -1;
  dirtyMaxY_ = -1;

  bool doFullClean = (hint == RefreshHint::FullClean);
  if (hint == RefreshHint::FastMono && autoCleanInterval_ > 0 &&
      static_cast<int>(stats_.fastFramesSinceClean + 1) >= autoCleanInterval_) {
    doFullClean = true;
  }

  if (doFullClean) {
    if (renderer) {
      blitPhysicalToBw(*renderer, 0, 0, physW_ - 1, physH_ - 1);
      renderer->displayBuffer(HalDisplay::FULL_REFRESH);
    }
    ++stats_.fullCount;
    stats_.fastFramesSinceClean = 0;
    return RefreshOutcome::FullClean;
  }

  if (hint == RefreshHint::PartialGray) {
    if (renderer) {
      // Base BW frame: draw all non-white levels (< 13) black so gray planes modulate cleanly
      renderer->clearScreen(0xFF);
      for (int py = 0; py < physH_; ++py) {
        for (int px = 0; px < physW_; ++px) {
          if (read4bppFromFlat(frontBuffer_, physW_, px, py) <= 12) {
            renderer->drawPixel(px, py, true);
          }
        }
      }
      if (renderer->displayGrayscaleBase(HalDisplay::GrayscaleMode::Overlay, HalDisplay::FAST_REFRESH)) {
        const bool abs = renderer->grayPlanesAreAbsolute();
        renderer->setRenderMode(GfxRenderer::GRAYSCALE_LSB);
        blitFrontToGrayPlane(*renderer, false, abs);
        renderer->copyGrayscaleLsbBuffers();

        renderer->setRenderMode(GfxRenderer::GRAYSCALE_MSB);
        blitFrontToGrayPlane(*renderer, true, abs);
        renderer->copyGrayscaleMsbBuffers();

        renderer->displayGrayBuffer();
        renderer->setRenderMode(GfxRenderer::BW);
        blitPhysicalToBw(*renderer, 0, 0, physW_ - 1, physH_ - 1);
        renderer->cleanupGrayscaleWithFrameBuffer();
      } else {
        blitPhysicalToBw(*renderer, 0, 0, physW_ - 1, physH_ - 1);
        renderer->displayBuffer(HalDisplay::FAST_REFRESH);
      }
    }
    ++stats_.grayCount;
    ++stats_.fastFramesSinceClean;
    return RefreshOutcome::PartialGray;
  }

  if (renderer) {
    blitPhysicalToBw(*renderer, 0, 0, physW_ - 1, physH_ - 1);
    renderer->displayBuffer(HalDisplay::FAST_REFRESH);
  }
  ++stats_.fastCount;
  ++stats_.fastFramesSinceClean;
  return RefreshOutcome::FastMono;
}

void AppDisplayPipeline::repaintFrontBuffer(GfxRenderer& renderer, RefreshHint hint) const {
  if (!isInitialized()) return;
  blitPhysicalToBw(renderer, 0, 0, physW_ - 1, physH_ - 1);
  renderer.displayBuffer(hint == RefreshHint::FullClean ? HalDisplay::FULL_REFRESH : HalDisplay::FAST_REFRESH);
}
