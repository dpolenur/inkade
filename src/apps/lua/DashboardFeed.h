#pragma once

#include <ArduinoJson.h>
#include <InkadeArena.h>

#include <cstring>
#include <string_view>

#include "SleepLua.h"

namespace DashboardFeed {
// Both JSON documents share the current refresh's bounded arena with the VM.
class Allocator final : public ArduinoJson::Allocator {
  InkadeArena& arena;

 public:
  explicit Allocator(InkadeArena& arena) : arena(arena) {}
  void* allocate(size_t n) override { return arena.alloc(n); }
  void deallocate(void* p) override { arena.free(p); }
  void* reallocate(void* p, size_t n) override { return arena.realloc(p, n); }
};

inline bool allowed(std::string_view url, std::string_view token, bool hasCa) {
  if (url.empty() || url.size() > 512 || token.size() > 1024) return false;
  for (unsigned char c : url)
    if (c <= 32 || c >= 127 || c == '\\' || c == '#' || c == '@') return false;
  for (unsigned char c : token)
    if (c <= 32 || c >= 127) return false;
  const bool tls = url.starts_with("https://");
  if (tls ? !hasCa : (!url.starts_with("http://") || !token.empty())) return false;
  const auto host = url.substr(tls ? 8 : 7);
  return !host.empty() && host.find_first_of("/?:") != 0;
}

inline bool extract(JsonVariantConst node, std::string_view path, SleepLua::Feed& feed) {
  if (path.size() > 128) return false;
  while (!path.empty()) {
    auto dot = path.find('.');
    auto key = path.substr(0, dot);
    if (key.empty()) return false;
    if (node.is<JsonArrayConst>()) {
      size_t index = 0;
      if (key.size() > 4) return false;
      for (char ch : key) {
        if (ch < '0' || ch > '9') return false;
        index = index * 10 + ch - '0';
      }
      node = node[index];
    } else {
      node = node[key];
    }
    if (dot == path.npos) break;
    path.remove_prefix(dot + 1);
    if (path.empty()) return false;
  }
  if (node.isNull() || node.is<JsonObjectConst>() || node.is<JsonArrayConst>()) return false;
  if (node.is<const char*>()) {
    const auto value = node.as<JsonString>();
    if (!value.size() || value.size() > SleepLua::maxText) return false;
    for (size_t i = 0; i < value.size(); ++i)
      if (static_cast<unsigned char>(value.c_str()[i]) < 32) return false;
    std::memcpy(feed.value, value.c_str(), value.size() + 1);
    return true;
  }
  return serializeJson(node, feed.value, sizeof(feed.value)) > 0;
}
}  // namespace DashboardFeed
