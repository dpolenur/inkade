#include "Markdown.h"

#include <BufferedFile.h>
#include <Epub/BookMetadataCache.h>
#include <Epub/converters/ImageDecoderFactory.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <Txt.h>
#include <Utf8.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <md4c.h>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace {

constexpr const char* MD_CACHE_MAGIC = "INKADE_MD_CACHE_VERSION: 3";
constexpr size_t FRONTMATTER_SCAN_BYTES = 8192;
constexpr size_t TITLE_SCAN_BYTES = 16384;
constexpr size_t SOFT_H2_SPLIT_BYTES = 24576;
constexpr size_t SOFT_BLANK_SPLIT_BYTES = 49152;
constexpr size_t HARD_CHUNK_SPLIT_BYTES = 65536;
constexpr size_t IO_BUFFER_BYTES = 4096;

struct FrontmatterInfo {
  bool present = false;
  size_t bodyStartOffset = 0;
  std::string title;
  std::string author;
  std::string language;
  std::string cover;
};

struct HeadingRecord {
  uint8_t level = 1;
  uint16_t spineIndex = 0;
  std::string id;
  std::string title;
  bool isFirstBlockInSpine = false;
};

std::string trimAscii(std::string_view sv) {
  size_t start = 0;
  while (start < sv.size() &&
         (sv[start] == ' ' || sv[start] == '\t' || sv[start] == '\r' || sv[start] == '\n')) {
    start++;
  }
  size_t end = sv.size();
  while (end > start &&
         (sv[end - 1] == ' ' || sv[end - 1] == '\t' || sv[end - 1] == '\r' || sv[end - 1] == '\n')) {
    end--;
  }
  return std::string(sv.substr(start, end - start));
}

