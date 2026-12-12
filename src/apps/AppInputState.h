#pragma once

#include <InkadeHostApi.h>

#include <cstdint>

class MappedInputManager;
class GfxRenderer;

/**
 * Tracks mapped button edges, hold durations, auto-repeat, touch events, raw
 * 4-bit front cluster mask, optional IMU readings, and the 1500 ms physical Back
 * System Escape Chord for AppHostActivity.
 */
class AppInputState {
 public:
  static constexpr uint32_t kEscapeHoldMs = 1500;
  static constexpr uint32_t kRepeatDelayMs = 400;
  static constexpr uint32_t kRepeatIntervalMs = 120;

  struct TouchEvents {
    bool down = false;
    bool up = false;
    bool tap = false;
    int x = 0;
    int y = 0;
    const char* swipeDir = nullptr;
  };

  AppInputState() = default;

  void reset(uint32_t permissions);
  void poll(const MappedInputManager& mappedInput, uint32_t nowMs);

  bool escapeChordTriggered() const { return escapeTriggered_; }
  void acknowledgeEscapeOverlay(const MappedInputManager& mappedInput);
  void consumeEdges();

  bool isDown(InkButton btn) const;
  bool wasJustPressed(InkButton btn) const;
  bool wasJustReleased(InkButton btn) const;
  bool wasRepeatDue(InkButton btn) const;
  uint32_t heldMs(InkButton btn, uint32_t nowMs) const;
  uint32_t rawFrontButtons() const;
  bool hasTouch(const MappedInputManager& mappedInput) const;
  const TouchEvents& touchEvents() const { return touch_; }

  bool readAccel(float& outX, float& outY, float& outZ) const;

  static const char* buttonName(InkButton btn);
  static bool parseButtonName(const char* name, InkButton& outBtn);

 private:
  uint32_t permissions_ = 0;
  bool down_[INK_BTN_COUNT] = {};
  bool justPressed_[INK_BTN_COUNT] = {};
  bool justReleased_[INK_BTN_COUNT] = {};
  bool repeatDue_[INK_BTN_COUNT] = {};
  uint32_t pressedAtMs_[INK_BTN_COUNT] = {};
  uint32_t lastRepeatMs_[INK_BTN_COUNT] = {};

  bool escapeTriggered_ = false;
  bool suppressNextBackRelease_ = false;
  bool backHeldForEscape_ = false;
  uint32_t backHoldStartMs_ = 0;

  TouchEvents touch_;
};
