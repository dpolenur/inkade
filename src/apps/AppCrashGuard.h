#pragma once

#include <string>

/**
 * RTC-memory crash-loop guard for Inkade apps.
 *
 * Armed right before entering an app and cleared on normal exit or deep sleep.
 * If an abnormal panic/watchdog/brownout reboot occurs while an app is running,
 * setup() detects and clears the guard, records the offending app ID so the
 * launcher can warn the user, and boots cleanly to Home without auto-relaunch.
 */
class AppCrashGuard {
 public:
  static void arm(const char* appId);
  static void disarm();
  static bool checkAndClearOnBoot();
  static bool lastBootCrashedApp(std::string& outAppId);
};
