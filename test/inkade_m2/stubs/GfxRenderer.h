#pragma once

#include <EpdFontFamily.h>
#include <HalDisplay.h>

#include <map>

class GfxRenderer {
 public:
  enum RenderMode { BW, GRAYSCALE_LSB, GRAYSCALE_MSB };
  enum Orientation { Portrait, LandscapeClockwise, PortraitInverted, LandscapeCounterClockwise };

  bool ensureFontLoaded(int) const { return false; }
  const std::map<int, EpdFontFamily>& getFontMap() const { return fonts_; }
  void ensureSdCardFontReady(int, const char*) const {}
  int getFontAscenderSize(int) const { return 0; }
  const uint8_t* getGlyphBitmap(const GlyphBitmapSource&, const EpdGlyph*) const { return nullptr; }
  int getTextWidth(int, const char*) const { return 0; }
  int getLineHeight(int) const { return 12; }
  void drawText(int, int, int, const char*, bool = true) const {}
  int getScreenWidth() const { return 480; }
  int getScreenHeight() const { return 800; }
  Orientation getOrientation() const { return Portrait; }
  void setOrientation(Orientation) const {}
  void clearScreen(uint8_t = 0xFF) const {}
  void drawPixel(int, int, bool = true) const {}
  void fillRect(int, int, int, int, bool = true) const {}
  void drawRect(int, int, int, int, bool = true) const {}
  void displayBuffer(HalDisplay::RefreshMode = HalDisplay::FAST_REFRESH) const {}
  bool displayGrayscaleBase(HalDisplay::GrayscaleMode, HalDisplay::RefreshMode) const { return false; }
  bool grayPlanesAreAbsolute() const { return false; }
  void setRenderMode(RenderMode) const {}
  void copyGrayscaleLsbBuffers() const {}
  void copyGrayscaleMsbBuffers() const {}
  void displayGrayBuffer() const {}
  void cleanupGrayscaleWithFrameBuffer() const {}

 private:
  std::map<int, EpdFontFamily> fonts_;
};
