#pragma once

#include <cstdint>
#include <string>

#include "../AppEngine.h"

struct lua_State;
struct lua_Debug;
struct InkadeAppContext;

/**
 * Lua 5.4.7 sandboxed scripting runtime bound to InkadeArena (PSRAM) and
 * InkadeHostAPI_v1. Dispatches app lifecycle callbacks and enforces a 3000 ms
 * per-tick instruction watchdog.
 */
class LuaAppEngine final : public AppEngine {
 public:
  static constexpr uint32_t kDefaultWatchdogMs = 3000;
  static constexpr uint32_t kExitWatchdogMs = 500;
  static constexpr int kWatchdogMaskCount = 50000;

  LuaAppEngine() = default;
  ~LuaAppEngine() override;

  LuaAppEngine(const LuaAppEngine&) = delete;
  LuaAppEngine& operator=(const LuaAppEngine&) = delete;

  bool start(InkadeAppContext& hostCtx, std::string& outFault) override;
  void stop();
  bool finish(std::string&) override {
    stop();
    return true;
  }
  bool button(InkButton btn, bool pressed, bool repeat, std::string& fault) override;
  bool touch(AppTouch event, int x, int y, std::string& fault) override;

  bool callButtonDown(const char* btnName, bool isRepeat, std::string& outFault);
  bool callButtonUp(const char* btnName, std::string& outFault);
  bool callTouchDown(int x, int y, std::string& outFault);
  bool callTouchUp(int x, int y, std::string& outFault);
  bool callTouchTap(int x, int y, std::string& outFault);
  bool callSwipe(const char* dirName, std::string& outFault) override;
  bool stepFrame(uint32_t dtMs, std::string& outFault) override;

  bool isRunning() const { return L_ != nullptr; }
  void setWatchdogTimeoutMs(uint32_t ms) { watchdogTimeoutMs_ = ms; }

 private:
  lua_State* L_ = nullptr;
  InkadeAppContext* hostCtx_ = nullptr;
  InkadeHostAPI_v1 api_ = {};

  uint32_t watchdogTimeoutMs_ = kDefaultWatchdogMs;
  uint32_t tickStartMs_ = 0;
  uint32_t activeTimeoutMs_ = kDefaultWatchdogMs;
  uint32_t pausedAtEntryMs_ = 0;

  void installSandboxGlobals();
  void registerInkNamespace();
  bool pushInkCallback(const char* name);
  bool invokeProtected(int nargs, int nresults, uint32_t timeoutMs, std::string& outFault);

  static void watchdogHook(lua_State* L, lua_Debug* ar);
  static int panicHandler(lua_State* L);
  static LuaAppEngine* fromState(lua_State* L);
};
