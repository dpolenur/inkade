#include "AppHostActivity.h"

#include <Arduino.h>
#include <FsHelpers.h>
#include <HalDisplay.h>
#include <InkadeLogSink.h>
#include <Logging.h>

#include <algorithm>
#include <cstring>

#include "AppCrashGuard.h"
#include "InkadeDevBridge.h"
#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "lua/LuaAppEngine.h"
#include "util/ScreenshotUtil.h"

namespace {
constexpr uint32_t kMinFrameStepMs = 16;
constexpr int kEscapeOptionCount = 5;
constexpr const char* kEscapeOptions[kEscapeOptionCount] = {
    "Resume App",
    "Full Clean Refresh",
    "Save Screenshot",
    "Restart App",
    "Quit to Launcher",
};
}  // namespace

AppHostActivity::AppHostActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string packagePath,
                                 bool returnToLauncher)
    : Activity("AppHost", renderer, mappedInput),
      packagePath_(std::move(packagePath)),
      returnToLauncher_(returnToLauncher) {}

AppHostActivity::~AppHostActivity() { teardownApp(); }

void AppHostActivity::onEnter() {
  Activity::onEnter();
  {
    RenderLock lock(*this);
    savedOrientation_ = renderer.getOrientation();
  }
  launchApp();
}

void AppHostActivity::onExit() {
  // ActivityManager::exitActivity() already holds the (non-recursive) render lock here.
  // Null the renderer so any Lua ink.exit() display calls skip RenderLock/panel I/O.
  hostCtx_.renderer = nullptr;
  teardownApp();
  AppCrashGuard::disarm();
  InkadeDevBridge::instance().clearActiveApp();
  renderer.setRenderMode(GfxRenderer::BW);
  renderer.setOrientation(savedOrientation_);
  renderer.clearScreen(0xFF);
  Activity::onExit();
}

void AppHostActivity::applyManifestOrientation() {
  RenderLock lock(*this);
  switch (package_.manifest().orientation) {
    case AppOrientation::Landscape:
      renderer.setOrientation(GfxRenderer::LandscapeCounterClockwise);
      break;
    case AppOrientation::Portrait:
    case AppOrientation::Any:
    default:
      renderer.setOrientation(GfxRenderer::Portrait);
      break;
  }
}

bool AppHostActivity::launchApp() {
  teardownApp();
  state_ = State::Running;
  faultTitle_.clear();
  faultDetail_.clear();

  std::string err;
  if (!package_.open(packagePath_, err)) {
    AppCrashGuard::arm("invalid.manifest");
    enterFault("App Manifest Error", err);
    return false;
  }

  const AppManifest& manifest = package_.manifest();
  AppCrashGuard::arm(manifest.id.c_str());
  InkadeDevBridge::instance().setActiveApp(manifest.id, packagePath_);
  InkadeLogSink::instance().push(manifest.id.c_str(), "info", millis(),
                                 ("Starting " + manifest.name + " v" + manifest.version).c_str());

  if (manifest.runtime == AppRuntime::Wasm) {
    enterFault("WASM Not Yet Enabled",
               "WebAssembly (.wasm) apps arrive in Inkade Milestone 3 (M3). Only Lua (.lua) apps are supported in M2.");
    return false;
  }

  applyManifestOrientation();

  const size_t quotaBytes = static_cast<size_t>(manifest.memoryLimitKb) * 1024u;
  if (!arena_.init(quotaBytes)) {
    enterFault("PSRAM Allocation Failed",
               "Unable to reserve " + std::to_string(manifest.memoryLimitKb) + " KB PSRAM arena.");
    return false;
  }

  if (!display_.init(renderer.getScreenWidth(), renderer.getScreenHeight())) {
    enterFault("Display Buffer OOM", "Failed to allocate app display buffers in PSRAM.");
    return false;
  }

  sandboxFs_.init(manifest.id, manifest.permissions);
  inputState_.reset(manifest.permissions);
  netClient_.init(manifest.permissions, InkadeDevBridge::instance().isServerRunning(), &hostCtx_.abortRequested);
  uiWidgets_ = std::make_unique<AppUiWidgets>(renderer, mappedInput, inputState_, display_, sandboxFs_,
                                              manifest.permissions, hostCtx_.abortRequested);

  hostCtx_.package = &package_;
  hostCtx_.arena = &arena_;
  hostCtx_.display = &display_;
  hostCtx_.sandboxFs = &sandboxFs_;
  hostCtx_.inputState = &inputState_;
  hostCtx_.uiWidgets = uiWidgets_.get();
  hostCtx_.netClient = &netClient_;
  hostCtx_.renderer = &renderer;
  hostCtx_.mappedInput = &mappedInput;
  hostCtx_.abortRequested.store(false);
  hostCtx_.exitRequested.store(false);
  hostCtx_.flushedThisFrame = false;
  hostCtx_.pausedWatchdogMs = 0;

  luaEngine_ = std::make_unique<LuaAppEngine>();
  std::string fault;
  if (!luaEngine_->start(hostCtx_, fault)) {
    enterFault(manifest.name + " Fault", fault);
    return false;
  }

  lastTickMs_ = millis();
  return true;
}

