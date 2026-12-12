#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

// Streaming XML charset detector and UTF-8 transcoder for FictionBook2 files.
// Detects BOM and `<?xml ... encoding="..."?>`, rewrites the XML declaration to
// UTF-8, repairs invalid sequences with U+FFFD, strips XML-illegal control bytes,
// and forwards clean UTF-8 chunks to the sink callback.
class Fb2CharsetTranscoder {
 public:
  enum class Encoding : uint8_t {
    Unknown,
    Utf8,
    Utf16Le,
    Utf16Be,
    Win1251,
    Win1252,
    Koi8R,
    Koi8U,
    Cp866,
    Iso8859_1,
    Iso8859_2,
    Iso8859_5,
  };

  using SinkFn = bool (*)(void* ctx, const char* utf8, size_t len);

  Fb2CharsetTranscoder(SinkFn sink, void* ctx) : sink_(sink), ctx_(ctx) {}

  bool feed(const uint8_t* data, size_t len);
  bool finish();
  Encoding detectedEncoding() const { return encoding_; }

  static Encoding parseEncodingName(std::string_view name);

 private:
  SinkFn sink_ = nullptr;
  void* ctx_ = nullptr;
  Encoding encoding_ = Encoding::Unknown;
  bool headerResolved_ = false;
  bool failed_ = false;

  std::string headerBuf_;
  uint8_t pending_[4] = {};
  size_t pendingLen_ = 0;
  uint16_t highSurrogate_ = 0;
  std::string outBuf_;

  bool resolveHeader(bool atEof);
  bool transcodeBytes(const uint8_t* data, size_t len);
  bool flushOut();
  void emitCodepoint(uint32_t cp);
};
