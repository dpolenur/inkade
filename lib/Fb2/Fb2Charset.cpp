#include "Fb2Charset.h"

#include <Utf8.h>

#include <algorithm>
#include <cctype>
#include <cstring>

namespace {

constexpr size_t HEADER_PROBE_LIMIT = 512;
constexpr size_t OUT_FLUSH_THRESHOLD = 4096;

bool equalsIgnoreCase(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); i++) {
    if (tolower(static_cast<unsigned char>(a[i])) != tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}

bool isValidXmlChar(uint32_t cp) {
  return cp == 0x09 || cp == 0x0A || cp == 0x0D || (cp >= 0x20 && cp <= 0xD7FF) ||
         (cp >= 0xE000 && cp <= 0xFFFD) || (cp >= 0x10000 && cp <= 0x10FFFF);
}

// clang-format off
constexpr uint16_t kWin1251[128] = {
    0x0402, 0x0403, 0x201A, 0x0453, 0x201E, 0x2026, 0x2020, 0x2021,
    0x20AC, 0x2030, 0x0409, 0x2039, 0x040A, 0x040C, 0x040B, 0x040F,
    0x0452, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0xFFFD, 0x2122, 0x0459, 0x203A, 0x045A, 0x045C, 0x045B, 0x045F,
    0x00A0, 0x040E, 0x045E, 0x0408, 0x00A4, 0x0490, 0x00A6, 0x00A7,
    0x0401, 0x00A9, 0x0404, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x0407,
    0x00B0, 0x00B1, 0x0406, 0x0456, 0x0491, 0x00B5, 0x00B6, 0x00B7,
    0x0451, 0x2116, 0x0454, 0x00BB, 0x0458, 0x0405, 0x0455, 0x0457,
    0x0410, 0x0411, 0x0412, 0x0413, 0x0414, 0x0415, 0x0416, 0x0417,
    0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E, 0x041F,
    0x0420, 0x0421, 0x0422, 0x0423, 0x0424, 0x0425, 0x0426, 0x0427,
    0x0428, 0x0429, 0x042A, 0x042B, 0x042C, 0x042D, 0x042E, 0x042F,
    0x0430, 0x0431, 0x0432, 0x0433, 0x0434, 0x0435, 0x0436, 0x0437,
    0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E, 0x043F,
    0x0440, 0x0441, 0x0442, 0x0443, 0x0444, 0x0445, 0x0446, 0x0447,
    0x0448, 0x0449, 0x044A, 0x044B, 0x044C, 0x044D, 0x044E, 0x044F,
};

constexpr uint16_t kWin1252Upper[32] = {
    0x20AC, 0xFFFD, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0xFFFD, 0x017D, 0xFFFD,
    0xFFFD, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0xFFFD, 0x017E, 0x0178,
};

constexpr uint16_t kKoi8R[128] = {
    0x2500, 0x2502, 0x250C, 0x2510, 0x2514, 0x2518, 0x251C, 0x2524,
    0x252C, 0x2534, 0x253C, 0x2580, 0x2584, 0x2588, 0x258C, 0x2590,
    0x2591, 0x2592, 0x2593, 0x2320, 0x25A0, 0x2219, 0x221A, 0x2248,
    0x2264, 0x2265, 0x00A0, 0x2321, 0x00B0, 0x00B2, 0x00B7, 0x00F7,
    0x2550, 0x2551, 0x2552, 0x0451, 0x2553, 0x2554, 0x2555, 0x2556,
    0x2557, 0x2558, 0x2559, 0x255A, 0x255B, 0x255C, 0x255D, 0x255E,
    0x255F, 0x2560, 0x2561, 0x0401, 0x2562, 0x2563, 0x2564, 0x2565,
    0x2566, 0x2567, 0x2568, 0x2569, 0x256A, 0x256B, 0x256C, 0x00A9,
    0x044E, 0x0430, 0x0431, 0x0446, 0x0434, 0x0435, 0x0444, 0x0433,
    0x0445, 0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E,
    0x043F, 0x044F, 0x0440, 0x0441, 0x0442, 0x0443, 0x0436, 0x0432,
    0x044C, 0x044B, 0x0437, 0x0448, 0x044D, 0x0449, 0x0447, 0x044A,
    0x042E, 0x0410, 0x0411, 0x0426, 0x0414, 0x0415, 0x0424, 0x0413,
    0x0425, 0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E,
    0x041F, 0x042F, 0x0420, 0x0421, 0x0422, 0x0423, 0x0416, 0x0412,
    0x042C, 0x042B, 0x0417, 0x0428, 0x042D, 0x0429, 0x0427, 0x042A,
};

constexpr uint16_t kCp866[128] = {
    0x0410, 0x0411, 0x0412, 0x0413, 0x0414, 0x0415, 0x0416, 0x0417,
    0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E, 0x041F,
    0x0420, 0x0421, 0x0422, 0x0423, 0x0424, 0x0425, 0x0426, 0x0427,
    0x0428, 0x0429, 0x042A, 0x042B, 0x042C, 0x042D, 0x042E, 0x042F,
    0x0430, 0x0431, 0x0432, 0x0433, 0x0434, 0x0435, 0x0436, 0x0437,
    0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E, 0x043F,
    0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556,
    0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
    0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F,
    0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,
    0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B,
    0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
    0x0440, 0x0441, 0x0442, 0x0443, 0x0444, 0x0445, 0x0446, 0x0447,
    0x0448, 0x0449, 0x044A, 0x044B, 0x044C, 0x044D, 0x044E, 0x044F,
    0x0401, 0x0451, 0x0404, 0x0454, 0x0407, 0x0457, 0x040E, 0x045E,
    0x00B0, 0x2219, 0x00B7, 0x221A, 0x2116, 0x00A4, 0x25A0, 0x00A0,
};

constexpr uint16_t kIso8859_2[96] = {
    0x00A0, 0x0104, 0x02D8, 0x0141, 0x00A4, 0x013D, 0x015A, 0x00A7,
    0x00A8, 0x0160, 0x015E, 0x0164, 0x0179, 0x00AD, 0x017D, 0x017B,
    0x00B0, 0x0105, 0x02DB, 0x0142, 0x00B4, 0x013E, 0x015B, 0x02C7,
    0x00B8, 0x0161, 0x015F, 0x0165, 0x017A, 0x02DD, 0x017E, 0x017C,
    0x0154, 0x00C1, 0x00C2, 0x0102, 0x00C4, 0x0139, 0x0106, 0x00C7,
    0x010C, 0x00C9, 0x0118, 0x00CB, 0x011A, 0x00CD, 0x00CE, 0x010E,
    0x0110, 0x0143, 0x0147, 0x00D3, 0x00D4, 0x0150, 0x00D6, 0x00D7,
    0x0158, 0x016E, 0x00DA, 0x0170, 0x00DC, 0x00DD, 0x0162, 0x00DF,
    0x0155, 0x00E1, 0x00E2, 0x0103, 0x00E4, 0x013A, 0x0107, 0x00E7,
    0x010D, 0x00E9, 0x0119, 0x00EB, 0x011B, 0x00ED, 0x00EE, 0x010F,
    0x0111, 0x0144, 0x0148, 0x00F3, 0x00F4, 0x0151, 0x00F6, 0x00F7,
    0x0159, 0x016F, 0x00FA, 0x0171, 0x00FC, 0x00FD, 0x0163, 0x02D9,
};
// clang-format on

uint32_t mapSingleByte(Fb2CharsetTranscoder::Encoding enc, uint8_t b) {
  if (b < 0x80) return b;
  switch (enc) {
    case Fb2CharsetTranscoder::Encoding::Win1251:
      return kWin1251[b - 0x80];
    case Fb2CharsetTranscoder::Encoding::Win1252:
      return (b < 0xA0) ? kWin1252Upper[b - 0x80] : static_cast<uint32_t>(b);
    case Fb2CharsetTranscoder::Encoding::Koi8R:
      return kKoi8R[b - 0x80];
    case Fb2CharsetTranscoder::Encoding::Koi8U:
      switch (b) {
        case 0xA4: return 0x0454;
        case 0xA6: return 0x0456;
        case 0xA7: return 0x0457;
        case 0xAD: return 0x0491;
        case 0xB4: return 0x0404;
        case 0xB6: return 0x0406;
        case 0xB7: return 0x0407;
        case 0xBD: return 0x0490;
        default: return kKoi8R[b - 0x80];
      }
    case Fb2CharsetTranscoder::Encoding::Cp866:
      return kCp866[b - 0x80];
    case Fb2CharsetTranscoder::Encoding::Iso8859_1:
      return static_cast<uint32_t>(b);
    case Fb2CharsetTranscoder::Encoding::Iso8859_2:
      return (b < 0xA0) ? 0xFFFDu : kIso8859_2[b - 0xA0];
    case Fb2CharsetTranscoder::Encoding::Iso8859_5:
      if (b < 0xA0) return 0xFFFDu;
      if (b == 0xA0) return 0x00A0;
      if (b == 0xAD) return 0x00AD;
      if (b == 0xF0) return 0x2116;
      if (b == 0xFD) return 0x00A7;
      return 0x0400u + (b - 0xA0);
    default:
      return 0xFFFDu;
  }
}

std::string asciiDeclFromUtf16(std::string_view raw, size_t offset, bool littleEndian, size_t maxBytes) {
  std::string out;
  const size_t limit = std::min(raw.size(), offset + maxBytes);
  for (size_t i = offset; i + 1 < limit; i += 2) {
    const uint16_t u = littleEndian
                           ? static_cast<uint16_t>(static_cast<uint8_t>(raw[i]) |
                                                   (static_cast<uint8_t>(raw[i + 1]) << 8))
                           : static_cast<uint16_t>((static_cast<uint8_t>(raw[i]) << 8) |
                                                   static_cast<uint8_t>(raw[i + 1]));
    if (u < 0x80) {
      out.push_back(static_cast<char>(u));
      if (u == '>' && out.size() >= 2 && out[out.size() - 2] == '?') break;
    } else {
      out.push_back('?');
    }
  }
  return out;
}

bool extractDeclaredEncoding(std::string_view asciiHeader, size_t& attrStart, size_t& attrEnd, std::string& encValue) {
  const size_t declStart = asciiHeader.find("<?xml");
  if (declStart == std::string_view::npos) return false;
  const size_t declEnd = asciiHeader.find("?>", declStart + 5);
  if (declEnd == std::string_view::npos) return false;

  std::string lowered(asciiHeader.substr(declStart, declEnd - declStart));
  for (char& c : lowered) {
    c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
  }

  size_t pos = lowered.find("encoding");
  while (pos != std::string::npos) {
    const bool leftOk = (pos == 0 || isspace(static_cast<unsigned char>(lowered[pos - 1])));
    size_t cur = pos + 8;
    while (cur < lowered.size() && isspace(static_cast<unsigned char>(lowered[cur]))) cur++;
    if (leftOk && cur < lowered.size() && lowered[cur] == '=') {
      cur++;
      while (cur < lowered.size() && isspace(static_cast<unsigned char>(lowered[cur]))) cur++;
      if (cur < lowered.size() && (lowered[cur] == '"' || lowered[cur] == '\'')) {
        const char quote = lowered[cur++];
        const size_t valStart = cur;
        const size_t valEnd = lowered.find(quote, valStart);
        if (valEnd != std::string::npos) {
          attrStart = declStart + valStart;
          attrEnd = declStart + valEnd;
          encValue = std::string(asciiHeader.substr(attrStart, attrEnd - attrStart));
          return true;
        }
      }
    }
    pos = lowered.find("encoding", pos + 8);
  }
  return false;
}

}  // namespace

