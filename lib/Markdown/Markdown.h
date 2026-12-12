#pragma once

#include <Print.h>

#include <memory>
#include <string>

class BookMetadataCache;

class Markdown {
 public:
  static bool loadMetadata(const std::string& filepath, std::string& title, std::string& author);
  static std::string findCoverImage(const std::string& filepath);
  static bool validateCache(const std::string& filepath, const std::string& cachePath);
  static void invalidateCache(const std::string& cachePath);
  static bool buildCache(const std::string& filepath, const std::string& cachePath,
                         std::unique_ptr<BookMetadataCache>& bookMetadataCache);
  static bool readItemToStream(const std::string& filepath, const std::string& cachePath, const std::string& itemHref,
                               Print& out, bool allowEarlyStop = false);
  static bool getItemSize(const std::string& filepath, const std::string& cachePath, const std::string& itemHref,
                          size_t* size);

  // Prefix embedded into generated <img src="..."> attributes for local SD images.
  static constexpr const char* SD_IMAGE_PREFIX = "__md_sd__";
};
