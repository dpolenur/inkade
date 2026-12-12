#pragma once

#include <Print.h>

#include <memory>
#include <optional>
#include <string>

class BookMetadataCache;

class Fb2 {
 public:
  static bool loadMetadata(const std::string& filepath, std::string& title, std::string& author);
  static bool loadSyncMetadata(const std::string& filepath, std::string& series, std::optional<float>& seriesIndex);
  static bool generateThumbBmpFromSource(const std::string& filepath, const std::string& cachePath,
                                         const std::string& destThumbPath, int height);
  static bool validateCache(const std::string& filepath, const std::string& cachePath);
  static void invalidateCache(const std::string& cachePath);
  static bool buildCache(const std::string& filepath, const std::string& cachePath,
                         std::unique_ptr<BookMetadataCache>& bookMetadataCache);
  static bool readItemToStream(const std::string& filepath, const std::string& cachePath, const std::string& itemHref,
                               Print& out, bool allowEarlyStop = false);
  static bool getItemSize(const std::string& filepath, const std::string& cachePath, const std::string& itemHref,
                          size_t* size);
};
