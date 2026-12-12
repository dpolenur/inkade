#include "AppNetClient.h"

#include <AppManifest.h>
#include <Arduino.h>
#include <Logging.h>
#include <SecureHttpClient.h>
#include <WiFi.h>

#ifdef SIMULATOR
#include <HalGPIO.h>
#endif

#include "AppInputState.h"
#include "MappedInputManager.h"
#include "WifiCredentialStore.h"
#include "util/TaskWatchdog.h"

AppNetClient::~AppNetClient() { deinit(); }

void AppNetClient::init(uint32_t permissions, bool sharedWifiOwnedByDevServer, std::atomic<bool>* abortFlag) {
  permissions_ = permissions;
  devServerOwnsWifi_ = sharedWifiOwnedByDevServer;
  ownedWifi_ = false;
  abortFlag_ = abortFlag;
}

void AppNetClient::deinit() { disconnect(); }

bool AppNetClient::hasPermission() const { return (permissions_ & INK_PERM_NETWORK) != 0; }

bool AppNetClient::isConnected() const {
  if (!hasPermission()) return false;
  return WiFi.status() == WL_CONNECTED;
}

bool AppNetClient::connect(const MappedInputManager* mappedInput, AppInputState* inputState) {
  if (!hasPermission()) return false;
  if (WiFi.status() == WL_CONNECTED) return true;
  // Never switch a developer server from access-point mode to station mode.
  if (devServerOwnsWifi_) return false;

  WIFI_STORE.loadFromFile();
  const auto count = WIFI_STORE.getCredentialCount();
  if (count == 0) {
    LOG_INF("APPNET", "No saved Wi-Fi networks in WifiCredentialStore");
    return false;
  }

  std::vector<WifiCredential> candidates;
  const std::string lastSsid = WIFI_STORE.getLastConnectedSsid();
  if (!lastSsid.empty()) {
    if (auto cred = WIFI_STORE.findCredential(lastSsid)) {
      candidates.push_back(std::move(*cred));
    }
  }
  for (size_t i = 0; i < count; ++i) {
    if (auto cred = WIFI_STORE.getCredentialAt(i)) {
      if (cred->ssid != lastSsid) {
        candidates.push_back(std::move(*cred));
      }
    }
  }

  WiFi.mode(WIFI_STA);
  ownedWifi_ = !devServerOwnsWifi_;

  for (const auto& cred : candidates) {
    LOG_INF("APPNET", "Connecting Wi-Fi SSID '%s'...", cred.ssid.c_str());
    WiFi.begin(cred.ssid.c_str(), cred.password.c_str());
    const uint32_t started = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - started) < kConnectTimeoutMs) {
      resetTaskWatchdogIfSubscribed();
      if (abortFlag_ && abortFlag_->load()) {
        disconnect();
        return false;
      }
      if (mappedInput && inputState) {
#ifdef SIMULATOR
        gpio.beginFrame();
#endif
        mappedInput->update(true);
        inputState->poll(*mappedInput, millis());
        if (inputState->escapeChordTriggered()) {
          disconnect();
          return false;
        }
      }
      delay(25);
    }
    if (WiFi.status() == WL_CONNECTED) {
      WIFI_STORE.setLastConnectedSsid(cred.ssid);
      return true;
    }
  }

  disconnect();
  return false;
}

void AppNetClient::disconnect() {
  if (ownedWifi_ && !devServerOwnsWifi_) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    ownedWifi_ = false;
  }
}

int AppNetClient::httpRequest(const char* method, const char* url, const uint8_t* body, size_t bodyLen,
                              const std::vector<std::pair<std::string, std::string>>& headers, int32_t& outHttpStatus,
                              std::string& outBody, std::string& outErr, size_t maxResponseBytes) {
  outHttpStatus = 0;
  outBody.clear();
  outErr.clear();

  if (!hasPermission()) {
    outErr = "permission_denied";
    return INK_ERR_PERMISSION_DENIED;
  }
  if (!method || !url || url[0] == '\0') {
    outErr = "invalid_arg";
    return INK_ERR_INVALID_ARG;
  }
  if (!isConnected()) {
    outErr = "not_connected";
    return INK_ERR_NET;
  }

  freeink::SecureHttpClient http;
  http.setInsecure();
  http.setTimeout(10000);
#ifndef SIMULATOR
  http.setFollowRedirects(3);
#endif
  http.setUserAgent("Inkade/0.1");

  if (!http.begin(std::string(url))) {
    outErr = "invalid_url";
    return INK_ERR_INVALID_ARG;
  }

  for (const auto& [k, v] : headers) {
    if (!k.empty()) http.addHeader(k, v);
  }

  bool truncated = false;
  const int status = http.sendRequest(
      method, body, bodyLen,
      [&](const uint8_t* chunk, size_t len) {
        if (abortFlag_ && abortFlag_->load()) return false;
        if (outBody.size() + len > maxResponseBytes) {
          truncated = true;
          return false;
        }
        outBody.append(reinterpret_cast<const char*>(chunk), len);
        return true;
      },
      [&]() {
        resetTaskWatchdogIfSubscribed();
        return abortFlag_ != nullptr && abortFlag_->load();
      });

  http.end();

  if (abortFlag_ && abortFlag_->load()) {
    outErr = "aborted";
    return INK_ERR_ABORTED;
  }
  if (truncated) {
    outErr = "response_too_large";
    return INK_ERR_OOM;
  }
  if (status < 0) {
    outErr = "request_failed";
    return INK_ERR_NET;
  }
  outHttpStatus = status;
  return INK_OK;
}
