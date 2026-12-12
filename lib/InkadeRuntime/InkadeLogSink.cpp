#include "InkadeLogSink.h"

#include <algorithm>
#include <cstring>

namespace {
constexpr size_t kMaxLogLineChars = 240;

void copyTrunc(char* dst, size_t dstSize, const char* src) {
  if (!dst || dstSize == 0) return;
  if (!src) {
    dst[0] = '\0';
    return;
  }
  std::strncpy(dst, src, dstSize - 1);
  dst[dstSize - 1] = '\0';
}
}  // namespace

InkadeLogSink& InkadeLogSink::instance() {
  static InkadeLogSink sink;
  return sink;
}

void InkadeLogSink::push(const char* appId, const char* level, uint32_t timestampMs, const char* text) {
  if (!text) return;
  Entry entry;
  copyTrunc(entry.appId, sizeof(entry.appId), appId ? appId : "system");
  copyTrunc(entry.level, sizeof(entry.level), level ? level : "info");
  entry.timestampMs = timestampMs;

  const size_t rawLen = std::strlen(text);
  const size_t keepLen = std::min(rawLen, kMaxLogLineChars);
  entry.text.assign(text, keepLen);

  std::lock_guard<std::mutex> lock(mutex_);
  entry.seq = nextSeq_++;
  if (entries_.size() >= kMaxEntries) {
    entries_.erase(entries_.begin());
  }
  entries_.push_back(std::move(entry));
}

void InkadeLogSink::clear() {
  std::lock_guard<std::mutex> lock(mutex_);
  entries_.clear();
}

uint32_t InkadeLogSink::latestSeq() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return nextSeq_ - 1;
}

std::vector<InkadeLogSink::Entry> InkadeLogSink::since(uint32_t afterSeq) const {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<Entry> out;
  for (const auto& entry : entries_) {
    if (entry.seq > afterSeq) {
      out.push_back(entry);
    }
  }
  return out;
}
