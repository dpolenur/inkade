#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

/**
 * Fixed-capacity thread-safe ring buffer capturing app logs (print / faults /
 * system notices) for Serial echo and Live Dev Server (/api/inkade/logs & WS).
 */
class InkadeLogSink {
 public:
  struct Entry {
    uint32_t seq = 0;
    uint32_t timestampMs = 0;
    char level[8] = {};
    char appId[48] = {};
    std::string text;
  };

  static constexpr size_t kMaxEntries = 64;

  static InkadeLogSink& instance();

  void push(const char* appId, const char* level, uint32_t timestampMs, const char* text);
  void clear();
  uint32_t latestSeq() const;
  std::vector<Entry> since(uint32_t afterSeq) const;

 private:
  InkadeLogSink() = default;

  mutable std::mutex mutex_;
  std::vector<Entry> entries_;
  uint32_t nextSeq_ = 1;
};