bool equalsIgnoreCaseAscii(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); i++) {
    if (tolower(static_cast<unsigned char>(a[i])) != tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}

bool startsWithIgnoreCaseAscii(std::string_view s, std::string_view prefix) {
  return s.size() >= prefix.size() && equalsIgnoreCaseAscii(s.substr(0, prefix.size()), prefix);
}

// Repairs invalid UTF-8 sequences with U+FFFD and replaces XML-illegal control bytes
// with spaces while preserving \t, \n, \r. Guarantees expat will never reject input.
void appendSanitizedUtf8XmlText(const char* data, size_t len, std::string& out) {
  const auto* bytes = reinterpret_cast<const unsigned char*>(data);
  size_t i = 0;
  while (i < len) {
    const unsigned char b0 = bytes[i];
    if (b0 < 0x80) {
      if (b0 == '\t' || b0 == '\n' || b0 == '\r' || b0 >= 0x20) {
        out.push_back(static_cast<char>(b0));
      } else if (b0 != '\0') {
        out.push_back(' ');
      }
      i++;
      continue;
    }

    uint32_t cp = 0;
    size_t seqLen = 0;
    if ((b0 & 0xE0) == 0xC0 && b0 >= 0xC2) {
      seqLen = 2;
      cp = b0 & 0x1F;
    } else if ((b0 & 0xF0) == 0xE0) {
      seqLen = 3;
      cp = b0 & 0x0F;
    } else if ((b0 & 0xF8) == 0xF0 && b0 <= 0xF4) {
      seqLen = 4;
      cp = b0 & 0x07;
    }

    bool valid = (seqLen > 0 && i + seqLen <= len);
    if (valid) {
      for (size_t k = 1; k < seqLen; k++) {
        if ((bytes[i + k] & 0xC0) != 0x80) {
          valid = false;
          break;
        }
        cp = (cp << 6) | (bytes[i + k] & 0x3F);
      }
    }
    if (valid) {
      if ((seqLen == 3 && cp < 0x800) || (seqLen == 4 && (cp < 0x10000 || cp > 0x10FFFF)) ||
          (cp >= 0xD800 && cp <= 0xDFFF)) {
        valid = false;
      }
    }

    if (valid) {
      out.append(data + i, seqLen);
      i += seqLen;
    } else {
      out.append("\xEF\xBF\xBD");
      i++;
    }
  }
}

void writeStr(serialization::BufferedFileWriter& out, std::string_view sv) {
  if (!sv.empty()) out.write(sv.data(), sv.size());
}

void writeXmlEscaped(serialization::BufferedFileWriter& out, std::string_view sv) {
  size_t runStart = 0;
  for (size_t i = 0; i < sv.size(); i++) {
    const char c = sv[i];
    std::string_view rep;
    if (c == '&') {
      rep = "&amp;";
    } else if (c == '<') {
      rep = "&lt;";
    } else if (c == '>') {
      rep = "&gt;";
    } else if (c == '"') {
      rep = "&quot;";
    } else {
      continue;
    }
    if (i > runStart) {
      out.write(sv.data() + runStart, i - runStart);
    }
    out.write(rep.data(), rep.size());
    runStart = i + 1;
  }
  if (runStart < sv.size()) {
    out.write(sv.data() + runStart, sv.size() - runStart);
  }
}

void appendXmlEscapedString(std::string& dst, std::string_view sv) {
  for (const char c : sv) {
    if (c == '&') {
      dst.append("&amp;");
    } else if (c == '<') {
      dst.append("&lt;");
    } else if (c == '>') {
      dst.append("&gt;");
    } else if (c == '"') {
      dst.append("&quot;");
    } else {
      dst.push_back(c);
    }
  }
}

std::string unquoteYamlValue(std::string_view raw) {
  std::string val = trimAscii(raw);
  if (val.size() >= 2 && ((val.front() == '"' && val.back() == '"') || (val.front() == '\'' && val.back() == '\''))) {
    val = val.substr(1, val.size() - 2);
  }
  return trimAscii(val);
}

std::string parseYamlAuthors(std::string_view raw) {
  std::string trimmed = trimAscii(raw);
  if (trimmed.size() >= 2 && trimmed.front() == '[' && trimmed.back() == ']') {
    std::string joined;
    std::string_view inner(trimmed.data() + 1, trimmed.size() - 2);
    size_t pos = 0;
    while (pos < inner.size()) {
      const size_t comma = inner.find(',', pos);
      const std::string_view item = (comma == std::string_view::npos) ? inner.substr(pos) : inner.substr(pos, comma - pos);
      const std::string cleaned = unquoteYamlValue(item);
      if (!cleaned.empty()) {
        if (!joined.empty()) joined += ", ";
        joined += cleaned;
      }
      if (comma == std::string_view::npos) break;
      pos = comma + 1;
    }
    return joined;
  }
  return unquoteYamlValue(trimmed);
}

FrontmatterInfo parseFrontmatter(HalFile& file) {
  FrontmatterInfo info;
  if (!file.seek(0)) return info;

  auto buf = makeUniqueNoThrow<char[]>(FRONTMATTER_SCAN_BYTES + 1);
  if (!buf) return info;

  const int bytesRead = file.read(buf.get(), FRONTMATTER_SCAN_BYTES);
  if (bytesRead <= 0) {
    file.seek(0);
    return info;
  }
  const size_t len = static_cast<size_t>(bytesRead);
  buf[len] = '\0';

  size_t start = 0;
  if (len >= 3 && static_cast<uint8_t>(buf[0]) == 0xEF && static_cast<uint8_t>(buf[1]) == 0xBB &&
      static_cast<uint8_t>(buf[2]) == 0xBF) {
    start = 3;
  }
  info.bodyStartOffset = start;

  auto nextLine = [&](size_t& cursor, size_t& lineStart, size_t& lineEnd) -> bool {
    if (cursor >= len) return false;
    lineStart = cursor;
    while (cursor < len && buf[cursor] != '\n') cursor++;
    lineEnd = cursor;
    if (lineEnd > lineStart && buf[lineEnd - 1] == '\r') lineEnd--;
    if (cursor < len && buf[cursor] == '\n') cursor++;
    return true;
  };

  size_t cursor = start;
  size_t lStart = 0;
  size_t lEnd = 0;
  if (!nextLine(cursor, lStart, lEnd)) {
    file.seek(info.bodyStartOffset);
    return info;
  }

  const std::string firstLine = trimAscii(std::string_view(buf.get() + lStart, lEnd - lStart));
  if (firstLine != "---") {
    file.seek(info.bodyStartOffset);
    return info;
  }

  bool foundClose = false;
  size_t closeCursor = start;
  std::string currentListKey;
  std::string authorsAccum;
  std::string rawTitle;
  std::string rawAuthor;
  std::string rawLang;
  std::string rawCover;

  while (nextLine(cursor, lStart, lEnd)) {
    const std::string_view rawLine(buf.get() + lStart, lEnd - lStart);
    const std::string trimmed = trimAscii(rawLine);
    if (trimmed == "---" || trimmed == "...") {
      foundClose = true;
      closeCursor = cursor;
      break;
    }

    if (trimmed.empty() || trimmed[0] == '#') continue;

    if (trimmed.size() >= 2 && trimmed[0] == '-' && (trimmed[1] == ' ' || trimmed[1] == '\t')) {
      if (equalsIgnoreCaseAscii(currentListKey, "author") || equalsIgnoreCaseAscii(currentListKey, "authors")) {
        const std::string item = unquoteYamlValue(std::string_view(trimmed).substr(1));
        if (!item.empty()) {
          if (!authorsAccum.empty()) authorsAccum += ", ";
          authorsAccum += item;
        }
      }
      continue;
    }

    const size_t colon = rawLine.find(':');
    if (colon != std::string_view::npos) {
      // Only handle top-level YAML keys cleanly.
      const bool indented = !rawLine.empty() && (rawLine[0] == ' ' || rawLine[0] == '\t');
      if (indented) continue;

      const std::string key = trimAscii(rawLine.substr(0, colon));
      const std::string_view value = rawLine.substr(colon + 1);
      currentListKey = key;
      const std::string trimmedVal = trimAscii(value);

      if (equalsIgnoreCaseAscii(key, "title") && !trimmedVal.empty()) {
        rawTitle = unquoteYamlValue(trimmedVal);
      } else if ((equalsIgnoreCaseAscii(key, "author") || equalsIgnoreCaseAscii(key, "authors")) &&
                 !trimmedVal.empty()) {
        rawAuthor = parseYamlAuthors(trimmedVal);
      } else if ((equalsIgnoreCaseAscii(key, "lang") || equalsIgnoreCaseAscii(key, "language")) &&
                 !trimmedVal.empty()) {
        rawLang = unquoteYamlValue(trimmedVal);
      } else if ((equalsIgnoreCaseAscii(key, "cover") || equalsIgnoreCaseAscii(key, "cover_image") ||
                  equalsIgnoreCaseAscii(key, "image")) &&
                 !trimmedVal.empty()) {
        rawCover = unquoteYamlValue(trimmedVal);
      }
    }
  }

  if (foundClose) {
    info.present = true;
    info.bodyStartOffset = closeCursor;
    info.title = utf8ComposeNfc(rawTitle);
    info.author = utf8ComposeNfc(rawAuthor.empty() ? authorsAccum : rawAuthor);
    info.language = rawLang;
    info.cover = rawCover;
  }

  file.seek(info.bodyStartOffset);
  return info;
}

bool updateCodeFenceState(std::string_view line, bool& inFence, char& fenceChar, size_t& fenceLen) {
  size_t i = 0;
  size_t indent = 0;
  while (i < line.size() && line[i] == ' ' && indent < 4) {
    i++;
    indent++;
  }
  if (indent >= 4 || i >= line.size()) return false;

  const char ch = line[i];
  if (ch != '`' && ch != '~') return false;

  size_t count = 0;
  while (i + count < line.size() && line[i + count] == ch) {
    count++;
  }
  if (count < 3) return false;

  if (!inFence) {
    if (ch == '`' && line.find('`', i + count) != std::string_view::npos) {
      return false;  // Backtick info strings cannot contain backticks in CommonMark.
    }
    inFence = true;
    fenceChar = ch;
    fenceLen = count;
    return true;
  }

  if (ch == fenceChar && count >= fenceLen) {
    const std::string_view trailing = line.substr(i + count);
    if (trimAscii(trailing).empty()) {
      inFence = false;
      fenceChar = '\0';
      fenceLen = 0;
      return true;
    }
  }
  return false;
}

int parseAtxHeadingLevel(std::string_view line, std::string_view& titleOut) {
  size_t i = 0;
  size_t indent = 0;
  while (i < line.size() && line[i] == ' ' && indent < 4) {
    i++;
    indent++;
  }
  if (indent >= 4 || i >= line.size() || line[i] != '#') return 0;

  int level = 0;
  while (i < line.size() && line[i] == '#' && level < 7) {
    level++;
    i++;
  }
  if (level > 6) return 0;
  if (i < line.size() && line[i] != ' ' && line[i] != '\t' && line[i] != '\r') return 0;

  std::string_view rest = (i < line.size()) ? line.substr(i) : std::string_view{};
  // Trim trailing whitespace and optional closing ATX '#' sequence.
  while (!rest.empty() && (rest.back() == ' ' || rest.back() == '\t' || rest.back() == '\r')) {
    rest.remove_suffix(1);
  }
  if (!rest.empty() && rest.back() == '#') {
    size_t hashes = rest.size();
    while (hashes > 0 && rest[hashes - 1] == '#') hashes--;
    if (hashes == 0 || rest[hashes - 1] == ' ' || rest[hashes - 1] == '\t') {
      rest = rest.substr(0, hashes);
    }
  }
  while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\t')) rest.remove_prefix(1);
  while (!rest.empty() && (rest.back() == ' ' || rest.back() == '\t')) rest.remove_suffix(1);
  titleOut = rest;
  return level;
}

std::string stripSimpleMarkdownInline(std::string_view raw) {
  std::string out;
  out.reserve(raw.size());
  for (size_t i = 0; i < raw.size(); i++) {
    const char c = raw[i];
    if (c == '\\' && i + 1 < raw.size()) {
      out.push_back(raw[++i]);
      continue;
    }
    if (c == '`' || c == '*' || c == '_' || c == '~') {
      continue;
    }
    if (c == '[') {
      continue;
    }
    if (c == ']' && i + 1 < raw.size() && raw[i + 1] == '(') {
      const size_t close = raw.find(')', i + 2);
      if (close != std::string_view::npos) {
        i = close;
        continue;
      }
    }
    if (c == ']') continue;
    out.push_back(c);
  }
  return trimAscii(out);
}

std::string findFirstH1Title(HalFile& file, const size_t startOffset) {
  if (!file.seek(startOffset)) return "";
  auto buf = makeUniqueNoThrow<char[]>(TITLE_SCAN_BYTES + 1);
  if (!buf) return "";
  const int n = file.read(buf.get(), TITLE_SCAN_BYTES);
  if (n <= 0) return "";
  buf[n] = '\0';

  bool inFence = false;
  char fenceChar = '\0';
  size_t fenceLen = 0;

  size_t pos = 0;
  const size_t len = static_cast<size_t>(n);
  while (pos < len) {
    size_t lineEnd = pos;
    while (lineEnd < len && buf[lineEnd] != '\n') lineEnd++;
    std::string_view line(buf.get() + pos, lineEnd - pos);
    pos = (lineEnd < len) ? lineEnd + 1 : len;

    if (updateCodeFenceState(line, inFence, fenceChar, fenceLen) || inFence) {
      continue;
    }

    std::string_view heading;
    if (parseAtxHeadingLevel(line, heading) == 1) {
      std::string sanitized;
      appendSanitizedUtf8XmlText(heading.data(), heading.size(), sanitized);
      const std::string plain = stripSimpleMarkdownInline(sanitized);
      if (!plain.empty()) {
        return utf8ComposeNfc(plain);
      }
    }
  }
  return "";
}

bool isSafeRelativeSdPath(std::string_view candidate, const std::string& baseFolder, std::string& resolvedOut) {
  resolvedOut.clear();
  if (candidate.empty()) return false;

  // Reject schemes, absolute web paths, and fragment-only links.
  if (candidate.front() == '/' || candidate.front() == '\\' || candidate.front() == '#') return false;
  if (startsWithIgnoreCaseAscii(candidate, "http://") || startsWithIgnoreCaseAscii(candidate, "https://") ||
      startsWithIgnoreCaseAscii(candidate, "ftp://") || startsWithIgnoreCaseAscii(candidate, "mailto:") ||
      startsWithIgnoreCaseAscii(candidate, "data:") || startsWithIgnoreCaseAscii(candidate, "javascript:")) {
    return false;
  }

  std::string decoded = FsHelpers::decodeUriEscapes(std::string(candidate));
  for (char& c : decoded) {
    if (c == '\\') c = '/';
  }

  // Strip optional query string or fragment before filesystem lookup.
  const size_t qPos = decoded.find_first_of("?#");
  if (qPos != std::string::npos) {
    decoded.resize(qPos);
  }
  decoded = trimAscii(decoded);
  if (decoded.empty()) return false;

  // Reject any explicit traversal outside the document's directory tree if leading ".." escapes root.
  const std::string joined = (baseFolder == "/" ? "/" : baseFolder + "/") + decoded;
  const std::string norm = FsHelpers::normalisePath(joined);
  if (norm.empty()) return false;

  const std::string sdPath = "/" + norm;
  if (startsWithIgnoreCaseAscii(sdPath, "/.crosspoint") || sdPath.find("/.") != std::string::npos) {
    return false;
  }
  resolvedOut = sdPath;
  return true;
}

std::string renderAttributePlain(const MD_ATTRIBUTE& attr) {
  if (!attr.text || attr.size == 0) return "";
  return std::string(attr.text, attr.size);
}

std::string makeSlug(std::string_view text, int fallbackCounter, std::unordered_map<std::string, int>& usedSlugs) {
  std::string base;
  base.reserve(text.size());
  bool prevDash = false;
  for (const unsigned char uc : text) {
    if (isalnum(uc)) {
      base.push_back(static_cast<char>(tolower(uc)));
      prevDash = false;
    } else if (uc == ' ' || uc == '-' || uc == '_') {
      if (!base.empty() && !prevDash) {
        base.push_back('-');
        prevDash = true;
      }
    }
  }
  while (!base.empty() && base.back() == '-') base.pop_back();
  if (base.empty()) {
    base = "h-" + std::to_string(fallbackCounter);
  }

  auto it = usedSlugs.find(base);
  if (it == usedSlugs.end()) {
    usedSlugs[base] = 1;
    return base;
  }
  const int count = it->second++;
  std::string unique = base + "-" + std::to_string(count);
  usedSlugs[unique] = 1;
  return unique;
}

bool isRawHtmlLineBreak(std::string_view raw) {
  const std::string t = trimAscii(raw);
  return equalsIgnoreCaseAscii(t, "<br>") || equalsIgnoreCaseAscii(t, "<br/>") || equalsIgnoreCaseAscii(t, "<br />");
}

bool isRawHtmlComment(std::string_view raw) {
  const std::string t = trimAscii(raw);
  return t.size() >= 7 && t.compare(0, 4, "<!--") == 0 && t.compare(t.size() - 3, 3, "-->") == 0;
}

struct MdListFrame {
  bool ordered = false;
  bool ulOpened = false;
};

struct MdCompileCtx {
  serialization::BufferedFileWriter* out = nullptr;
  std::string baseFolder;
  uint16_t spineIndex = 0;
  std::vector<HeadingRecord>* headings = nullptr;
  std::unordered_map<std::string, int>* usedSlugs = nullptr;
  int headingCounter = 1;
  bool emittedAnyContentBlock = false;

  // Code block state
  bool inCodeBlock = false;
  // HTML block state
  bool inHtmlBlock = false;
  // Heading capture state
  bool inHeading = false;
  uint8_t headingLevel = 0;
  std::string headingId;
  std::string headingTextBuf;
  std::string headingHtmlBuf;
  // Link capture/suppression state
  std::vector<bool> activeLinkStack;
  // Image alt capture state
  int imgDepth = 0;
  std::string pendingImgSrc;
  std::string imgAltBuf;
  // List & task list state
  std::vector<MdListFrame> listStack;
  bool inLi = false;
  std::string pendingTaskPrefix;

  void writeActive(std::string_view sv) {
    if (inHeading) {
      headingHtmlBuf.append(sv);
    } else if (out) {
      writeStr(*out, sv);
    }
  }

  void writeEscapedActive(std::string_view sv) {
    if (inHeading) {
      appendXmlEscapedString(headingHtmlBuf, sv);
    } else if (out) {
      writeXmlEscaped(*out, sv);
    }
  }

  void flushPendingTaskPrefixInline() {
    if (!pendingTaskPrefix.empty()) {
      writeActive(pendingTaskPrefix);
      pendingTaskPrefix.clear();
    }
  }
};

int mdEnterBlock(MD_BLOCKTYPE type, void* detail, void* userdata) {
  auto* ctx = static_cast<MdCompileCtx*>(userdata);
  switch (type) {
    case MD_BLOCK_DOC:
      break;
    case MD_BLOCK_H: {
      ctx->flushPendingTaskPrefixInline();
      const auto* h = static_cast<const MD_BLOCK_H_DETAIL*>(detail);
      ctx->inHeading = true;
      ctx->headingLevel = static_cast<uint8_t>(std::clamp<unsigned>(h ? h->level : 1u, 1u, 6u));
      ctx->headingTextBuf.clear();
      ctx->headingHtmlBuf.clear();
      break;
    }
    case MD_BLOCK_P: {
      ctx->emittedAnyContentBlock = true;
      ctx->writeActive("<p>");
      ctx->flushPendingTaskPrefixInline();
      break;
    }
    case MD_BLOCK_QUOTE: {
      ctx->flushPendingTaskPrefixInline();
      ctx->emittedAnyContentBlock = true;
      ctx->writeActive("<blockquote style=\"margin-left:1.2em;padding-left:0.6em;border-left:2px solid #000\">");
      break;
    }
    case MD_BLOCK_UL: {
      ctx->emittedAnyContentBlock = true;
      if (!ctx->pendingTaskPrefix.empty()) {
        ctx->writeActive("<p>");
        ctx->writeActive(ctx->pendingTaskPrefix);
        ctx->writeActive("</p>");
        ctx->pendingTaskPrefix.clear();
      }
      ctx->listStack.push_back({false, false});
      break;
    }
    case MD_BLOCK_OL: {
      ctx->emittedAnyContentBlock = true;
      if (!ctx->pendingTaskPrefix.empty()) {
        ctx->writeActive("<p>");
        ctx->writeActive(ctx->pendingTaskPrefix);
        ctx->writeActive("</p>");
        ctx->pendingTaskPrefix.clear();
      }
      ctx->listStack.push_back({true, true});
      ctx->writeActive("<ol>");
      break;
    }
    case MD_BLOCK_LI: {
      const auto* li = static_cast<const MD_BLOCK_LI_DETAIL*>(detail);
      const bool isTask = (li != nullptr && li->is_task != 0);
      if (!ctx->listStack.empty()) {
        auto& top = ctx->listStack.back();
        if (!top.ordered && !top.ulOpened) {
          top.ulOpened = true;
          ctx->writeActive(isTask ? "<ul style=\"list-style-type:none\">" : "<ul>");
        }
      }
      ctx->inLi = true;
      ctx->writeActive("<li>");
      if (isTask) {
        const bool checked = (li->task_mark == 'x' || li->task_mark == 'X');
        ctx->pendingTaskPrefix = checked ? "<strong>[x]</strong> " : "<strong>[&#160;]</strong> ";
      } else {
        ctx->pendingTaskPrefix.clear();
      }
      break;
    }
    case MD_BLOCK_CODE: {
      ctx->flushPendingTaskPrefixInline();
      ctx->emittedAnyContentBlock = true;
      ctx->inCodeBlock = true;
      ctx->writeActive("<pre style=\"margin-top:0.4em;margin-bottom:0.4em;padding:0.4em;border:1px solid #888;"
                       "background-color:#eee\">");
      break;
    }
    case MD_BLOCK_HR: {
      ctx->flushPendingTaskPrefixInline();
      ctx->emittedAnyContentBlock = true;
      ctx->writeActive("<hr/>");
      break;
    }
    case MD_BLOCK_HTML: {
      ctx->flushPendingTaskPrefixInline();
      ctx->inHtmlBlock = true;
      break;
    }
    case MD_BLOCK_TABLE: {
      ctx->flushPendingTaskPrefixInline();
      ctx->emittedAnyContentBlock = true;
      ctx->writeActive("<table border=\"1\">");
      break;
    }
    case MD_BLOCK_THEAD:
    case MD_BLOCK_TBODY:
      break;
    case MD_BLOCK_TR:
      ctx->writeActive("<tr>");
      break;
    case MD_BLOCK_TH:
    case MD_BLOCK_TD: {
      const auto* td = static_cast<const MD_BLOCK_TD_DETAIL*>(detail);
      const char* tag = (type == MD_BLOCK_TH) ? "th" : "td";
      ctx->writeActive("<");
      ctx->writeActive(tag);
      if (td != nullptr) {
        if (td->align == MD_ALIGN_LEFT) {
          ctx->writeActive(" style=\"text-align:left\"");
        } else if (td->align == MD_ALIGN_CENTER) {
          ctx->writeActive(" style=\"text-align:center\"");
        } else if (td->align == MD_ALIGN_RIGHT) {
          ctx->writeActive(" style=\"text-align:right\"");
        }
      }
      ctx->writeActive(">");
      break;
    }
  }
  return 0;
}

int mdLeaveBlock(MD_BLOCKTYPE type, void* detail, void* userdata) {
  (void)detail;
  auto* ctx = static_cast<MdCompileCtx*>(userdata);
  switch (type) {
    case MD_BLOCK_DOC:
      break;
    case MD_BLOCK_H: {
      const std::string cleanTitle = utf8ComposeNfc(trimAscii(ctx->headingTextBuf));
      const std::string slug = makeSlug(cleanTitle, ctx->headingCounter++, *ctx->usedSlugs);
      const char tagNum = static_cast<char>('0' + ctx->headingLevel);
      std::string openTag = "<h";
      openTag.push_back(tagNum);
      openTag.append(" id=\"");
      appendXmlEscapedString(openTag, slug);
      openTag.append("\">");
      if (ctx->out) {
        writeStr(*ctx->out, openTag);
        writeStr(*ctx->out, ctx->headingHtmlBuf);
        writeStr(*ctx->out, "</h");
        ctx->out->write(&tagNum, 1);
        writeStr(*ctx->out, ">");
      }
      if (!cleanTitle.empty() && ctx->headingLevel <= 3 && ctx->headings) {
        HeadingRecord rec;
        rec.level = ctx->headingLevel;
        rec.spineIndex = ctx->spineIndex;
        rec.id = slug;
        rec.title = cleanTitle;
        rec.isFirstBlockInSpine = !ctx->emittedAnyContentBlock;
        ctx->headings->push_back(std::move(rec));
      }
      ctx->emittedAnyContentBlock = true;
      ctx->inHeading = false;
      ctx->headingTextBuf.clear();
      ctx->headingHtmlBuf.clear();
      break;
    }
    case MD_BLOCK_P:
      ctx->writeActive("</p>\n");
      break;
    case MD_BLOCK_QUOTE:
      ctx->writeActive("</blockquote>\n");
      break;
    case MD_BLOCK_UL:
      if (!ctx->listStack.empty()) {
        const bool opened = ctx->listStack.back().ulOpened;
        ctx->listStack.pop_back();
        if (opened) {
          ctx->writeActive("</ul>\n");
        }
      }
      break;
    case MD_BLOCK_OL:
      if (!ctx->listStack.empty()) {
        ctx->listStack.pop_back();
      }
      ctx->writeActive("</ol>\n");
      break;
    case MD_BLOCK_LI:
      if (!ctx->pendingTaskPrefix.empty()) {
        ctx->writeActive(ctx->pendingTaskPrefix);
        ctx->pendingTaskPrefix.clear();
      }
      ctx->inLi = false;
      ctx->writeActive("</li>\n");
      break;
    case MD_BLOCK_CODE:
      ctx->inCodeBlock = false;
      ctx->writeActive("</pre>\n");
      break;
    case MD_BLOCK_HR:
      ctx->writeActive("\n");
      break;
    case MD_BLOCK_HTML:
      ctx->inHtmlBlock = false;
      break;
    case MD_BLOCK_TABLE:
      ctx->writeActive("</table>\n");
      break;
    case MD_BLOCK_THEAD:
    case MD_BLOCK_TBODY:
      break;
    case MD_BLOCK_TR:
      ctx->writeActive("</tr>\n");
      break;
    case MD_BLOCK_TH:
      ctx->writeActive("</th>");
      break;
    case MD_BLOCK_TD:
      ctx->writeActive("</td>");
      break;
  }
  return 0;
}

int mdEnterSpan(MD_SPANTYPE type, void* detail, void* userdata) {
  auto* ctx = static_cast<MdCompileCtx*>(userdata);
  if (ctx->imgDepth > 0) {
    if (type == MD_SPAN_IMG) ctx->imgDepth++;
    return 0;
  }

  ctx->flushPendingTaskPrefixInline();

  switch (type) {
    case MD_SPAN_EM:
      ctx->writeActive("<em>");
      break;
    case MD_SPAN_STRONG:
      ctx->writeActive("<strong>");
      break;
    case MD_SPAN_U:
      ctx->writeActive("<u>");
      break;
    case MD_SPAN_DEL:
      ctx->writeActive("<del>");
      break;
    case MD_SPAN_CODE:
      ctx->writeActive("<code>");
      break;
    case MD_SPAN_A: {
      const auto* a = static_cast<const MD_SPAN_A_DETAIL*>(detail);
      const std::string href = a ? renderAttributePlain(a->href) : std::string();
      // Only treat in-document #anchors as navigable reader links so external URLs
      // and relative .md targets are not misclassified as internal EPUB footnotes.
      const bool emitAnchor = (!href.empty() && href[0] == '#');
      ctx->activeLinkStack.push_back(emitAnchor);
      if (emitAnchor) {
        ctx->writeActive("<a href=\"");
        ctx->writeEscapedActive(href);
        ctx->writeActive("\">");
      }
      break;
    }
    case MD_SPAN_IMG: {
      const auto* img = static_cast<const MD_SPAN_IMG_DETAIL*>(detail);
      const std::string rawSrc = img ? renderAttributePlain(img->src) : std::string();
      std::string resolved;
      ctx->pendingImgSrc.clear();
      if (isSafeRelativeSdPath(rawSrc, ctx->baseFolder, resolved) && ImageDecoderFactory::isFormatSupported(resolved)) {
        ctx->pendingImgSrc = Markdown::SD_IMAGE_PREFIX + resolved;
      }
      ctx->imgAltBuf.clear();
      ctx->imgDepth = 1;
      break;
    }
    case MD_SPAN_LATEXMATH:
    case MD_SPAN_LATEXMATH_DISPLAY:
    case MD_SPAN_WIKILINK:
      break;
  }
  return 0;
}

int mdLeaveSpan(MD_SPANTYPE type, void* detail, void* userdata) {
  (void)detail;
  auto* ctx = static_cast<MdCompileCtx*>(userdata);
  if (ctx->imgDepth > 0) {
    if (type == MD_SPAN_IMG) {
      ctx->imgDepth--;
      if (ctx->imgDepth == 0) {
        const std::string altClean = trimAscii(ctx->imgAltBuf);
        if (!ctx->pendingImgSrc.empty()) {
          ctx->writeActive("<img src=\"");
          ctx->writeEscapedActive(ctx->pendingImgSrc);
          ctx->writeActive("\" alt=\"");
          ctx->writeEscapedActive(altClean);
          ctx->writeActive("\"/>");
        } else if (!altClean.empty()) {
          ctx->writeEscapedActive("[Image: ");
          ctx->writeEscapedActive(altClean);
          ctx->writeEscapedActive("]");
        }
        ctx->pendingImgSrc.clear();
        ctx->imgAltBuf.clear();
      }
    }
    return 0;
  }

  switch (type) {
    case MD_SPAN_EM:
      ctx->writeActive("</em>");
      break;
    case MD_SPAN_STRONG:
      ctx->writeActive("</strong>");
      break;
    case MD_SPAN_U:
      ctx->writeActive("</u>");
      break;
    case MD_SPAN_DEL:
      ctx->writeActive("</del>");
      break;
    case MD_SPAN_CODE:
      ctx->writeActive("</code>");
      break;
    case MD_SPAN_A: {
      const bool emitAnchor = !ctx->activeLinkStack.empty() && ctx->activeLinkStack.back();
      if (!ctx->activeLinkStack.empty()) ctx->activeLinkStack.pop_back();
      if (emitAnchor) ctx->writeActive("</a>");
      break;
    }
    case MD_SPAN_IMG:
    case MD_SPAN_LATEXMATH:
    case MD_SPAN_LATEXMATH_DISPLAY:
    case MD_SPAN_WIKILINK:
      break;
  }
  return 0;
}

int mdText(MD_TEXTTYPE type, const MD_CHAR* text, MD_SIZE size, void* userdata) {
  auto* ctx = static_cast<MdCompileCtx*>(userdata);
  if (!text && size > 0) return 0;
  const std::string_view sv(text ? text : "", size);

  if (ctx->imgDepth > 0) {
    if (type == MD_TEXT_SOFTBR || type == MD_TEXT_BR) {
      ctx->imgAltBuf.push_back(' ');
    } else if (type != MD_TEXT_NULLCHAR && type != MD_TEXT_HTML) {
      ctx->imgAltBuf.append(sv);
    }
    return 0;
  }

  ctx->flushPendingTaskPrefixInline();

  if (ctx->inHeading && type != MD_TEXT_NULLCHAR && type != MD_TEXT_HTML) {
    if (type == MD_TEXT_SOFTBR || type == MD_TEXT_BR) {
      ctx->headingTextBuf.push_back(' ');
    } else {
      ctx->headingTextBuf.append(sv);
    }
  }

  switch (type) {
    case MD_TEXT_NULLCHAR:
      ctx->writeActive("\xEF\xBF\xBD");
      break;
    case MD_TEXT_BR:
      ctx->writeActive("<br/>");
      break;
    case MD_TEXT_SOFTBR:
      ctx->writeActive("\n");
      break;
    case MD_TEXT_ENTITY:
      // Escape raw '&' defensively; XML only guarantees 5 named entities plus numeric char refs.
      if (sv == "&amp;" || sv == "&lt;" || sv == "&gt;" || sv == "&quot;" || sv == "&apos;" ||
          (sv.size() >= 4 && sv[0] == '&' && sv[1] == '#' && sv.back() == ';')) {
        ctx->writeActive(sv);
      } else {
        ctx->writeEscapedActive(sv);
      }
      break;
    case MD_TEXT_HTML:
      if (isRawHtmlLineBreak(sv)) {
        ctx->writeActive("<br/>");
      } else if (!isRawHtmlComment(sv) && !ctx->inHtmlBlock) {
        // Inline raw HTML is escaped unless it's <br> or a comment, preventing malformed XML.
        ctx->writeEscapedActive(sv);
      }
      break;
    case MD_TEXT_NORMAL:
    case MD_TEXT_CODE:
    case MD_TEXT_LATEXMATH:
      ctx->writeEscapedActive(sv);
      break;
  }
  return 0;
}

bool compileChunkToHtmlFile(const std::string& htmlPath, const std::string& chunk, const size_t sourceSizeBytes,
                            const uint16_t spineIndex, const std::string& baseFolder,
                            std::vector<HeadingRecord>& headings, std::unordered_map<std::string, int>& usedSlugs) {
  HalFile htmlFile;
  if (!Storage.openFileForWrite("MD", htmlPath, htmlFile)) {
    LOG_ERR("MD", "Failed to open HTML cache file for write: %s", htmlPath.c_str());
    return false;
  }

  bool ok = false;
  {
    serialization::BufferedFileWriter writer(htmlFile, IO_BUFFER_BYTES);
    writeStr(writer, "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n");
    if (spineIndex == 0) {
      writeStr(writer, "<!-- ");
      writeStr(writer, MD_CACHE_MAGIC);
      writeStr(writer, " SIZE: ");
      writeStr(writer, std::to_string(sourceSizeBytes));
      writeStr(writer, " -->\n");
    }
    writeStr(writer, "<html><body>\n");

    MdCompileCtx ctx;
    ctx.out = &writer;
    ctx.baseFolder = baseFolder;
    ctx.spineIndex = spineIndex;
    ctx.headings = &headings;
    ctx.usedSlugs = &usedSlugs;

    MD_PARSER parser{};
    parser.abi_version = 0;
    parser.flags = MD_DIALECT_GITHUB;
    parser.enter_block = mdEnterBlock;
    parser.leave_block = mdLeaveBlock;
    parser.enter_span = mdEnterSpan;
    parser.leave_span = mdLeaveSpan;
    parser.text = mdText;

    const int rc = md_parse(chunk.data(), static_cast<MD_SIZE>(chunk.size()), &parser, &ctx);
    writeStr(writer, "\n</body></html>\n");
    ok = (rc == 0) && writer.flush();
  }
  const bool closed = htmlFile.close();
  if (!ok || !closed) {
    Storage.remove(htmlPath.c_str());
    return false;
  }
  return true;
}

bool resolveItemSdPath(const std::string& filepath, const std::string& cachePath, const std::string& itemHref,
                       std::string& sdPathOut) {
  sdPathOut.clear();
  if (itemHref.empty()) return false;

  const std::string norm = FsHelpers::normalisePath(itemHref);
  constexpr std::string_view kImgPrefix = Markdown::SD_IMAGE_PREFIX;
  if (norm.size() > kImgPrefix.size() && norm.compare(0, kImgPrefix.size(), kImgPrefix) == 0) {
    std::string candidate = "/" + norm.substr(kImgPrefix.size());
    if (candidate.find("..") != std::string::npos || startsWithIgnoreCaseAscii(candidate, "/.crosspoint") ||
        candidate.find("/.") != std::string::npos) {
      return false;
    }
    sdPathOut = std::move(candidate);
    return true;
  }

  // Fallback for spine HTML items or cache-relative paths.
  (void)filepath;
  sdPathOut = cachePath + "/html/" + norm;
  return true;
}

}  // namespace