void AppHostActivity::teardownApp() {
  if (luaEngine_) {
    luaEngine_->stop();
    luaEngine_.reset();
  }
  uiWidgets_.reset();
  netClient_.deinit();
  sandboxFs_.closeAll();
  display_.deinit();
  arena_.reset();
  package_.close();
}

void AppHostActivity::enterFault(const std::string& title, const std::string& detail) {
  if (luaEngine_) {
    luaEngine_->stop();
    luaEngine_.reset();
  }
  netClient_.disconnect();
  sandboxFs_.closeAll();

  faultTitle_ = title;
  faultDetail_ = detail;
  state_ = State::Fault;
  faultNeedsRender_ = true;

  const char* appId = package_.isOpen() ? package_.manifest().id.c_str() : "app";
  LOG_ERR("APPHOST", "[%s] %s: %s", appId, faultTitle_.c_str(), faultDetail_.c_str());
  InkadeLogSink::instance().push(appId, "error", millis(), (faultTitle_ + ": " + faultDetail_).c_str());

  RenderLock lock(*this);
  renderer.setRenderMode(GfxRenderer::BW);
  renderer.setOrientation(GfxRenderer::Portrait);
  requestUpdate();
}

void AppHostActivity::openEscapeOverlay() {
  if (state_ != State::Running) return;
  inputState_.acknowledgeEscapeOverlay(mappedInput);
  escapeSelected_ = 0;
  state_ = State::EscapeOverlay;
  escapeNeedsRender_ = true;
  requestUpdate();
}

void AppHostActivity::exitToCaller() {
  teardownApp();
  if (returnToLauncher_) {
    activityManager.goToApps();
  } else {
    activityManager.goToFileBrowser(FsHelpers::extractFolderPath(packagePath_));
  }
}

bool AppHostActivity::preventAutoSleep() {
  if (InkadeDevBridge::instance().isServerRunning()) return true;
  return state_ == State::Running && package_.isOpen() && package_.manifest().hasPermission(INK_PERM_KEEP_AWAKE);
}

bool AppHostActivity::handleHomeGesture() {
  if (state_ == State::Running) {
    openEscapeOverlay();
    return true;
  }
  return false;
}

