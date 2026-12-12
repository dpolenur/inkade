#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "AppManifest.h"

class InkadeArena;

/**
 * Loads app manifests and read-only assets from either an unpacked app folder
 * (/apps/<name>/) or a zipped .ikd cartridge (/apps/<name>.ikd).
 */
class AppPackage {
 public:
  AppPackage() = default;
  ~AppPackage() = default;

  static bool loadManifestFromPath(const std::string& packagePath, AppManifest& outManifest, std::string& outError);
  static std::vector<AppManifest> scanInstalledApps(const char* appsRoot = "/apps");

  bool open(const std::string& packagePath, std::string& outError);
  void close();

  bool isOpen() const { return open_; }
  const AppManifest& manifest() const { return manifest_; }

  bool assetExists(std::string_view relPath) const;
  bool readAssetToString(std::string_view relPath, std::string& outData, size_t maxBytes = 512 * 1024) const;
  bool readAssetToArena(std::string_view relPath, InkadeArena& arena, uint8_t*& outBuffer, size_t& outSize,
                        size_t maxBytes = 2 * 1024 * 1024) const;

 private:
  bool open_ = false;
  AppManifest manifest_;

  std::string resolveDiskPath(std::string_view cleanRel) const;
  std::string resolveZipMember(std::string_view cleanRel) const;
};
