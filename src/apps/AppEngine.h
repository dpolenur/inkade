#pragma once

#include <InkadeHostApi.h>

#include <string>

enum class AppTouch : uint32_t { Down, Up, Tap };

class AppEngine {
 public:
  virtual ~AppEngine() = default;
  virtual bool start(InkadeAppContext& context, std::string& fault) = 0;
  // Called only on a normal transition, while host services are still available.
  virtual bool finish(std::string& fault) = 0;
  virtual bool button(InkButton button, bool pressed, bool repeat, std::string& fault) = 0;
  virtual bool touch(AppTouch event, int x, int y, std::string& fault) = 0;
  virtual bool callSwipe(const char* direction, std::string& fault) = 0;
  virtual bool stepFrame(uint32_t dtMs, std::string& fault) = 0;
};
