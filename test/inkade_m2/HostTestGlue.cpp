#include "../../src/apps/AppInputState.h"
#include "../../src/apps/AppNetClient.h"
#include "../../src/apps/AppUiWidgets.h"
#include "MappedInputManager.h"

#include <cstring>

void AppInputState::reset(uint32_t permissions) { permissions_ = permissions; }
void AppInputState::poll(const MappedInputManager&, uint32_t) {}
void AppInputState::acknowledgeEscapeOverlay(const MappedInputManager&) {}
bool AppInputState::isDown(InkButton) const { return false; }
bool AppInputState::wasJustPressed(InkButton) const { return false; }
bool AppInputState::wasJustReleased(InkButton) const { return false; }
bool AppInputState::wasRepeatDue(InkButton) const { return false; }
uint32_t AppInputState::heldMs(InkButton, uint32_t) const { return 0; }
uint32_t AppInputState::rawFrontButtons() const { return 0; }
bool AppInputState::hasTouch(const MappedInputManager&) const { return false; }
bool AppInputState::readAccel(float&, float&, float&) const { return false; }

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

AppUiWidgets::AppUiWidgets(GfxRenderer& r, const MappedInputManager& m, AppInputState& i, AppDisplayPipeline& d,
                           AppSandboxFs& s, uint32_t perms, std::atomic<bool>& abortFlag)
    : renderer_(r),
      mappedInput_(m),
      inputState_(i),
      display_(d),
      sandboxFs_(s),
      permissions_(perms),
      abortFlag_(abortFlag) {}
void AppUiWidgets::showToast(const char*, uint32_t) {}
bool AppUiWidgets::confirm(const char*, const char*) { return true; }
int AppUiWidgets::menu(const char*, const std::vector<std::string>&) { return 0; }
bool AppUiWidgets::promptText(const char*, const char*, size_t, std::string& outText) {
  outText = "HOST";
  return true;
}
bool AppUiWidgets::pickFile(const char*, const std::vector<std::string>&, std::string&) { return false; }
void AppUiWidgets::tickToast(uint32_t) {}

AppNetClient::~AppNetClient() = default;
void AppNetClient::init(uint32_t perms, bool devWifi, std::atomic<bool>* abortFlag) {
  permissions_ = perms;
  devServerOwnsWifi_ = devWifi;
  abortFlag_ = abortFlag;
}
void AppNetClient::deinit() {}
bool AppNetClient::hasPermission() const { return (permissions_ & 1u) != 0; }
bool AppNetClient::connect(const MappedInputManager*, AppInputState*) { return false; }
void AppNetClient::disconnect() {}
bool AppNetClient::isConnected() const { return false; }
int AppNetClient::httpRequest(const char*, const char*, const uint8_t*, size_t,
                              const std::vector<std::pair<std::string, std::string>>&, int32_t&, std::string&,
                              std::string& outErr, size_t) {
  outErr = hasPermission() ? "host_offline" : "permission_denied";
  return hasPermission() ? -5 : -2;
}
