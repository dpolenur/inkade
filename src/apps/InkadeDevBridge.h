#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

class CrossPointWebServer;
class GfxRenderer;

/**
 * Coordinates the optional Inkade Live Dev Server across AppLauncherActivity
 * and AppHostActivity so remote launch / hot-reload / stop and log streaming
 * work seamlessly while keeping Wi-Fi OFF by default.
 */
class InkadeDevBridge {
 public:
  enum class PendingCommand : uint8_t { None, Launch, Reload, Stop };

  static InkadeDevBridge& instance();

  bool startServer(GfxRenderer& renderer, bool turnOffWifiOnStop);
  void stopServer();
  bool isServerRunning() const;
  std::string serverUrl() const;
  void pollServer();

  void setActiveApp(const std::string& appId, const std::string& packagePath);
  void clearActiveApp();
  std::string activeAppId() const;
  std::string activePackagePath() const;
  bool isAppRunning() const;

  void requestLaunch(const std::string& appIdOrPath);
  void requestReload();
  void requestStop();
  PendingCommand takeCommand(std::string& outTarget);

 private:
  InkadeDevBridge();
  ~InkadeDevBridge();

  mutable std::mutex mutex_;
  std::unique_ptr<CrossPointWebServer> server_;
  bool ownsWifi_ = false;
  uint32_t lastForwardedLogSeq_ = 0;

  std::string activeAppId_;
  std::string activePackagePath_;
  bool appRunning_ = false;

  PendingCommand pendingCmd_ = PendingCommand::None;
  std::string pendingTarget_;
};
