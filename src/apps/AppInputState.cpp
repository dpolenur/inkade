#include "AppInputState.h"

#include <AppManifest.h>
#include <HalGPIO.h>
#include <HalTiltSensor.h>
#ifndef SIMULATOR
#include <Imu.h>
#endif

#include <cstring>

#include "MappedInputManager.h"

namespace {
MappedInputManager::Button toMappedButton(InkButton btn) {
  switch (btn) {
    case INK_BTN_UP:
      return MappedInputManager::Button::ScreenUp;
    case INK_BTN_DOWN:
      return MappedInputManager::Button::ScreenDown;
    case INK_BTN_LEFT:
      return MappedInputManager::Button::ScreenLeft;
    case INK_BTN_RIGHT:
      return MappedInputManager::Button::ScreenRight;
    case INK_BTN_CONFIRM:
      return MappedInputManager::Button::Confirm;
    case INK_BTN_BACK:
      return MappedInputManager::Button::Back;
    case INK_BTN_PAGE_BACK:
      return MappedInputManager::Button::PageBack;
    case INK_BTN_PAGE_FORWARD:
      return MappedInputManager::Button::PageForward;
    default:
      return MappedInputManager::Button::Confirm;
  }
}

#ifndef SIMULATOR
Imu& imuDevice() {
  static Imu imu;
  static bool initialized = false;
  if (!initialized) {
    initialized = true;
    imu.begin();
  }
  return imu;
}
#endif
}  // namespace

void AppInputState::reset(uint32_t permissions) {
  permissions_ = permissions;
  std::memset(down_, 0, sizeof(down_));
  std::memset(justPressed_, 0, sizeof(justPressed_));
  std::memset(justReleased_, 0, sizeof(justReleased_));
  std::memset(repeatDue_, 0, sizeof(repeatDue_));
  std::memset(pressedAtMs_, 0, sizeof(pressedAtMs_));
  std::memset(lastRepeatMs_, 0, sizeof(lastRepeatMs_));
  escapeTriggered_ = false;
  suppressNextBackRelease_ = false;
  backHeldForEscape_ = false;
  backHoldStartMs_ = 0;
  touch_ = TouchEvents{};
}

void AppInputState::poll(const MappedInputManager& mappedInput, uint32_t nowMs) {
  // A blocking modal can detect the hold. Keep it pending until the host acknowledges it.
  touch_ = TouchEvents{};

  // System Escape Chord: unconditional 1500 ms Back hold
  const bool backPhysDown = mappedInput.isPressed(MappedInputManager::Button::Back);
  if (backPhysDown) {
    if (!backHeldForEscape_) {
      backHeldForEscape_ = true;
      backHoldStartMs_ = nowMs;
    } else if (!suppressNextBackRelease_ && (nowMs - backHoldStartMs_) >= kEscapeHoldMs) {
      escapeTriggered_ = true;
      suppressNextBackRelease_ = true;
    }
  } else {
    backHeldForEscape_ = false;
  }

  for (int i = 0; i < INK_BTN_COUNT; ++i) {
    justPressed_[i] = false;
    justReleased_[i] = false;
    repeatDue_[i] = false;

    const auto btn = static_cast<InkButton>(i);
    const auto mb = toMappedButton(btn);
    const bool nowDown = mappedInput.isPressed(mb);
    const bool edgeDown = mappedInput.wasPressed(mb);
    const bool edgeUp = mappedInput.wasReleased(mb);

    if (btn == INK_BTN_BACK && suppressNextBackRelease_) {
      if (edgeUp || !nowDown) {
        suppressNextBackRelease_ = false;
        down_[i] = false;
        pressedAtMs_[i] = 0;
        lastRepeatMs_[i] = 0;
      }
      continue;
    }

    if (edgeDown || (nowDown && !down_[i])) {
      down_[i] = true;
      justPressed_[i] = true;
      pressedAtMs_[i] = nowMs;
      lastRepeatMs_[i] = nowMs;
    } else if (edgeUp || (!nowDown && down_[i])) {
      down_[i] = false;
      justReleased_[i] = true;
      pressedAtMs_[i] = 0;
      lastRepeatMs_[i] = 0;
    } else if (down_[i]) {
      if (i <= INK_BTN_RIGHT || i >= INK_BTN_PAGE_BACK) {
        const uint32_t held = nowMs - pressedAtMs_[i];
        if (held >= kRepeatDelayMs && (nowMs - lastRepeatMs_[i]) >= kRepeatIntervalMs) {
          repeatDue_[i] = true;
          lastRepeatMs_[i] = nowMs;
        }
      }
    }
  }

  if (mappedInput.hasTouch()) {
    int tx = 0;
    int ty = 0;
    if (mappedInput.wasScreenTouchDown(tx, ty)) {
      touch_.down = true;
      touch_.x = tx;
      touch_.y = ty;
    }
    if (mappedInput.wasScreenTapped(tx, ty)) {
      touch_.tap = true;
      touch_.up = true;
      touch_.x = tx;
      touch_.y = ty;
    } else if (mappedInput.wasScreenTouchReleased()) {
      touch_.up = true;
    }
    switch (mappedInput.wasSwipe()) {
      case MappedInputManager::SwipeDir::Left:
        touch_.swipeDir = "left";
        break;
      case MappedInputManager::SwipeDir::Right:
        touch_.swipeDir = "right";
        break;
      case MappedInputManager::SwipeDir::Up:
        touch_.swipeDir = "up";
        break;
      case MappedInputManager::SwipeDir::Down:
        touch_.swipeDir = "down";
        break;
      case MappedInputManager::SwipeDir::None:
        break;
    }
  }
}