void AppHostActivity::loop() {
  InkadeDevBridge::instance().pollServer();
  std::string cmdTarget;
  const auto devCmd = InkadeDevBridge::instance().takeCommand(cmdTarget);
  if (devCmd == InkadeDevBridge::PendingCommand::Stop) {
    exitToCaller();
    return;
  }
  if (devCmd == InkadeDevBridge::PendingCommand::Reload) {
    launchApp();
    return;
  }
  if (devCmd == InkadeDevBridge::PendingCommand::Launch && !cmdTarget.empty()) {
    packagePath_ = std::move(cmdTarget);
    launchApp();
    return;
  }

  const uint32_t now = millis();

  if (state_ == State::Fault) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      launchApp();
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      exitToCaller();
      return;
    }
    if (mappedInput.hasTouch()) {
      int tx = 0, ty = 0;
      if (mappedInput.wasScreenTapped(tx, ty)) {
        if (tx < renderer.getScreenWidth() / 2) {
          exitToCaller();
        } else {
          launchApp();
        }
        return;
      }
    }
    return;
  }

  if (state_ == State::EscapeOverlay) {
    auto activateEscapeOption = [&](int idx) {
      switch (idx) {
        case 0:  // Resume
          state_ = State::Running;
          {
            RenderLock lock(*this);
            display_.repaintFrontBuffer(renderer, AppDisplayPipeline::RefreshHint::FastMono);
          }
          lastTickMs_ = millis();
          break;
        case 1:  // Full Clean Refresh
          state_ = State::Running;
          {
            RenderLock lock(*this);
            display_.repaintFrontBuffer(renderer, AppDisplayPipeline::RefreshHint::FullClean);
          }
          lastTickMs_ = millis();
          break;
        case 2:  // Save Screenshot
          {
            RenderLock lock(*this);
            display_.repaintFrontBuffer(renderer, AppDisplayPipeline::RefreshHint::FastMono);
            ScreenshotUtil::takeScreenshot(renderer);
          }
          state_ = State::Running;
          lastTickMs_ = millis();
          break;
        case 3:  // Restart
          launchApp();
          break;
        case 4:  // Quit to Launcher
        default:
          exitToCaller();
          break;
      }
    };

    if (mappedInput.wasPressed(MappedInputManager::Button::Up) ||
        mappedInput.wasPressed(MappedInputManager::Button::Left)) {
      escapeSelected_ = (escapeSelected_ + kEscapeOptionCount - 1) % kEscapeOptionCount;
      escapeNeedsRender_ = true;
      requestUpdate();
    } else if (mappedInput.wasPressed(MappedInputManager::Button::Down) ||
               mappedInput.wasPressed(MappedInputManager::Button::Right)) {
      escapeSelected_ = (escapeSelected_ + 1) % kEscapeOptionCount;
      escapeNeedsRender_ = true;
      requestUpdate();
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      activateEscapeOption(0);
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      activateEscapeOption(escapeSelected_);
    } else if (mappedInput.hasTouch()) {
      int tx = 0, ty = 0;
      if (mappedInput.wasScreenTapped(tx, ty)) {
        const int w = renderer.getScreenWidth();
        const int h = renderer.getScreenHeight();
        const int boxW = std::min(w - 40, 380);
        const int titleH = renderer.getLineHeight(UI_12_FONT_ID) + 20;
        const int rowH = 40;
        const int boxH = titleH + kEscapeOptionCount * rowH + 20;
        const int bx = (w - boxW) / 2;
        const int by = (h - boxH) / 2;
        if (tx >= bx && tx <= bx + boxW && ty >= by + titleH && ty < by + titleH + kEscapeOptionCount * rowH) {
          const int row = (ty - (by + titleH)) / rowH;
          activateEscapeOption(row);
        } else {
          activateEscapeOption(0);
        }
      }
    }
    return;
  }

  // State::Running
  inputState_.poll(mappedInput, now);
  if (inputState_.escapeChordTriggered()) {
    openEscapeOverlay();
    return;
  }

  if (uiWidgets_) {
    uiWidgets_->tickToast(now);
  }

  if (luaEngine_) {
    std::string fault;
    for (int i = 0; i < INK_BTN_PAGE_BACK; ++i) {
      const auto btn = static_cast<InkButton>(i);
      if (inputState_.wasJustPressed(btn)) {
        if (!luaEngine_->callButtonDown(AppInputState::buttonName(btn), false, fault)) {
          enterFault(package_.manifest().name + " Fault", fault);
          return;
        }
      } else if (inputState_.wasRepeatDue(btn)) {
        if (!luaEngine_->callButtonDown(AppInputState::buttonName(btn), true, fault)) {
          enterFault(package_.manifest().name + " Fault", fault);
          return;
        }
      }
      if (inputState_.wasJustReleased(btn)) {
        if (!luaEngine_->callButtonUp(AppInputState::buttonName(btn), fault)) {
          enterFault(package_.manifest().name + " Fault", fault);
          return;
        }
      }
    }

    const auto& te = inputState_.touchEvents();
    if (te.down && !luaEngine_->callTouchDown(te.x, te.y, fault)) {
      enterFault(package_.manifest().name + " Fault", fault);
      return;
    }
    if (te.tap && !luaEngine_->callTouchTap(te.x, te.y, fault)) {
      enterFault(package_.manifest().name + " Fault", fault);
      return;
    } else if (te.up && !luaEngine_->callTouchUp(te.x, te.y, fault)) {
      enterFault(package_.manifest().name + " Fault", fault);
      return;
    }
    if (te.swipeDir && !luaEngine_->callSwipe(te.swipeDir, fault)) {
      enterFault(package_.manifest().name + " Fault", fault);
      return;
    }

    if (hostCtx_.exitRequested.load()) {
      exitToCaller();
      return;
    }

    if (now - lastTickMs_ >= kMinFrameStepMs) {
      const uint32_t dt = now - lastTickMs_;
      lastTickMs_ = now;
      if (!luaEngine_->stepFrame(dt, fault)) {
        enterFault(package_.manifest().name + " Fault", fault);
        return;
      }
      if (hostCtx_.exitRequested.load()) {
        exitToCaller();
        return;
      }
    } else {
      delay(4);
    }
  }
}

