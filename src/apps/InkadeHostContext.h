#pragma once

#include <InkadeHostApi.h>

#include <atomic>
#include <cstdint>
#include <string>

class AppDisplayPipeline;
class AppInputState;
class AppNetClient;
class AppPackage;
class AppSandboxFs;
class AppUiWidgets;
class GfxRenderer;
class InkadeArena;
class MappedInputManager;

/**
 * Concrete InkadeAppContext backing InkadeHostAPI_v1 for both Lua 5.4 (M2) and
 * WAMR (M3) engines, plus unit-testable headless configurations.
 */
struct InkadeAppContext {
  AppPackage* package = nullptr;
  InkadeArena* arena = nullptr;
  AppDisplayPipeline* display = nullptr;
  AppSandboxFs* sandboxFs = nullptr;
  AppInputState* inputState = nullptr;
  AppUiWidgets* uiWidgets = nullptr;
  AppNetClient* netClient = nullptr;
  GfxRenderer* renderer = nullptr;
  const MappedInputManager* mappedInput = nullptr;

  std::atomic<bool> abortRequested{false};
  std::atomic<bool> exitRequested{false};
  bool flushedThisFrame = false;

  // Monotonically adjusted to exclude blocking host time (ui modals, net I/O, sleep)
  // from Lua/WASM per-tick watchdog time.
  uint32_t pausedWatchdogMs = 0;

  void buildHostApi(InkadeHostAPI_v1& outApi);
};
