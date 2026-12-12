#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

class GfxRenderer;
class InkadeArena;

/**
 * 4-bpp (0..15) / 1-bpp E-Ink app framebuffer pipeline backed by PSRAM.
 *
 * Tracks a logical or optional virtual integer-scaled canvas, accumulates a
 * dirty bounding box, skips unchanged frames with zero SPI traffic, applies 4x4
 * Bayer dithering for FAST_MONO updates, supports 4-level PARTIAL_GRAY updates,
 * and auto-cleans with FULL_REFRESH every autoCleanInterval fast frames.
 */
class AppDisplayPipeline {
 public:
  enum class RefreshHint : uint8_t { FastMono = 0, PartialGray = 1, FullClean = 2 };

  enum class RefreshOutcome : uint8_t {
    SkippedUnchanged = 0,
    FastMono = 1,
    PartialGray = 2,
    FullClean = 3,
  };

  struct RefreshStats {
    uint32_t skippedCount = 0;
    uint32_t fastCount = 0;
    uint32_t grayCount = 0;
    uint32_t fullCount = 0;
    uint32_t fastFramesSinceClean = 0;
  };

  struct Sprite {
    uint16_t width = 0;
    uint16_t height = 0;
    bool hasAlpha = false;
    uint8_t* pixels4bpp = nullptr;  // Packed 2 px per byte (even=low nibble, odd=high nibble)
    uint8_t* alpha1bpp = nullptr;   // Packed 8 px per byte (MSB first, 1 = opaque)
    InkadeArena* ownerArena = nullptr;

    void release();
  };

  AppDisplayPipeline() = default;
  ~AppDisplayPipeline();

  AppDisplayPipeline(const AppDisplayPipeline&) = delete;
  AppDisplayPipeline& operator=(const AppDisplayPipeline&) = delete;

  bool init(int physicalWidth, int physicalHeight);
  bool resize(int physicalWidth, int physicalHeight);
  void deinit();

  bool isInitialized() const { return backBuffer_ != nullptr && frontBuffer_ != nullptr; }

  int physicalWidth() const { return physW_; }
  int physicalHeight() const { return physH_; }
  int logicalWidth() const { return virtualW_ > 0 ? virtualW_ : physW_; }
  int logicalHeight() const { return virtualH_ > 0 ? virtualH_ : physH_; }

  bool setVirtualSize(int width, int height);
  void setAutoCleanInterval(int frames) { autoCleanInterval_ = frames < 0 ? 0 : frames; }
  int autoCleanInterval() const { return autoCleanInterval_; }

  bool isDirty() const { return hasDirty_; }
  void markAllDirty();
  void clearDirtyFlag() { hasDirty_ = false; }

  // Drawing primitives (color 0=black .. 15=white)
  void clear(uint8_t color = 15);
  void setPixel(int x, int y, uint8_t color);
  int getPixel(int x, int y) const;
  void drawLine(int x1, int y1, int x2, int y2, uint8_t color);
  void drawRect(int x, int y, int w, int h, uint8_t color, bool filled);
  void drawRoundRect(int x, int y, int w, int h, int radius, uint8_t color, bool filled);
  void drawCircle(int cx, int cy, int radius, uint8_t color, bool filled);
  void drawTriangle(int x1, int y1, int x2, int y2, int x3, int y3, uint8_t color, bool filled);

  // fontId >= 0 renders with GfxRenderer font when renderer != nullptr;
  // fontId < 0 or renderer == nullptr uses built-in 5x7 mono bitmap font.
  int drawText(int x, int y, const char* utf8, int fontId, int textScale, uint8_t color,
               GfxRenderer* renderer = nullptr);
  void measureText(const char* utf8, int fontId, int textScale, GfxRenderer* renderer, int& outW, int& outH) const;

  // Image decoding (BMP + PNG) into the app's PSRAM arena
  bool loadImage(const uint8_t* fileBytes, size_t fileLen, InkadeArena& arena, Sprite& outSprite) const;
  void drawSprite(const Sprite& sprite, int x, int y, bool flipX = false, bool flipY = false,
                  int transparentColor = -1);

  // Toast overlay (rendered non-destructively at top of presented output while active)
  void setToastOverlay(const char* text);
  void clearToastOverlay();

  // Compare dirty region, push delta to GfxRenderer (if non-null), and refresh display.
  // Caller MUST hold RenderLock if renderer != nullptr!
  RefreshOutcome present(GfxRenderer* renderer, RefreshHint hint);

  // Re-send existing frontBuffer to hardware without resetting counters (e.g. after modal overlay closes)
  void repaintFrontBuffer(GfxRenderer& renderer, RefreshHint hint = RefreshHint::FastMono) const;

  const RefreshStats& stats() const { return stats_; }
  void getLastDirtyBounds(int& minX, int& minY, int& maxX, int& maxY) const {
    minX = lastPresentedMinX_;
    minY = lastPresentedMinY_;
    maxX = lastPresentedMaxX_;
    maxY = lastPresentedMaxY_;
  }

 private:
  int physW_ = 0;
  int physH_ = 0;
  int virtualW_ = 0;
  int virtualH_ = 0;
  int scale_ = 1;
  int offsetX_ = 0;
  int offsetY_ = 0;
  size_t bufferBytes_ = 0;

  uint8_t* backBuffer_ = nullptr;
  uint8_t* frontBuffer_ = nullptr;
  bool ownsPsramBuffers_ = false;
  bool ownsMallocBuffers_ = false;

  bool hasDirty_ = false;
  int dirtyMinX_ = 0;
  int dirtyMinY_ = 0;
  int dirtyMaxX_ = -1;
  int dirtyMaxY_ = -1;

  int lastPresentedMinX_ = 0;
  int lastPresentedMinY_ = 0;
  int lastPresentedMaxX_ = -1;
  int lastPresentedMaxY_ = -1;

  int autoCleanInterval_ = 30;
  RefreshStats stats_;
  std::string toastText_;

  void updateVirtualMapping();
  void setPhysicalPixel(int px, int py, uint8_t color);
  uint8_t getPhysicalPixel(int px, int py) const;
  void drawScaledLogicalPixel(int lx, int ly, uint8_t color);
  void markDirtyPhysicalRect(int px, int py, int pw, int ph);
  bool computeChangedPhysicalBounds(int& outMinX, int& outMinY, int& outMaxX, int& outMaxY) const;
  void copyBackToFront(int minX, int minY, int maxX, int maxY);

  void blitPhysicalToBw(GfxRenderer& renderer, int minX, int minY, int maxX, int maxY) const;
  void blitFrontToGrayPlane(GfxRenderer& renderer, bool msb, bool absolute) const;
  void drawToastIntoRenderer(GfxRenderer& renderer) const;
};