void AppHostActivity::render(RenderLock&&) {
  if (state_ == State::EscapeOverlay && escapeNeedsRender_) {
    escapeNeedsRender_ = false;
    const int w = renderer.getScreenWidth();
    const int h = renderer.getScreenHeight();
    const int boxW = std::min(w - 40, 380);
    const int titleH = renderer.getLineHeight(UI_12_FONT_ID) + 20;
    const int rowH = 40;
    const int boxH = titleH + kEscapeOptionCount * rowH + 20;
    const int bx = (w - boxW) / 2;
    const int by = (h - boxH) / 2;

    renderer.fillRect(bx - 2, by - 2, boxW + 4, boxH + 4, true);
    renderer.fillRect(bx, by, boxW, boxH, false);
    renderer.drawRect(bx, by, boxW, boxH, 2, true);
    renderer.drawText(UI_12_FONT_ID, bx + 16, by + 10, "Inkade System", true, EpdFontFamily::BOLD);
    renderer.drawLine(bx + 10, by + titleH - 4, bx + boxW - 11, by + titleH - 4, true);

    const int lineH = renderer.getLineHeight(UI_10_FONT_ID);
    for (int i = 0; i < kEscapeOptionCount; ++i) {
      const int ry = by + titleH + i * rowH;
      const bool sel = (i == escapeSelected_);
      if (sel) renderer.fillRect(bx + 10, ry + 2, boxW - 20, rowH - 4, true);
      renderer.drawText(UI_10_FONT_ID, bx + 20, ry + (rowH - lineH) / 2, kEscapeOptions[i], !sel);
    }
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    return;
  }

  if (state_ == State::Fault && faultNeedsRender_) {
    faultNeedsRender_ = false;
    renderer.clearScreen(0xFF);
    const int w = renderer.getScreenWidth();
    const int margin = 20;
    int y = 28;
    const std::string title = renderer.truncatedText(UI_12_FONT_ID, faultTitle_.c_str(), w - margin * 2);
    renderer.drawText(UI_12_FONT_ID, margin, y, title.c_str(), true, EpdFontFamily::BOLD);
    y += renderer.getLineHeight(UI_12_FONT_ID) + 12;
    renderer.drawLine(margin, y, w - margin, y, true);
    y += 14;

    const auto lines =
        renderer.wrappedText(SMALL_FONT_ID, faultDetail_.c_str(), w - margin * 2, 20, EpdFontFamily::REGULAR);
    const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
    for (const auto& line : lines) {
      renderer.drawText(SMALL_FONT_ID, margin, y, line.c_str(), true);
      y += smallH + 2;
    }

    const auto hints = mappedInput.mapLabels("Launcher", "Reload", "", "");
    GUI.drawButtonHints(renderer, hints.btn1, hints.btn2, hints.btn3, hints.btn4);
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
  }
}