bool Markdown::loadMetadata(const std::string& filepath, std::string& title, std::string& author) {
  title.clear();
  author.clear();

  HalFile file;
  if (!Storage.openFileForRead("MD", filepath, file)) {
    return false;
  }

  const FrontmatterInfo fm = parseFrontmatter(file);
  author = fm.author;
  if (!fm.title.empty()) {
    title = fm.title;
    file.close();
    return true;
  }

  title = findFirstH1Title(file, fm.bodyStartOffset);
  file.close();
  if (title.empty()) {
    title = utf8ComposeNfc(FsHelpers::getFileNameWithoutExtension(filepath));
  }
  return true;
}

std::string Markdown::findCoverImage(const std::string& filepath) {
  HalFile file;
  if (Storage.openFileForRead("MD", filepath, file)) {
    const FrontmatterInfo fm = parseFrontmatter(file);
    file.close();
    if (!fm.cover.empty()) {
      std::string resolved;
      const std::string baseFolder = FsHelpers::extractFolderPath(filepath);
      if (isSafeRelativeSdPath(fm.cover, baseFolder, resolved) && FsHelpers::hasImageExtension(resolved) &&
          Storage.exists(resolved.c_str())) {
        return resolved;
      }
    }
  }
  return Txt::findCompanionCoverImage(filepath);
}

