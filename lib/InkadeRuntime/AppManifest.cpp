#include "AppManifest.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cctype>

namespace {
bool iequals(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}

uint32_t parsePermissionName(std::string_view name) {
  if (iequals(name, "network")) return INK_PERM_NETWORK;
  if (iequals(name, "storage_read")) return INK_PERM_STORAGE_READ;
  if (iequals(name, "storage_write")) return INK_PERM_STORAGE_WRITE;
  if (iequals(name, "ble_hid")) return INK_PERM_BLE_HID;
  if (iequals(name, "imu")) return INK_PERM_IMU;
  if (iequals(name, "keep_awake")) return INK_PERM_KEEP_AWAKE;
  return 0u;
}
}  // namespace

bool isValidAppId(std::string_view id) {
  if (id.empty() || id.size() > 47) return false;
  if (id == "." || id == "..") return false;
  if (id.find("..") != std::string_view::npos) return false;
  for (unsigned char c : id) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' ||
                    c == '_' || c == '-';
    if (!ok) return false;
  }
  return true;
}

bool normalizeRelativeAssetPath(std::string_view relPath, std::string& cleanOut) {
  cleanOut.clear();
  if (relPath.empty() || relPath.front() == '/' || relPath.front() == '\\') return false;
  for (unsigned char c : relPath) {
    if (c == '\\' || c < 0x20 || c == ':') return false;
  }

  size_t pos = 0;
  while (pos < relPath.size()) {
    while (pos < relPath.size() && relPath[pos] == '/') ++pos;
    if (pos >= relPath.size()) break;
    size_t next = relPath.find('/', pos);
    if (next == std::string_view::npos) next = relPath.size();
    const std::string_view seg = relPath.substr(pos, next - pos);
    if (seg == "..") {
      cleanOut.clear();
      return false;
    }
    if (seg != ".") {
      if (!cleanOut.empty()) cleanOut.push_back('/');
      cleanOut.append(seg);
    }
    pos = next + 1;
  }
  return !cleanOut.empty();
}

bool parseAppManifestJson(std::string_view jsonText, AppManifest& outManifest, std::string& outError) {
  outError.clear();
  if (jsonText.empty()) {
    outError = "Empty app.json";
    return false;
  }

  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, jsonText.data(), jsonText.size());
  if (err) {
    outError = std::string("Invalid app.json: ") + err.c_str();
    return false;
  }

  const char* idStr = doc["id"] | "";
  if (!isValidAppId(idStr)) {
    outError = "Invalid or missing manifest 'id' (allowed: A-Z, a-z, 0-9, ., _, -)";
    return false;
  }

  const char* nameStr = doc["name"] | "";
  if (nameStr[0] == '\0') {
    outError = "Missing manifest 'name'";
    return false;
  }

  const char* runtimeStr = doc["runtime"] | "";
  AppRuntime runtime = AppRuntime::Lua;
  if (iequals(runtimeStr, "lua")) {
    runtime = AppRuntime::Lua;
  } else if (iequals(runtimeStr, "wasm")) {
    runtime = AppRuntime::Wasm;
  } else {
    outError = std::string("Unsupported manifest 'runtime': ") + runtimeStr;
    return false;
  }

  const char* entryStr = doc["entry"] | "";
  std::string cleanEntry;
  if (!normalizeRelativeAssetPath(entryStr, cleanEntry)) {
    outError = "Invalid or missing manifest 'entry'";
    return false;
  }

  const int minApi = doc["inkadeMinApi"] | 1;
  if (minApi > AppManifest::kSupportedApiVersion) {
    outError = "App requires newer Inkade API version " + std::to_string(minApi);
    return false;
  }

  AppManifest parsed;
  parsed.id = idStr;
  parsed.name = nameStr;
  parsed.version = doc["version"] | "1.0.0";
  parsed.author = doc["author"] | "Unknown";
  parsed.description = doc["description"] | "";
  parsed.category = doc["category"] | "app";
  parsed.runtime = runtime;
  parsed.entry = cleanEntry;
  parsed.inkadeMinApi = minApi;

  const char* iconStr = doc["icon"] | "";
  if (iconStr[0] != '\0') {
    std::string cleanIcon;
    if (normalizeRelativeAssetPath(iconStr, cleanIcon)) {
      parsed.icon = std::move(cleanIcon);
    }
  }

  const char* orientStr = doc["orientation"] | "portrait";
  if (iequals(orientStr, "landscape")) {
    parsed.orientation = AppOrientation::Landscape;
  } else if (iequals(orientStr, "any")) {
    parsed.orientation = AppOrientation::Any;
  } else {
    parsed.orientation = AppOrientation::Portrait;
  }

  const char* fmtStr = doc["pixelFormat"] | "mono";
  if (iequals(fmtStr, "gray4") || iequals(fmtStr, "grayscale")) {
    parsed.pixelFormat = AppPixelFormat::Gray4;
  } else {
    parsed.pixelFormat = AppPixelFormat::Mono;
  }

  const int memKb =
      doc["memoryLimitKb"] |
      static_cast<int>(runtime == AppRuntime::Wasm ? AppManifest::kMaxMemoryKb : AppManifest::kDefaultMemoryKb);
  parsed.memoryLimitKb = static_cast<uint16_t>(
      std::clamp(memKb, static_cast<int>(AppManifest::kMinMemoryKb), static_cast<int>(AppManifest::kMaxMemoryKb)));

  uint32_t perms = INK_PERM_NONE;
  if (doc["permissions"].is<JsonArrayConst>()) {
    for (JsonVariantConst item : doc["permissions"].as<JsonArrayConst>()) {
      if (const char* p = item.as<const char*>()) {
        perms |= parsePermissionName(p);
      }
    }
  }
  parsed.permissions = perms;

  outManifest = std::move(parsed);
  return true;
}

std::string formatAppPermissions(uint32_t permissions) {
  if (permissions == INK_PERM_NONE) return "None";
  std::string out;
  auto add = [&out](const char* label) {
    if (!out.empty()) out += ", ";
    out += label;
  };
  if (permissions & INK_PERM_NETWORK) add("Network");
  if (permissions & INK_PERM_STORAGE_READ) add("Storage Read");
  if (permissions & INK_PERM_STORAGE_WRITE) add("Storage Write");
  if (permissions & INK_PERM_BLE_HID) add("BLE HID");
  if (permissions & INK_PERM_IMU) add("IMU");
  if (permissions & INK_PERM_KEEP_AWAKE) add("Keep Awake");
  return out;
}
