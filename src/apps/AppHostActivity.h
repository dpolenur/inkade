#pragma once

#include <AppDisplayPipeline.h>
#include <AppPackage.h>
#include <AppSandboxFs.h>
#include <GfxRenderer.h>
#include <InkadeArena.h>

#include <memory>
#include <string>

#include "AppInputState.h"
#include "AppNetClient.h"
#include "AppUiWidgets.h"
#include "InkadeHostContext.h"
#include "activities/Activity.h"

class AppEngine;

/**
 * Foreground activity hosting a sandboxed Inkade app/game lifecycle.
 *
 * Manages PSRAM arena allocation, orientation lock/restore, keep-awake policy,
 * unmaskable 1500 ms Back System Escape Overlay, RTC crash-loop guard, and
 * non-crashing fault screen with guest trap details.
 */
class AppHostActivity final : public Activity {
 public:
  AppHostActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string packagePath,
                  bool returnToLauncher = true);
  ~AppHostActivity() override;

  void onEnter() override;
  void prepareToExit() override { finishApp(); }
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

  bool skipLoopDelay() override { return state_ == State::Running; }
  bool preventAutoSleep() override;
  bool handleHomeGesture() override;

 private:
  enum class State : uint8_t { Running, EscapeOverlay, Fault };

  std::string packagePath_;
  bool returnToLauncher_;
  State state_ = State::Running;
  GfxRenderer::Orientation savedOrientation_ = GfxRenderer::Portrait;

  AppPackage package_;
  InkadeArena arena_;
  AppDisplayPipeline display_;
  AppSandboxFs sandboxFs_;
  AppInputState inputState_;
  AppNetClient netClient_;
  std::unique_ptr<AppUiWidgets> uiWidgets_;
  InkadeAppContext hostCtx_;
  std::unique_ptr<AppEngine> engine_;

  std::string faultTitle_;
  std::string faultDetail_;
  uint32_t lastTickMs_ = 0;
  int escapeSelected_ = 0;
  bool escapeNeedsRender_ = false;
  bool faultNeedsRender_ = false;

  bool launchApp();
  bool finishApp();
  void teardownApp();
  void enterAppFault(const std::string& detail);
  void enterFault(const std::string& title, const std::string& detail);
  void openEscapeOverlay();
  void exitToCaller();
  void applyManifestOrientation();
};