void Markdown::invalidateCache(const std::string& cachePath) {
  Storage.removeDir((cachePath + "/html").c_str());
  Storage.removeDir((cachePath + "/sections").c_str());
}

bool Markdown::validateCache(const std::string& filepath, const std::string& cachePath) {
  const std::string htmlPath = cachePath + "/html/0.html";
  if (!Storage.exists(htmlPath.c_str())) {
    invalidateCache(cachePath);
    return false;
  }

  HalFile htmlFile;
  if (!Storage.openFileForRead("MD", htmlPath, htmlFile)) {
    invalidateCache(cachePath);
    return false;
  }
  char header[160] = {};
  const int n = htmlFile.read(header, sizeof(header) - 1);
  htmlFile.close();
  if (n <= 0) {
    invalidateCache(cachePath);
    return false;
  }
  header[n] = '\0';

  if (strstr(header, MD_CACHE_MAGIC) == nullptr) {
    invalidateCache(cachePath);
    return false;
  }

  const char* sizeTag = strstr(header, "SIZE: ");
  if (!sizeTag) {
    invalidateCache(cachePath);
    return false;
  }
  const size_t cachedSize = static_cast<size_t>(strtoull(sizeTag + 6, nullptr, 10));

  HalFile src;
  if (!Storage.openFileForRead("MD", filepath, src)) {
    invalidateCache(cachePath);
    return false;
  }
  const size_t actualSize = src.size();
  src.close();

  if (actualSize != cachedSize) {
    invalidateCache(cachePath);
    return false;
  }
  return true;
}