Fb2CharsetTranscoder::Encoding Fb2CharsetTranscoder::parseEncodingName(std::string_view name) {
  size_t start = 0;
  size_t end = name.size();
  while (start < end && isspace(static_cast<unsigned char>(name[start]))) start++;
  while (end > start && isspace(static_cast<unsigned char>(name[end - 1]))) end--;
  std::string_view trimmed = name.substr(start, end - start);

  if (equalsIgnoreCase(trimmed, "utf-8") || equalsIgnoreCase(trimmed, "utf8") ||
      equalsIgnoreCase(trimmed, "us-ascii") || equalsIgnoreCase(trimmed, "ascii")) {
    return Encoding::Utf8;
  }
  if (equalsIgnoreCase(trimmed, "windows-1251") || equalsIgnoreCase(trimmed, "cp1251") ||
      equalsIgnoreCase(trimmed, "cp-1251") || equalsIgnoreCase(trimmed, "win-1251") ||
      equalsIgnoreCase(trimmed, "win1251")) {
    return Encoding::Win1251;
  }
  if (equalsIgnoreCase(trimmed, "windows-1252") || equalsIgnoreCase(trimmed, "cp1252")) {
    return Encoding::Win1252;
  }
  if (equalsIgnoreCase(trimmed, "koi8-r") || equalsIgnoreCase(trimmed, "koi8r")) {
    return Encoding::Koi8R;
  }
  if (equalsIgnoreCase(trimmed, "koi8-u") || equalsIgnoreCase(trimmed, "koi8u")) {
    return Encoding::Koi8U;
  }
  if (equalsIgnoreCase(trimmed, "cp866") || equalsIgnoreCase(trimmed, "ibm866") || equalsIgnoreCase(trimmed, "866")) {
    return Encoding::Cp866;
  }
  if (equalsIgnoreCase(trimmed, "iso-8859-1") || equalsIgnoreCase(trimmed, "latin1") ||
      equalsIgnoreCase(trimmed, "latin-1")) {
    return Encoding::Iso8859_1;
  }
  if (equalsIgnoreCase(trimmed, "iso-8859-2") || equalsIgnoreCase(trimmed, "latin2") ||
      equalsIgnoreCase(trimmed, "latin-2")) {
    return Encoding::Iso8859_2;
  }
  if (equalsIgnoreCase(trimmed, "iso-8859-5")) {
    return Encoding::Iso8859_5;
  }
  if (equalsIgnoreCase(trimmed, "utf-16le") || equalsIgnoreCase(trimmed, "utf16le")) {
    return Encoding::Utf16Le;
  }
  if (equalsIgnoreCase(trimmed, "utf-16be") || equalsIgnoreCase(trimmed, "utf16be")) {
    return Encoding::Utf16Be;
  }
  return Encoding::Utf8;
}

