#pragma once

#include <string>
#include <string_view>

namespace FsHelpers {
inline std::string decodeUriEscapes(const std::string& path) { return path; }
inline std::string normalisePath(const std::string& path) { return path; }
inline bool hasTxtExtension(std::string_view name) { return name.ends_with(".txt"); }
inline bool hasMarkdownExtension(std::string_view name) { return name.ends_with(".md") || name.ends_with(".markdown"); }
inline bool hasFb2Extension(std::string_view name) { return name.ends_with(".fb2") || name.ends_with(".fb2.zip"); }
}  // namespace FsHelpers
