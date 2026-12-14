#include "AppLauncherActivity.h"

#include <AppPackage.h>
#include <AppSandboxFs.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <I18n.h>
#include <WiFi.h>

#include <algorithm>
#include <cctype>

#include "AppCrashGuard.h"
#include "InkadeDevBridge.h"
#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {
constexpr unsigned long kLongPressActionMs = 700;

bool iequals(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}
}  // namespace

AppLauncherActivity::AppLauncherActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("AppLauncher", renderer, mappedInput, /*wantsTouchLongPress=*/true) {}

void AppLauncherActivity::reloadApps() {
  if (!Storage.exists("/apps")) {
    Storage.mkdir("/apps");
  }
  apps_ = AppPackage::scanInstalledApps("/apps");
  subtitles_.clear();
  subtitles_.reserve(apps_.size());

  AppCrashGuard::lastBootCrashedApp(crashedAppId_);
  for (const auto& m : apps_) {
    std::string sub = m.category + "  v" + m.version + "  " + m.runtimeLabel() + "  " + m.author;
    if (!crashedAppId_.empty() && m.id == crashedAppId_) {
      sub += "  [Crashed last run]";
    }
    subtitles_.push_back(std::move(sub));
  }
  if (nav.selected >= static_cast<int>(apps_.size())) {
    nav.selected = apps_.empty() ? 0 : static_cast<int>(apps_.size()) - 1;
  }
}

void AppLauncherActivity::onEnter() {
  UiListActivity::onEnter();
  showingInfoModal_ = false;
  reloadApps();
  requestUpdate();
}

void AppLauncherActivity::onExit() {
  apps_.clear();
  subtitles_.clear();
  UiListActivity::onExit();
}

bool AppLauncherActivity::skipLoopDelay() { return InkadeDevBridge::instance().isServerRunning(); }
bool AppLauncherActivity::preventAutoSleep() { return InkadeDevBridge::instance().isServerRunning(); }

void AppLauncherActivity::provideRow(void* ctx, const uint16_t index, fui::ListItem& item) {
  auto* self = static_cast<AppLauncherActivity*>(ctx);
  if (index >= self->apps_.size()) return;
  const AppManifest& app = self->apps_[index];
  snprintf(self->rowTitleBuf_, sizeof(self->rowTitleBuf_), "%s", app.name.c_str());
  snprintf(self->rowSubBuf_, sizeof(self->rowSubBuf_), "%s", self->subtitles_[index].c_str());
  item.label = self->rowTitleBuf_;
  item.subtitle = self->rowSubBuf_;
  item.icon = listIconFor(UIIcon::Apps, 32);
  item.actionValue = static_cast<int16_t>(index);
}

void AppLauncherActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  if (apps_.empty()) {
    const char* msg = InkadeDevBridge::instance().isServerRunning()
                          ? "No apps installed in /apps.\nUpload .ikd or Lua apps at /apps in your browser."
                          : "No apps installed in /apps.\nCopy app folders or .ikd cartridges to /apps.";
    screen.centeredText(msg, screen.theme().bodyText);
    return;
  }

  fui::ListProps props;
  props.rowProvider = &AppLauncherActivity::provideRow;
  props.rowProviderCtx = this;
  props.count = static_cast<uint16_t>(apps_.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch | fui::InputLongPress;
  syncListViewport(screen, props);
  screen.list(props);
}

void AppLauncherActivity::drawChrome() {
  const auto pageWidth = renderer.getScreenWidth();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const std::string devUrl = InkadeDevBridge::instance().serverUrl();
  const char* subtitle = devUrl.empty() ? nullptr : devUrl.c_str();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, tr(STR_APPS_GAMES), subtitle);
}

