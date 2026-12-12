#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

class AppDisplayPipeline;
class AppInputState;
class AppSandboxFs;
class GfxRenderer;
class MappedInputManager;

/**
 * Synchronous, 100% physical-button-operable (and touch-aware) modal UI
 * widgets rendered on behalf of running Inkade apps under RenderLock.
 */
class AppUiWidgets {
 public:
  AppUiWidgets(GfxRenderer& renderer, const MappedInputManager& mappedInput, AppInputState& inputState,
               AppDisplayPipeline& display, AppSandboxFs& sandboxFs, uint32_t permissions,
               std::atomic<bool>& abortFlag);

  void showToast(const char* message, uint32_t durationMs);
  bool confirm(const char* title, const char* body);
  int menu(const char* title, const std::vector<std::string>& items);
  bool promptText(const char* title, const char* initial, size_t maxLen, std::string& outText);
  bool pickFile(const char* startDir, const std::vector<std::string>& extensions, std::string& outPath);

  // Called once per frame from AppHostActivity to expire active timed toasts
  void tickToast(uint32_t nowMs);
  bool hasActiveToast() const { return toastActive_; }

 private:
  GfxRenderer& renderer_;
  const MappedInputManager& mappedInput_;
  AppInputState& inputState_;
  AppDisplayPipeline& display_;
  AppSandboxFs& sandboxFs_;
  uint32_t permissions_;
  std::atomic<bool>& abortFlag_;

  bool toastActive_ = false;
  uint32_t toastExpiresAtMs_ = 0;

  bool pumpModalFrame();
  void restoreAfterModal();
};