bool Markdown::buildCache(const std::string& filepath, const std::string& cachePath,
                          std::unique_ptr<BookMetadataCache>& bookMetadataCache) {
  LOG_DBG("MD", "Building rich Markdown cache: %s", filepath.c_str());

  if (!Storage.exists(cachePath.c_str())) {
    Storage.mkdir(cachePath.c_str());
  } else {
    invalidateCache(cachePath);
  }
  const std::string htmlDir = cachePath + "/html";
  if (!Storage.mkdir(htmlDir.c_str())) {
    LOG_ERR("MD", "Failed to create html cache dir: %s", htmlDir.c_str());
    return false;
  }

  HalFile src;
  if (!Storage.openFileForRead("MD", filepath, src)) {
    LOG_ERR("MD", "Failed to open Markdown file: %s", filepath.c_str());
    return false;
  }
  const size_t sourceSize = src.size();
  const FrontmatterInfo fm = parseFrontmatter(src);
  const std::string baseFolder = FsHelpers::extractFolderPath(filepath);

  if (!bookMetadataCache->beginWrite() || !bookMetadataCache->beginContentOpfPass()) {
    src.close();
    return false;
  }

  std::vector<HeadingRecord> headings;
  std::unordered_map<std::string, int> usedSlugs;
  std::string chunk;
  chunk.reserve(8192);
  size_t chunkNonWsBytes = 0;
  bool chunkHasHeading = false;
  uint16_t spineCount = 0;

  auto flushChunk = [&]() -> bool {
    const std::string href = std::to_string(spineCount) + ".html";
    const std::string htmlPath = htmlDir + "/" + href;
    if (!compileChunkToHtmlFile(htmlPath, chunk, sourceSize, spineCount, baseFolder, headings, usedSlugs)) {
      return false;
    }
    bookMetadataCache->createSpineEntry(href);
    spineCount++;
    chunk.clear();
    chunkNonWsBytes = 0;
    chunkHasHeading = false;
    return true;
  };

  auto ioBuf = makeUniqueNoThrow<char[]>(IO_BUFFER_BYTES);
  if (!ioBuf) {
    src.close();
    return false;
  }

  std::string rawLine;
  std::string cleanLine;
  bool inFence = false;
  char fenceChar = '\0';
  size_t fenceLen = 0;
  bool ok = true;

  auto processLine = [&](const std::string& line) -> bool {
    cleanLine.clear();
    appendSanitizedUtf8XmlText(line.data(), line.size(), cleanLine);

    const bool fenceToggled = updateCodeFenceState(cleanLine, inFence, fenceChar, fenceLen);
    const bool insideCode = fenceToggled || inFence;

    int headingLevel = 0;
    std::string_view headingTitle;
    if (!insideCode) {
      headingLevel = parseAtxHeadingLevel(cleanLine, headingTitle);
    }

    const bool splitOnH1 = (headingLevel == 1) && (chunkHasHeading || chunkNonWsBytes >= 256);
    const bool splitOnH2 = (headingLevel == 2) && (chunk.size() >= SOFT_H2_SPLIT_BYTES);
    const bool lineBlank = !insideCode && trimAscii(cleanLine).empty();
    const bool splitOnBlank = !insideCode && lineBlank && (chunk.size() >= SOFT_BLANK_SPLIT_BYTES);
    const bool splitHard = (chunk.size() >= HARD_CHUNK_SPLIT_BYTES) && (!insideCode || chunk.size() >= 98304);

    if (!chunk.empty() && (splitOnH1 || splitOnH2 || splitOnBlank || splitHard)) {
      if (!flushChunk()) return false;
    }

    if (headingLevel > 0) chunkHasHeading = true;
    for (const char c : cleanLine) {
      if (c != ' ' && c != '\t' && c != '\r' && c != '\n') chunkNonWsBytes++;
    }
    chunk.append(cleanLine);
    chunk.push_back('\n');
    return true;
  };

  while (ok) {
    const int n = src.read(ioBuf.get(), IO_BUFFER_BYTES);
    if (n < 0) {
      ok = false;
      break;
    }
    if (n == 0) break;

    for (int i = 0; i < n; i++) {
      const char c = ioBuf[i];
      if (c == '\n') {
        if (!processLine(rawLine)) {
          ok = false;
          break;
        }
        rawLine.clear();
      } else {
        rawLine.push_back(c);
      }
    }
  }
  src.close();

  if (ok && !rawLine.empty()) {
    ok = processLine(rawLine);
  }
  if (ok && (!chunk.empty() || spineCount == 0)) {
    ok = flushChunk();
  }
  if (!ok || !bookMetadataCache->endContentOpfPass()) {
    invalidateCache(cachePath);
    return false;
  }

  if (!bookMetadataCache->beginTocPass()) {
    invalidateCache(cachePath);
    return false;
  }

  std::string docTitle = fm.title;
  if (docTitle.empty()) {
    for (const auto& h : headings) {
      if (h.level == 1 && !h.title.empty()) {
        docTitle = h.title;
        break;
      }
    }
  }
  if (docTitle.empty()) {
    docTitle = utf8ComposeNfc(FsHelpers::getFileNameWithoutExtension(filepath));
  }

  uint8_t minLevel = 255;
  for (const auto& h : headings) {
    if (h.level < minLevel) minLevel = h.level;
  }

  if (headings.empty()) {
    bookMetadataCache->createTocEntry(docTitle, "0.html", "", 0);
  } else {
    for (const auto& h : headings) {
      const std::string href = std::to_string(h.spineIndex) + ".html";
      const std::string anchor = h.isFirstBlockInSpine ? "" : h.id;
      const uint8_t tocLevel = static_cast<uint8_t>(std::min<int>(3, h.level - minLevel));
      bookMetadataCache->createTocEntry(h.title, href, anchor, tocLevel);
    }
  }

  if (!bookMetadataCache->endTocPass() || !bookMetadataCache->endWrite()) {
    invalidateCache(cachePath);
    return false;
  }

  BookMetadataCache::BookMetadata bookMetadata;
  bookMetadata.title = docTitle;
  bookMetadata.author = fm.author;
  bookMetadata.language = fm.language.empty() ? "en" : fm.language;

  std::string coverPath;
  if (!fm.cover.empty() && isSafeRelativeSdPath(fm.cover, baseFolder, coverPath) &&
      FsHelpers::hasImageExtension(coverPath) && Storage.exists(coverPath.c_str())) {
    bookMetadata.coverItemHref = std::move(coverPath);
  } else {
    bookMetadata.coverItemHref = Txt::findCompanionCoverImage(filepath);
  }

  if (!bookMetadataCache->buildBookBin(filepath, bookMetadata)) {
    LOG_ERR("MD", "Could not build book.bin for Markdown: %s", filepath.c_str());
    return false;
  }
  bookMetadataCache->cleanupTmpFiles();

  bookMetadataCache = makeUniqueNoThrow<BookMetadataCache>(cachePath);
  if (!bookMetadataCache || !bookMetadataCache->load()) {
    LOG_ERR("MD", "Failed to reload Markdown cache after build");
    return false;
  }
  LOG_DBG("MD", "Built Markdown cache: %u spines, %zu TOC entries", spineCount, headings.size());
  return true;
}