void Fb2CharsetTranscoder::emitCodepoint(uint32_t cp) {
  if (!isValidXmlChar(cp)) {
    cp = (cp < 0x20u) ? ' ' : 0xFFFDu;
  }
  char tmp[4];
  const char* end = utf8AppendCodepoint(tmp, cp);
  outBuf_.append(tmp, static_cast<size_t>(end - tmp));
}

bool Fb2CharsetTranscoder::flushOut() {
  if (outBuf_.empty()) return true;
  if (sink_ && !sink_(ctx_, outBuf_.data(), outBuf_.size())) {
    failed_ = true;
    return false;
  }
  outBuf_.clear();
  return true;
}

bool Fb2CharsetTranscoder::resolveHeader(const bool atEof) {
  if (headerResolved_) return true;

  // Wait until we have the XML declaration (?>) or enough bytes to be certain.
  const size_t sz = headerBuf_.size();
  if (!atEof && sz < HEADER_PROBE_LIMIT) {
    bool hasDeclEnd = (headerBuf_.find("?>") != std::string::npos);
    if (!hasDeclEnd && sz >= 4) {
      // UTF-16 encodes "?>" as '?\0>\0' (LE) or '\0?\0>' (BE).
      for (size_t i = 0; i + 3 < sz; i += 2) {
        if ((headerBuf_[i] == '?' && headerBuf_[i + 1] == '\0' && headerBuf_[i + 2] == '>' &&
             headerBuf_[i + 3] == '\0') ||
            (headerBuf_[i] == '\0' && headerBuf_[i + 1] == '?' && headerBuf_[i + 2] == '\0' &&
             headerBuf_[i + 3] == '>')) {
          hasDeclEnd = true;
          break;
        }
      }
    }
    if (!hasDeclEnd) {
      return true;
    }
  }

  size_t consumeStart = 0;
  Encoding bomEnc = Encoding::Unknown;
  if (sz >= 3 && static_cast<uint8_t>(headerBuf_[0]) == 0xEF && static_cast<uint8_t>(headerBuf_[1]) == 0xBB &&
      static_cast<uint8_t>(headerBuf_[2]) == 0xBF) {
    bomEnc = Encoding::Utf8;
    consumeStart = 3;
  } else if (sz >= 2 && static_cast<uint8_t>(headerBuf_[0]) == 0xFF && static_cast<uint8_t>(headerBuf_[1]) == 0xFE) {
    bomEnc = Encoding::Utf16Le;
    consumeStart = 2;
  } else if (sz >= 2 && static_cast<uint8_t>(headerBuf_[0]) == 0xFE && static_cast<uint8_t>(headerBuf_[1]) == 0xFF) {
    bomEnc = Encoding::Utf16Be;
    consumeStart = 2;
  } else if (sz >= 4 && headerBuf_[0] == '<' && headerBuf_[1] == '\0') {
    bomEnc = Encoding::Utf16Le;
  } else if (sz >= 4 && headerBuf_[0] == '\0' && headerBuf_[1] == '<') {
    bomEnc = Encoding::Utf16Be;
  }

  headerResolved_ = true;

  if (bomEnc == Encoding::Utf16Le || bomEnc == Encoding::Utf16Be) {
    encoding_ = bomEnc;
    const bool le = (bomEnc == Encoding::Utf16Le);
    std::string asciiDecl = asciiDeclFromUtf16(headerBuf_, consumeStart, le, HEADER_PROBE_LIMIT);
    size_t aStart = 0, aEnd = 0;
    std::string encName;
    if (extractDeclaredEncoding(asciiDecl, aStart, aEnd, encName)) {
      std::string rewritten = asciiDecl.substr(0, aStart) + "UTF-8" + asciiDecl.substr(aEnd);
      outBuf_.append(rewritten);
      const size_t declByteEnd = consumeStart + asciiDecl.size() * 2;
      if (declByteEnd <= sz) {
        return transcodeBytes(reinterpret_cast<const uint8_t*>(headerBuf_.data() + declByteEnd), sz - declByteEnd);
      }
    }
    return transcodeBytes(reinterpret_cast<const uint8_t*>(headerBuf_.data() + consumeStart), sz - consumeStart);
  }

  std::string_view byteView(headerBuf_.data() + consumeStart, sz - consumeStart);
  size_t aStart = 0, aEnd = 0;
  std::string encName;
  if (extractDeclaredEncoding(byteView, aStart, aEnd, encName)) {
    encoding_ = (bomEnc == Encoding::Utf8) ? Encoding::Utf8 : parseEncodingName(encName);
    outBuf_.append(byteView.substr(0, aStart));
    outBuf_.append("UTF-8");
    const size_t afterDecl = aEnd;
    if (afterDecl < byteView.size()) {
      return transcodeBytes(reinterpret_cast<const uint8_t*>(byteView.data() + afterDecl), byteView.size() - afterDecl);
    }
    return flushOut();
  }

  encoding_ = Encoding::Utf8;
  return transcodeBytes(reinterpret_cast<const uint8_t*>(byteView.data()), byteView.size());
}

