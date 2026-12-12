#pragma once

#include <HalStorage.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>

/**
 * Sandboxed per-app persistence (`/.crosspoint/appdata/<app_id>/`) and safe
 * optional external SD read access (when INK_PERM_STORAGE_READ is granted).
 */
class AppSandboxFs {
 public:
  static constexpr size_t kMaxKvFileBytes = 64 * 1024;
  static constexpr size_t kMaxKvValueBytes = 4096;
  static constexpr size_t kMaxOpenHandles = 4;

  AppSandboxFs() = default;
  ~AppSandboxFs();

  void init(std::string appId, uint32_t permissions, std::string appDataRoot = "/.crosspoint/appdata");
  void closeAll();

  bool resolveDataPath(std::string_view relPath, std::string& fullPathOut) const;
  bool isSensitiveExternalPath(std::string_view absPath) const;

  // Atomic key-value store backed by kv.json
  bool kvGet(std::string_view key, std::string& valueOut);
  bool kvSet(std::string_view key, std::string_view value);
  bool kvDelete(std::string_view key);

  // Sandboxed file handles (handle IDs 1..kMaxOpenHandles; <0 on failure)
  int openData(std::string_view relPath, std::string_view mode);
  int readData(int handle, uint8_t* dst, size_t len);
  int writeData(int handle, const uint8_t* src, size_t len);
  bool closeData(int handle);

  static bool validMarkdown(std::string_view text);
  // Called after the host's save prompt. Guests supply content only.
  bool exportMarkdown(std::string_view text, uint32_t stamp, char (&path)[32]);

  // Utility to remove an app's saved data directory recursively
  static bool wipeAppData(const std::string& appId, const char* appDataRoot = "/.crosspoint/appdata");

 private:
  struct OpenHandle {
    bool inUse = false;
    bool writable = false;
    HalFile file;
  };

  std::string appId_;
  uint32_t permissions_ = 0;
  std::string appDataRoot_ = "/.crosspoint/appdata";
  std::string sandboxDir_;
  bool kvLoaded_ = false;
  std::map<std::string, std::string> kvMap_;
  OpenHandle handles_[kMaxOpenHandles];

  bool ensureSandboxDir();
  bool ensureKvLoaded();
  bool saveKv();
};