void AppLauncherActivity::drawFooter() {
  const char* confirmLabel = apps_.empty() ? "Dev Web" : tr(STR_OPEN);
  const auto labels = mappedInput.mapLabels(tr(STR_HOME), confirmLabel, apps_.empty() ? "" : tr(STR_DIR_UP),
                                            apps_.empty() ? "" : tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void AppLauncherActivity::render(RenderLock&& lock) {
  if (showingInfoModal_) {
    const int w = renderer.getScreenWidth();
    const int h = renderer.getScreenHeight();
    const int boxW = std::min(w - 36, 400);
    const auto lines = renderer.wrappedText(UI_10_FONT_ID, infoBody_.c_str(), boxW - 32, 10, EpdFontFamily::REGULAR);
    const int titleH = renderer.getLineHeight(UI_12_FONT_ID);
    const int lineH = renderer.getLineHeight(UI_10_FONT_ID);
    const int boxH = 24 + titleH + 12 + static_cast<int>(lines.size()) * (lineH + 2) + 24;
    const int bx = (w - boxW) / 2;
    const int by = (h - boxH) / 2;

    renderer.fillRect(bx - 2, by - 2, boxW + 4, boxH + 4, true);
    renderer.fillRect(bx, by, boxW, boxH, false);
    renderer.drawRect(bx, by, boxW, boxH, 2, true);
    const std::string tTrunc = renderer.truncatedText(UI_12_FONT_ID, infoTitle_.c_str(), boxW - 32);
    renderer.drawText(UI_12_FONT_ID, bx + 16, by + 14, tTrunc.c_str(), true, EpdFontFamily::BOLD);
    int y = by + 14 + titleH + 10;
    for (const auto& l : lines) {
      renderer.drawText(UI_10_FONT_ID, bx + 16, y, l.c_str(), true);
      y += lineH + 2;
    }
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    return;
  }

  if (optionPopup_.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}

void AppLauncherActivity::activateIndex(int index) {
  if (index < 0 || index >= static_cast<int>(apps_.size())) return;
  app.clearTapFlash();
  activityManager.goToAppHost(apps_[index].packagePath, /*fromLauncher=*/true);
}

void AppLauncherActivity::onRowLongPress(int index) { showAppActions(index); }

void AppLauncherActivity::showAppInfo(const AppManifest& appManifest) {
  infoTitle_ = appManifest.name;
  infoBody_ = "ID: " + appManifest.id + "\nRuntime: " + appManifest.runtimeLabel() +
              "\nVersion: " + appManifest.version + "\nMemory Limit: " + std::to_string(appManifest.memoryLimitKb) +
              " KB\nPermissions: " + formatAppPermissions(appManifest.permissions);
  if (!appManifest.description.empty()) {
    infoBody_ += "\n\n" + appManifest.description;
  }
  showingInfoModal_ = true;
  requestUpdate();
}

void AppLauncherActivity::startLiveDevServer() {
  if (InkadeDevBridge::instance().isServerRunning()) {
    InkadeDevBridge::instance().stopServer();
    requestUpdate();
    return;
  }
  if (WiFi.status() == WL_CONNECTED) {
    InkadeDevBridge::instance().startServer(renderer, /*turnOffWifiOnStop=*/false);
    requestUpdate();
    return;
  }
  auto wifi = makeUniqueNoThrow<WifiSelectionActivity>(renderer, mappedInput);
  if (!wifi) return;
  startActivityForResult(std::move(wifi), [this](const ActivityResult& res) {
    if (!res.isCancelled) {
      InkadeDevBridge::instance().startServer(renderer, /*turnOffWifiOnStop=*/true);
      reloadApps();
    }
    requestUpdate();
  });
}

void AppLauncherActivity::showAppActions(int index) {
  const bool hasApp = (index >= 0 && index < static_cast<int>(apps_.size()));
  const bool devRunning = InkadeDevBridge::instance().isServerRunning();
  const char* devOpt = devRunning ? "Stop Live Dev Server" : "Start Live Dev Server";

  if (!hasApp) {
    const char* opts[] = {devOpt, "Refresh List"};
    RenderLock lock(*this);
    optionPopup_.show("", "Inkade Launcher", opts, 2, 0, [this](int choice) {
      if (choice == 0) {
        startLiveDevServer();
      } else if (choice == 1) {
        reloadApps();
        requestUpdate();
      }
    });
    lock.unlock();
    requestUpdate();
    return;
  }

  const char* opts[] = {"Launch", "App Info & Permissions", "Clear App Data", devOpt, "Refresh List"};
  RenderLock lock(*this);
  optionPopup_.show("", apps_[index].name.c_str(), opts, 5, 0, [this, index](int choice) {
    if (index < 0 || index >= static_cast<int>(apps_.size())) return;
    if (choice == 0) {
      activateIndex(index);
    } else if (choice == 1) {
      showAppInfo(apps_[index]);
    } else if (choice == 2) {
      AppSandboxFs::wipeAppData(apps_[index].id);
      requestUpdate();
    } else if (choice == 3) {
      startLiveDevServer();
    } else if (choice == 4) {
      reloadApps();
      requestUpdate();
    }
  });
  lock.unlock();
  requestUpdate();
}

void AppLauncherActivity::launchByIdOrPath(const std::string& idOrPath) {
  reloadApps();
  for (const auto& m : apps_) {
    if (m.id == idOrPath || m.packagePath == idOrPath || iequals(m.id, idOrPath)) {
      activityManager.goToAppHost(m.packagePath, /*fromLauncher=*/true);
      return;
    }
  }
  if (Storage.exists(idOrPath.c_str())) {
    activityManager.goToAppHost(idOrPath, /*fromLauncher=*/true);
  }
}

void AppLauncherActivity::onBackButton() {
  InkadeDevBridge::instance().stopServer();
  activityManager.goHome(HomeMenuItem::APPS);
}

bool AppLauncherActivity::handleCustomInput() {
  InkadeDevBridge::instance().pollServer();
  std::string cmdTarget;
  const auto cmd = InkadeDevBridge::instance().takeCommand(cmdTarget);
  if (cmd == InkadeDevBridge::PendingCommand::Launch && !cmdTarget.empty()) {
    launchByIdOrPath(cmdTarget);
    return true;
  }

  if (showingInfoModal_) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
        mappedInput.wasReleased(MappedInputManager::Button::Confirm) ||
        mappedInput.wasSwipe() != MappedInputManager::SwipeDir::None) {
      showingInfoModal_ = false;
      requestUpdate();
    }
    return true;
  }

  if (optionPopup_.handleInput(mappedInput, [this] { requestUpdate(); })) return true;
  return false;
}

bool AppLauncherActivity::handleButtons() {
  if (mappedInput.wasLongPressed(MappedInputManager::Button::Confirm, kLongPressActionMs)) {
    app.clearTapFlash();
    showAppActions(apps_.empty() ? -1 : nav.selected.load());
    return true;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (apps_.empty()) {
      showAppActions(-1);
    } else {
      activateIndex(nav.selected);
    }
    return true;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    onBackButton();
    return true;
  }

  return false;
}
