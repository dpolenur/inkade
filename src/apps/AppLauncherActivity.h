#pragma once

#include <AppManifest.h>

#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"

/**
 * First-class Inkade Apps & Games Launcher scanning `/apps/` directories and
 * `.ikd` cartridges, supporting physical-button navigation, app info / appdata
 * clearing, and toggling the Live Dev Server.
 */
class AppLauncherActivity final : public UiListActivity {
 public:
  AppLauncherActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void render(RenderLock&&) override;
  bool skipLoopDelay() override;
  bool preventAutoSleep() override;

 protected:
  int listCount() const override { return static_cast<int>(apps_.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
  bool handleCustomInput() override;
  bool handleButtons() override;
  void onBackButton() override;
  void drawChrome() override;
  void drawFooter() override;

 private:
  static void provideRow(void* ctx, uint16_t index, freeink::ui::ListItem& item);

  std::vector<AppManifest> apps_;
  std::vector<std::string> subtitles_;
  std::string crashedAppId_;
  OptionPopup optionPopup_;
  char rowTitleBuf_[128] = {};
  char rowSubBuf_[160] = {};
  bool showingInfoModal_ = false;
  std::string infoTitle_;
  std::string infoBody_;

  void reloadApps();
  void showAppActions(int index);
  void showAppInfo(const AppManifest& app);
  void startLiveDevServer();
  void launchByIdOrPath(const std::string& idOrPath);
};
