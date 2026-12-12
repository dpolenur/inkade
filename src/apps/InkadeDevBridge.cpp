#include "InkadeDevBridge.h"

#include <GfxRenderer.h>
#include <InkadeLogSink.h>
#include <Logging.h>
#include <WiFi.h>

#include "network/CrossPointWebServer.h"
#include "util/TaskWatchdog.h"

InkadeDevBridge& InkadeDevBridge::instance() {
  static InkadeDevBridge inst;
  return inst;
}

InkadeDevBridge::InkadeDevBridge() = default;
InkadeDevBridge::~InkadeDevBridge() { stopServer(); }

bool InkadeDevBridge::startServer(GfxRenderer& renderer, bool turnOffWifiOnStop) {
  if (server_ && server_->isRunning()) return true;
  if (WiFi.status() != WL_CONNECTED && (WiFi.getMode() & WIFI_MODE_AP) == 0) {
    return false;
  }
  server_ = std::make_unique<CrossPointWebServer>();
  server_->begin(renderer);
  if (!server_->isRunning()) {
    server_.reset();
    return false;
  }
  ownsWifi_ = turnOffWifiOnStop;
  lastForwardedLogSeq_ = InkadeLogSink::instance().latestSeq();
  LOG_INF("DEVBRIDGE", "Live Dev Server running at %s", serverUrl().c_str());
  return true;
}

void InkadeDevBridge::stopServer() {
  if (server_) {
    server_->stop();
    server_.reset();
  }
  if (ownsWifi_) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    ownsWifi_ = false;
  }
}

bool InkadeDevBridge::isServerRunning() const { return server_ && server_->isRunning(); }

std::string InkadeDevBridge::serverUrl() const {
  if (!isServerRunning()) return "";
  const bool ap = (WiFi.getMode() & WIFI_MODE_AP) != 0;
  const String ip = ap ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
  return std::string("http://") + ip.c_str() + "/apps";
}

void InkadeDevBridge::pollServer() {
  if (!server_ || !server_->isRunning()) return;
  resetTaskWatchdogIfSubscribed();
  for (int i = 0; i < 16 && server_ && server_->isRunning(); ++i) {
    server_->handleClient();
  }
  const auto newLogs = InkadeLogSink::instance().since(lastForwardedLogSeq_);
  for (const auto& entry : newLogs) {
    lastForwardedLogSeq_ = entry.seq;
    server_->broadcastInkadeLog(entry.appId, entry.level, entry.text.c_str());
  }
}

void InkadeDevBridge::setActiveApp(const std::string& appId, const std::string& packagePath) {
  std::lock_guard<std::mutex> lock(mutex_);
  activeAppId_ = appId;
  activePackagePath_ = packagePath;
  appRunning_ = true;
}

void InkadeDevBridge::clearActiveApp() {
  std::lock_guard<std::mutex> lock(mutex_);
  activeAppId_.clear();
  activePackagePath_.clear();
  appRunning_ = false;
}

std::string InkadeDevBridge::activeAppId() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return activeAppId_;
}

std::string InkadeDevBridge::activePackagePath() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return activePackagePath_;
}

bool InkadeDevBridge::isAppRunning() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return appRunning_;
}

void InkadeDevBridge::requestLaunch(const std::string& appIdOrPath) {
  std::lock_guard<std::mutex> lock(mutex_);
  pendingCmd_ = PendingCommand::Launch;
  pendingTarget_ = appIdOrPath;
}

void InkadeDevBridge::requestReload() {
  std::lock_guard<std::mutex> lock(mutex_);
  pendingCmd_ = PendingCommand::Reload;
  pendingTarget_.clear();
}

void InkadeDevBridge::requestStop() {
  std::lock_guard<std::mutex> lock(mutex_);
  pendingCmd_ = PendingCommand::Stop;
  pendingTarget_.clear();
}

InkadeDevBridge::PendingCommand InkadeDevBridge::takeCommand(std::string& outTarget) {
  std::lock_guard<std::mutex> lock(mutex_);
  const PendingCommand cmd = pendingCmd_;
  outTarget = std::move(pendingTarget_);
  pendingCmd_ = PendingCommand::None;
  pendingTarget_.clear();
  return cmd;
}