void AppInputState::consumeEdges() {
  std::memset(justPressed_, 0, sizeof(justPressed_));
  std::memset(justReleased_, 0, sizeof(justReleased_));
  std::memset(repeatDue_, 0, sizeof(repeatDue_));
  touch_ = TouchEvents{};
}

void AppInputState::acknowledgeEscapeOverlay(const MappedInputManager& mappedInput) {
  escapeTriggered_ = false;
  backHeldForEscape_ = mappedInput.isPressed(MappedInputManager::Button::Back);
  suppressNextBackRelease_ = backHeldForEscape_;
  consumeEdges();
  for (int i = 0; i < INK_BTN_COUNT; ++i) {
    down_[i] = mappedInput.isPressed(toMappedButton(static_cast<InkButton>(i)));
  }
}

bool AppInputState::isDown(InkButton btn) const {
  return (btn >= 0 && btn < INK_BTN_COUNT) ? down_[btn] : false;
}

bool AppInputState::wasJustPressed(InkButton btn) const {
  return (btn >= 0 && btn < INK_BTN_COUNT) ? justPressed_[btn] : false;
}

bool AppInputState::wasJustReleased(InkButton btn) const {
  return (btn >= 0 && btn < INK_BTN_COUNT) ? justReleased_[btn] : false;
}

bool AppInputState::wasRepeatDue(InkButton btn) const {
  return (btn >= 0 && btn < INK_BTN_COUNT) ? repeatDue_[btn] : false;
}

uint32_t AppInputState::heldMs(InkButton btn, uint32_t nowMs) const {
  if (btn < 0 || btn >= INK_BTN_COUNT || !down_[btn]) return 0;
  return nowMs >= pressedAtMs_[btn] ? (nowMs - pressedAtMs_[btn]) : 0;
}

uint32_t AppInputState::rawFrontButtons() const {
  uint32_t mask = 0;
  if (gpio.isPressed(HalGPIO::BTN_BACK)) mask |= (1u << 0);
  if (gpio.isPressed(HalGPIO::BTN_CONFIRM)) mask |= (1u << 1);
  if (gpio.isPressed(HalGPIO::BTN_LEFT)) mask |= (1u << 2);
  if (gpio.isPressed(HalGPIO::BTN_RIGHT)) mask |= (1u << 3);
  return mask;
}

bool AppInputState::hasTouch(const MappedInputManager& mappedInput) const { return mappedInput.hasTouch(); }

bool AppInputState::readAccel(float& outX, float& outY, float& outZ) const {
  if ((permissions_ & INK_PERM_IMU) == 0) return false;
#ifdef SIMULATOR
  if (!halTiltSensor.isAvailable()) return false;
  outX = 0.0f;
  outY = 0.0f;
  outZ = 1.0f;
  return true;
#else
  if (!halTiltSensor.isAvailable()) return false;
  Imu::Sample sample{};
  if (!imuDevice().read(sample)) return false;
  outX = sample.ax;
  outY = sample.ay;
  outZ = sample.az;
  return true;
#endif
}

const char* AppInputState::buttonName(InkButton btn) {
  switch (btn) {
    case INK_BTN_UP:
      return "up";
    case INK_BTN_DOWN:
      return "down";
    case INK_BTN_LEFT:
      return "left";
    case INK_BTN_RIGHT:
      return "right";
    case INK_BTN_CONFIRM:
      return "confirm";
    case INK_BTN_BACK:
      return "back";
    case INK_BTN_PAGE_BACK:
      return "page_back";
    case INK_BTN_PAGE_FORWARD:
      return "page_forward";
    default:
      return "unknown";
  }
}

bool AppInputState::parseButtonName(const char* name, InkButton& outBtn) {
  if (!name) return false;
  if (std::strcmp(name, "up") == 0) {
    outBtn = INK_BTN_UP;
    return true;
  }
  if (std::strcmp(name, "down") == 0) {
    outBtn = INK_BTN_DOWN;
    return true;
  }
  if (std::strcmp(name, "left") == 0) {
    outBtn = INK_BTN_LEFT;
    return true;
  }
  if (std::strcmp(name, "right") == 0) {
    outBtn = INK_BTN_RIGHT;
    return true;
  }
  if (std::strcmp(name, "confirm") == 0) {
    outBtn = INK_BTN_CONFIRM;
    return true;
  }
  if (std::strcmp(name, "back") == 0) {
    outBtn = INK_BTN_BACK;
    return true;
  }
  if (std::strcmp(name, "page_back") == 0) {
    outBtn = INK_BTN_PAGE_BACK;
    return true;
  }
  if (std::strcmp(name, "page_forward") == 0) {
    outBtn = INK_BTN_PAGE_FORWARD;
    return true;
  }
  return false;
}
