#pragma once

#include <cstdint>

class GfxRenderer;
class InkadeArena;
namespace SleepLua {
struct Dashboard;
}

class PoweredDashboard {
 public:
  // Called only after the ordinary sleep frame and network shutdown.
  static bool hold(GfxRenderer& renderer, const uint8_t* original);

 private:
  bool stopping();
  bool connect();
  bool expired();
  void fetch(SleepLua::Dashboard& data);
  bool paint(GfxRenderer& renderer, InkadeArena& arena, SleepLua::Dashboard& data);
  bool clockSyncAttempted = false;
  uint32_t lastClockAttempt = 0;
  bool released = false;
  bool wake = false;
  bool unplugged = false;
  uint32_t started = 0;
  uint32_t lastPoll = 0;
};