bool Fb2CharsetTranscoder::transcodeBytes(const uint8_t* data, const size_t len) {
  if (encoding_ == Encoding::Utf16Le || encoding_ == Encoding::Utf16Be) {
    const bool le = (encoding_ == Encoding::Utf16Le);
    size_t i = 0;
    auto pushUnit = [&](uint16_t u) {
      if (highSurrogate_ != 0) {
        if (u >= 0xDC00 && u <= 0xDFFF) {
          const uint32_t cp = 0x10000u + (((static_cast<uint32_t>(highSurrogate_) - 0xD800u) << 10) |
                                          (static_cast<uint32_t>(u) - 0xDC00u));
          highSurrogate_ = 0;
          emitCodepoint(cp);
          return;
        }
        emitCodepoint(0xFFFDu);
        highSurrogate_ = 0;
      }
      if (u >= 0xD800 && u <= 0xDBFF) {
        highSurrogate_ = u;
      } else if (u >= 0xDC00 && u <= 0xDFFF) {
        emitCodepoint(0xFFFDu);
      } else {
        emitCodepoint(u);
      }
    };

    if (pendingLen_ == 1 && len > 0) {
      const uint16_t u = le ? static_cast<uint16_t>(pending_[0] | (data[0] << 8))
                            : static_cast<uint16_t>((pending_[0] << 8) | data[0]);
      pendingLen_ = 0;
      i = 1;
      pushUnit(u);
    }
    while (i + 1 < len) {
      const uint16_t u = le ? static_cast<uint16_t>(data[i] | (data[i + 1] << 8))
                            : static_cast<uint16_t>((data[i] << 8) | data[i + 1]);
      i += 2;
      pushUnit(u);
      if (outBuf_.size() >= OUT_FLUSH_THRESHOLD && !flushOut()) return false;
    }
    if (i < len) {
      pending_[0] = data[i];
      pendingLen_ = 1;
    }
    return flushOut();
  }

  if (encoding_ != Encoding::Utf8) {
    for (size_t i = 0; i < len; i++) {
      emitCodepoint(mapSingleByte(encoding_, data[i]));
      if (outBuf_.size() >= OUT_FLUSH_THRESHOLD && !flushOut()) return false;
    }
    return flushOut();
  }

  // Streaming UTF-8 validation/repair across chunk boundaries.
  auto consumeOne = [&](const uint8_t* ptr, size_t avail, size_t& used) -> bool {
    const uint8_t b0 = ptr[0];
    if (b0 < 0x80) {
      used = 1;
      if (b0 == '\t' || b0 == '\n' || b0 == '\r' || b0 >= 0x20) {
        outBuf_.push_back(static_cast<char>(b0));
      } else {
        outBuf_.push_back(' ');
      }
      return true;
    }

    size_t seqLen = 0;
    uint32_t cp = 0;
    if (b0 >= 0xC2 && b0 <= 0xDF) {
      seqLen = 2;
      cp = b0 & 0x1F;
    } else if (b0 >= 0xE0 && b0 <= 0xEF) {
      seqLen = 3;
      cp = b0 & 0x0F;
    } else if (b0 >= 0xF0 && b0 <= 0xF4) {
      seqLen = 4;
      cp = b0 & 0x07;
    } else {
      used = 1;
      emitCodepoint(0xFFFDu);
      return true;
    }

    if (avail < seqLen) {
      return false;  // Wait for remaining bytes in next feed().
    }

    bool valid = true;
    for (size_t k = 1; k < seqLen; k++) {
      if ((ptr[k] & 0xC0) != 0x80) {
        valid = false;
        break;
      }
      cp = (cp << 6) | (ptr[k] & 0x3F);
    }
    if (valid && ((seqLen == 3 && cp < 0x800) || (seqLen == 4 && (cp < 0x10000 || cp > 0x10FFFF)) ||
                  (cp >= 0xD800 && cp <= 0xDFFF))) {
      valid = false;
    }
    if (!valid) {
      used = 1;
      emitCodepoint(0xFFFDu);
      return true;
    }

    used = seqLen;
    outBuf_.append(reinterpret_cast<const char*>(ptr), seqLen);
    return true;
  };

  size_t pos = 0;
  while (pendingLen_ > 0 && pos < len) {
    pending_[pendingLen_++] = data[pos++];
    size_t used = 0;
    if (consumeOne(pending_, pendingLen_, used)) {
      if (used < pendingLen_) {
        memmove(pending_, pending_ + used, pendingLen_ - used);
      }
      pendingLen_ -= used;
      // Drain any remaining complete bytes already inside pending_.
      while (pendingLen_ > 0) {
        size_t innerUsed = 0;
        if (!consumeOne(pending_, pendingLen_, innerUsed)) break;
        if (innerUsed < pendingLen_) {
          memmove(pending_, pending_ + innerUsed, pendingLen_ - innerUsed);
        }
        pendingLen_ -= innerUsed;
      }
    } else if (pendingLen_ == sizeof(pending_)) {
      emitCodepoint(0xFFFDu);
      memmove(pending_, pending_ + 1, pendingLen_ - 1);
      pendingLen_--;
    }
  }

  while (pos < len) {
    size_t used = 0;
    if (!consumeOne(data + pos, len - pos, used)) {
      while (pos < len) {
        pending_[pendingLen_++] = data[pos++];
      }
      break;
    }
    pos += used;
    if (outBuf_.size() >= OUT_FLUSH_THRESHOLD && !flushOut()) return false;
  }
  return flushOut();
}

bool Fb2CharsetTranscoder::feed(const uint8_t* data, const size_t len) {
  if (failed_) return false;
  if (!data || len == 0) return true;

  if (!headerResolved_) {
    const size_t take = std::min(len, HEADER_PROBE_LIMIT - headerBuf_.size());
    headerBuf_.append(reinterpret_cast<const char*>(data), take);
    if (!resolveHeader(false)) return false;
    if (headerResolved_ && take < len) {
      return transcodeBytes(data + take, len - take);
    }
    return true;
  }

  return transcodeBytes(data, len);
}

bool Fb2CharsetTranscoder::finish() {
  if (failed_) return false;
  if (!headerResolved_) {
    if (!resolveHeader(true)) return false;
  }
  if (highSurrogate_ != 0) {
    emitCodepoint(0xFFFDu);
    highSurrogate_ = 0;
  }
  while (pendingLen_ > 0) {
    emitCodepoint(0xFFFDu);
    pendingLen_--;
  }
  return flushOut();
}
