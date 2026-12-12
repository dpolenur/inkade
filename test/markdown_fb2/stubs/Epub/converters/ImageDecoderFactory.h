#pragma once
#include <FsHelpers.h>

#include <string>

class ImageDecoderFactory {
 public:
  static bool isFormatSupported(const std::string& imagePath) {
    return FsHelpers::hasJpgExtension(imagePath) || FsHelpers::hasPngExtension(imagePath) ||
           FsHelpers::hasGifExtension(imagePath);
  }
};
