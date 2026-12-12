#pragma once

#include <cstdint>
#include <string>
#include <string_view>

enum class AppRuntime : uint8_t { Lua = 0, Wasm = 1 };
enum class AppOrientation : uint8_t { Portrait = 0, Landscape = 1, Any = 2 };
enum class AppPixelFormat : uint8_t { Mono = 0, Gray4 = 1 };

enum AppPermission : uint32_t {
  INK_PERM_NONE = 0u,
  INK_PERM_NETWORK = 1u << 0,
  INK_PERM_STORAGE_READ = 1u << 1,
  INK_PERM_STORAGE_WRITE = 1u << 2,
  INK_PERM_BLE_HID = 1u << 3,
  INK_PERM_IMU = 1u << 4,
  INK_PERM_KEEP_AWAKE = 1u << 5,
};

struct AppManifest {
  static constexpr int kSupportedApiVersion = 1;
  static constexpr uint16_t kMinMemoryKb = 256;
  static constexpr uint16_t kDefaultMemoryKb = 2048;
  static constexpr uint16_t kMaxMemoryKb = 4096;

  std::string id;
  std::string name;
  std::string version = "1.0.0";
  std::string author = "Unknown";
  std::string description;
  std::string category = "app";
  AppRuntime runtime = AppRuntime::Lua;
  std::string entry;
  std::string icon;
  AppOrientation orientation = AppOrientation::Portrait;
  AppPixelFormat pixelFormat = AppPixelFormat::Mono;
  uint16_t memoryLimitKb = kDefaultMemoryKb;
  uint32_t permissions = INK_PERM_NONE;
  int inkadeMinApi = 1;

  // Resolved location on SD card
  std::string packagePath;
  bool isZipCartridge = false;
  std::string zipPrefix;  // Optional single top-level directory inside .ikd archive

  bool hasPermission(AppPermission perm) const { return (permissions & static_cast<uint32_t>(perm)) != 0; }
  const char* runtimeLabel() const { return runtime == AppRuntime::Wasm ? "WASM" : "LUA"; }
};

bool isValidAppId(std::string_view id);
bool normalizeRelativeAssetPath(std::string_view relPath, std::string& cleanOut);
bool parseAppManifestJson(std::string_view jsonText, AppManifest& outManifest, std::string& outError);
std::string formatAppPermissions(uint32_t permissions);
