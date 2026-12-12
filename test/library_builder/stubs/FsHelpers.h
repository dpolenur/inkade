#pragma once

#include <string>
#include <string_view>

namespace FsHelpers {
inline bool checkFileExtension(std::string_view path, const char* extension) { return path.ends_with(extension); }
inline bool hasEpubExtension(std::string_view path) { return checkFileExtension(path, ".epub"); }
inline bool hasXtcExtension(std::string_view path) {
  return checkFileExtension(path, ".xtc") || checkFileExtension(path, ".xtch");
}
inline bool hasMarkdownExtension(std::string_view path) {
  return checkFileExtension(path, ".md") || checkFileExtension(path, ".markdown");
}
inline bool hasFb2ZipExtension(std::string_view path) { return checkFileExtension(path, ".fb2.zip"); }
inline bool hasFb2Extension(std::string_view path) {
  return checkFileExtension(path, ".fb2") || hasFb2ZipExtension(path);
}
inline bool hasReflowableBookExtension(std::string_view path) {
  return hasEpubExtension(path) || checkFileExtension(path, ".txt") || hasMarkdownExtension(path) ||
         hasFb2Extension(path);
}
}  // namespace FsHelpers