bool Markdown::readItemToStream(const std::string& filepath, const std::string& cachePath, const std::string& itemHref,
                                Print& out, const bool allowEarlyStop) {
  std::string sdPath;
  if (!resolveItemSdPath(filepath, cachePath, itemHref, sdPath)) {
    return false;
  }
  HalFile f;
  if (!Storage.openFileForRead("MD", sdPath, f)) {
    return false;
  }
  auto buf = makeUniqueNoThrow<uint8_t[]>(IO_BUFFER_BYTES);
  if (!buf) {
    f.close();
    return false;
  }
  bool ok = true;
  while (true) {
    const int n = f.read(buf.get(), IO_BUFFER_BYTES);
    if (n < 0) {
      ok = false;
      break;
    }
    if (n == 0) break;
    const size_t written = out.write(buf.get(), static_cast<size_t>(n));
    if (written != static_cast<size_t>(n)) {
      ok = allowEarlyStop;
      break;
    }
  }
  f.close();
  return ok;
}

bool Markdown::getItemSize(const std::string& filepath, const std::string& cachePath, const std::string& itemHref,
                           size_t* size) {
  std::string sdPath;
  if (!resolveItemSdPath(filepath, cachePath, itemHref, sdPath)) {
    return false;
  }
  HalFile f;
  if (!Storage.openFileForRead("MD", sdPath, f)) {
    return false;
  }
  if (size) *size = f.size();
  f.close();
  return true;
}
