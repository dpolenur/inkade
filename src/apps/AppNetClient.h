#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

class MappedInputManager;
class AppInputState;

/**
 * Opt-in HTTP/HTTPS network client for Inkade apps.
 *
 * Strictly gated by INK_PERM_NETWORK. Wi-Fi stays OFF until connect() is called,
 * joins saved credentials from WifiCredentialStore, and shuts down Wi-Fi on
 * exit unless Live Dev Server already owns the Wi-Fi connection.
 */
class AppNetClient {
 public:
  static constexpr size_t kDefaultMaxResponseBytes = 128 * 1024;
  static constexpr uint32_t kConnectTimeoutMs = 12000;

  AppNetClient() = default;
  ~AppNetClient();

  void init(uint32_t permissions, bool sharedWifiOwnedByDevServer, std::atomic<bool>* abortFlag);
  void deinit();

  bool hasPermission() const;
  bool connect(const MappedInputManager* mappedInput, AppInputState* inputState);
  void disconnect();
  bool isConnected() const;

  int httpRequest(const char* method, const char* url, const uint8_t* body, size_t bodyLen,
                  const std::vector<std::pair<std::string, std::string>>& headers, int32_t& outHttpStatus,
                  std::string& outBody, std::string& outErr, size_t maxResponseBytes = kDefaultMaxResponseBytes);

 private:
  uint32_t permissions_ = 0;
  bool devServerOwnsWifi_ = false;
  bool ownedWifi_ = false;
  std::atomic<bool>* abortFlag_ = nullptr;
};
