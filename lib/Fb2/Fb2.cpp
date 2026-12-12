#include "Fb2.h"

#include <BufferedFile.h>
#include <Epub/BookMetadataCache.h>
#include <FsHelpers.h>
#include <GifToBmpConverter.h>
#include <HalStorage.h>
#include <JpegToBmpConverter.h>
#include <Logging.h>
#include <Memory.h>
#include <PngToBmpConverter.h>
#include <Utf8.h>
#include <ZipFile.h>
#include <expat.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "Fb2Charset.h"

namespace {

constexpr const char* FB2_CACHE_MAGIC = "INKADE_FB2_CACHE_VERSION: 1";
constexpr size_t IO_CHUNK_BYTES = 4096;
constexpr size_t NESTED_SECTION_SPLIT_BYTES = 4096;
constexpr const char* IMG_PH_PREFIX = "__fb2img__";
constexpr const char* REF_PH_PREFIX = "__fb2ref__";
constexpr const char* PH_SUFFIX = "__fb2end__";

bool equalsIgnoreCase(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); i++) {
    if (tolower(static_cast<unsigned char>(a[i])) != tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}

std::string trimWhitespace(std::string_view sv) {
  size_t s = 0;
  while (s < sv.size() && isspace(static_cast<unsigned char>(sv[s]))) s++;
  size_t e = sv.size();
  while (e > s && isspace(static_cast<unsigned char>(sv[e - 1]))) e--;
  return std::string(sv.substr(s, e - s));
}

std::string_view localName(const char* name) {
  if (!name) return {};
  const char* colon = strchr(name, ':');
  return colon ? std::string_view(colon + 1) : std::string_view(name);
}

const char* findAttr(const XML_Char** atts, std::string_view key) {
  if (!atts) return nullptr;
  for (int i = 0; atts[i]; i += 2) {
    if (equalsIgnoreCase(atts[i], key)) return atts[i + 1];
  }
  return nullptr;
}

const char* findAttrLocal(const XML_Char** atts, std::string_view localKey) {
  if (!atts) return nullptr;
  const char* direct = findAttr(atts, localKey);
  if (direct) return direct;
  for (int i = 0; atts[i]; i += 2) {
    if (equalsIgnoreCase(localName(atts[i]), localKey)) return atts[i + 1];
  }
  return nullptr;
}

std::string stripLeadingHash(std::string_view sv) {
  if (!sv.empty() && sv.front() == '#') sv.remove_prefix(1);
  return std::string(sv);
}

void writeStr(serialization::BufferedFileWriter& out, std::string_view sv) {
  if (!sv.empty()) out.write(sv.data(), sv.size());
}

void appendXmlEscaped(std::string& dst, std::string_view sv) {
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

bool findFb2ZipMember(ZipFile& zip, std::string& memberOut) {
  memberOut.clear();
  std::string fb2Match;
  std::string xmlMatch;
  std::string firstFile;

  const bool ok = zip.enumerateFilePaths([&](std::string_view path) {
    if (path.empty() || path.back() == '/') return;
    if (path.rfind("__MACOSX/", 0) == 0) return;
    if (firstFile.empty()) firstFile = std::string(path);
    if (fb2Match.empty() && FsHelpers::checkFileExtension(path, ".fb2")) {
      fb2Match = std::string(path);
    } else if (xmlMatch.empty() && FsHelpers::checkFileExtension(path, ".xml")) {
      xmlMatch = std::string(path);
    }
  });
  if (!ok) return false;

  if (!fb2Match.empty()) {
    memberOut = std::move(fb2Match);
  } else if (!xmlMatch.empty()) {
    memberOut = std::move(xmlMatch);
  } else if (!firstFile.empty()) {
    memberOut = std::move(firstFile);
  }
  return !memberOut.empty();
}

struct ExpatFeedCtx {
  XML_Parser parser = nullptr;
  bool xmlFailed = false;
  bool stoppedEarly = false;
  Fb2CharsetTranscoder* transcoder = nullptr;
};

bool expatUtf8Sink(void* ctx, const char* utf8, size_t len) {
  auto* feed = static_cast<ExpatFeedCtx*>(ctx);
  if (feed->stoppedEarly) return false;
  if (!feed->parser || len == 0) return true;

  const XML_Status status = XML_Parse(feed->parser, utf8, static_cast<int>(len), XML_FALSE);
  if (feed->stoppedEarly) {
    return false;
  }
  if (status == XML_STATUS_ERROR) {
    const XML_Error err = XML_GetErrorCode(feed->parser);
    if (err == XML_ERROR_ABORTED) {
      feed->stoppedEarly = true;
      return false;
    }
    LOG_ERR("FB2", "XML parse error at line %lu: %s", static_cast<unsigned long>(XML_GetCurrentLineNumber(feed->parser)),
            XML_ErrorString(err));
    feed->xmlFailed = true;
    return false;
  }
  return true;
}

class TranscoderPrintAdapter final : public Print {
 public:
  TranscoderPrintAdapter(Fb2CharsetTranscoder& transcoder, ExpatFeedCtx& feed)
      : transcoder_(transcoder), feed_(feed) {}

  size_t write(uint8_t b) override { return write(&b, 1); }

  size_t write(const uint8_t* buffer, size_t size) override {
    if (size == 0) return 0;
    if (!transcoder_.feed(buffer, size)) {
      return 0;
    }
    if (feed_.stoppedEarly || feed_.xmlFailed) {
      return 0;
    }
    return size;
  }

 private:
  Fb2CharsetTranscoder& transcoder_;
  ExpatFeedCtx& feed_;
};

bool streamFb2ThroughExpat(const std::string& filepath, XML_Parser parser, ExpatFeedCtx& feed,
                           const bool allowEarlyStop, size_t* fileSizeOut = nullptr) {
  Fb2CharsetTranscoder transcoder(expatUtf8Sink, &feed);
  feed.parser = parser;
  feed.transcoder = &transcoder;

  if (FsHelpers::hasFb2ZipExtension(filepath)) {
    HalFile rawFile;
    if (fileSizeOut) {
      if (Storage.openFileForRead("FB2", filepath, rawFile)) {
        *fileSizeOut = rawFile.size();
        rawFile.close();
      }
    }
    ZipFile zip(filepath);
    if (!zip.open()) {
      LOG_ERR("FB2", "Failed to open FB2.ZIP: %s", filepath.c_str());
      return false;
    }
    std::string member;
    if (!findFb2ZipMember(zip, member)) {
      zip.close();
      LOG_ERR("FB2", "No .fb2 entry inside archive: %s", filepath.c_str());
      return false;
    }
    TranscoderPrintAdapter adapter(transcoder, feed);
    const bool streamed = zip.readFileToStream(member.c_str(), adapter, IO_CHUNK_BYTES, allowEarlyStop);
    zip.close();
    if (feed.stoppedEarly) return true;
    if (!streamed || feed.xmlFailed) return false;
  } else {
    HalFile file;
    if (!Storage.openFileForRead("FB2", filepath, file)) {
      LOG_ERR("FB2", "Failed to open FB2: %s", filepath.c_str());
      return false;
    }
    if (fileSizeOut) *fileSizeOut = file.size();

    auto ioBuf = makeUniqueNoThrow<uint8_t[]>(IO_CHUNK_BYTES);
    if (!ioBuf) {
      file.close();
      return false;
    }

    while (true) {
      const int n = file.read(ioBuf.get(), IO_CHUNK_BYTES);
      if (n < 0) {
        file.close();
        return false;
      }
      if (n == 0) break;

      const bool ok = transcoder.feed(ioBuf.get(), static_cast<size_t>(n));
      if (feed.stoppedEarly) {
        file.close();
        return allowEarlyStop;
      }
      if (!ok || feed.xmlFailed) {
        file.close();
        return false;
      }
    }
    file.close();
  }

  if (!transcoder.finish()) {
    return feed.stoppedEarly && allowEarlyStop;
  }
  if (!feed.stoppedEarly && !feed.xmlFailed) {
    const XML_Status endStatus = XML_Parse(parser, "", 0, XML_TRUE);
    if (endStatus == XML_STATUS_ERROR && !feed.stoppedEarly) {
      const XML_Error err = XML_GetErrorCode(parser);
      if (err != XML_ERROR_ABORTED) {
        LOG_ERR("FB2", "Final XML parse error: %s", XML_ErrorString(err));
        return false;
      }
    }
  }
  return !feed.xmlFailed;
}

// Decodes Base64 incrementally to an open BufferedFileWriter while capturing header magic bytes.
class Base64BinaryDecoder {
 public:
  bool begin(const std::string& tmpPath) {
    reset();
    if (!Storage.openFileForWrite("FB2", tmpPath, file_)) {
      return false;
    }
    writer_ = makeUniqueNoThrow<serialization::BufferedFileWriter>(file_, IO_CHUNK_BYTES);
    tmpPath_ = tmpPath;
    active_ = true;
    return true;
  }

  void feed(const char* data, size_t len) {
    if (!active_) return;
    for (size_t i = 0; i < len; i++) {
      const unsigned char c = static_cast<unsigned char>(data[i]);
      if (isspace(c)) continue;
      if (c == '=') {
        quartet_[qCount_++] = -1;
      } else {
        const int v = decodeChar(c);
        if (v < 0) continue;
        quartet_[qCount_++] = v;
      }
      if (qCount_ == 4) {
        flushQuartet();
      }
    }
  }

  bool finish(std::string& detectedExtOut, size_t& decodedBytesOut) {
    detectedExtOut.clear();
    decodedBytesOut = decodedBytes_;
    if (!active_) return false;
    active_ = false;

    if (qCount_ > 0) {
      while (qCount_ < 4) quartet_[qCount_++] = -1;
      flushQuartet();
    }
    const bool flushed = writer_ ? writer_->flush() : true;
    writer_.reset();
    const bool closed = !file_.isOpen() || file_.close();
    if (!flushed || !closed || decodedBytes_ == 0) {
      Storage.remove(tmpPath_.c_str());
      return false;
    }
    decodedBytesOut = decodedBytes_;
    detectedExtOut = detectExtension(magic_, magicLen_);
    return true;
  }

  void abort() {
    if (!active_) return;
    active_ = false;
    writer_.reset();
    if (file_.isOpen()) file_.close();
    if (!tmpPath_.empty()) {
      Storage.remove(tmpPath_.c_str());
    }
    tmpPath_.clear();
  }

  static std::string detectExtensionFromContentType(std::string_view ct) {
    if (equalsIgnoreCase(ct, "image/jpeg") || equalsIgnoreCase(ct, "image/jpg")) return ".jpg";
    if (equalsIgnoreCase(ct, "image/png")) return ".png";
    if (equalsIgnoreCase(ct, "image/gif")) return ".gif";
    if (equalsIgnoreCase(ct, "image/bmp")) return ".bmp";
    return "";
  }

 private:
  static int decodeChar(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
  }

  static std::string detectExtension(const uint8_t* m, size_t len) {
    if (len >= 3 && m[0] == 0xFF && m[1] == 0xD8 && m[2] == 0xFF) return ".jpg";
    if (len >= 4 && m[0] == 0x89 && m[1] == 0x50 && m[2] == 0x4E && m[3] == 0x47) return ".png";
    if (len >= 4 && m[0] == 0x47 && m[1] == 0x49 && m[2] == 0x46 && m[3] == 0x38) return ".gif";
    if (len >= 2 && m[0] == 0x42 && m[1] == 0x4D) return ".bmp";
    return "";
  }

  void emitByte(uint8_t b) {
    if (magicLen_ < sizeof(magic_)) {
      magic_[magicLen_++] = b;
    }
    decodedBytes_++;
    if (writer_) {
      writer_->write(&b, 1);
    } else {
      file_.write(&b, 1);
    }
  }

  void flushQuartet() {
    const int v0 = quartet_[0];
    const int v1 = quartet_[1];
    const int v2 = quartet_[2];
    const int v3 = quartet_[3];
    qCount_ = 0;
    if (v0 < 0 || v1 < 0) return;
    emitByte(static_cast<uint8_t>((v0 << 2) | (v1 >> 4)));
    if (v2 >= 0) {
      emitByte(static_cast<uint8_t>(((v1 & 0x0F) << 4) | (v2 >> 2)));
      if (v3 >= 0) {
        emitByte(static_cast<uint8_t>(((v2 & 0x03) << 6) | v3));
      }
    }
  }

  void reset() {
    active_ = false;
    qCount_ = 0;
    magicLen_ = 0;
    decodedBytes_ = 0;
    writer_.reset();
    if (file_.isOpen()) file_.close();
    tmpPath_.clear();
  }

  HalFile file_;
  std::unique_ptr<serialization::BufferedFileWriter> writer_;
  std::string tmpPath_;
  bool active_ = false;
  int quartet_[4] = {};
  int qCount_ = 0;
  uint8_t magic_[8] = {};
  size_t magicLen_ = 0;
  size_t decodedBytes_ = 0;
};

// ---------------- Metadata / Cover Fast Probe ----------------

struct Fb2MetaProbe {
  ExpatFeedCtx feed;
  int depth = 0;
  int titleInfoDepth = -1;
  int authorDepth = -1;
  int coverpageDepth = -1;
  std::string currentTag;

  std::string bookTitle;
  std::string authorsJoined;
  std::string firstName;
  std::string middleName;
  std::string lastName;
  std::string nickname;
  std::string series;
  std::optional<float> seriesIndex;
  std::string coverId;

  // Optional cover extraction mode
  bool wantCoverBinary = false;
  std::string coverTmpPath;
  std::string coverExt;
  Base64BinaryDecoder binaryDecoder;
  int activeCoverBinaryDepth = -1;
  std::string activeCoverContentType;
  bool coverExtracted = false;

  static void XMLCALL startElement(void* userData, const XML_Char* name, const XML_Char** atts) {
    auto* self = static_cast<Fb2MetaProbe*>(userData);
    const std::string_view tag = localName(name);
    const int d = self->depth++;

    if (self->titleInfoDepth < 0 && equalsIgnoreCase(tag, "title-info")) {
      self->titleInfoDepth = d;
      return;
    }

    if (self->titleInfoDepth >= 0) {
      if (equalsIgnoreCase(tag, "author")) {
        self->authorDepth = d;
        self->firstName.clear();
        self->middleName.clear();
        self->lastName.clear();
        self->nickname.clear();
      } else if (equalsIgnoreCase(tag, "coverpage")) {
        self->coverpageDepth = d;
      } else if (self->coverpageDepth >= 0 && equalsIgnoreCase(tag, "image") && self->coverId.empty()) {
        if (const char* href = findAttrLocal(atts, "href")) {
          self->coverId = stripLeadingHash(href);
        }
      } else if (equalsIgnoreCase(tag, "sequence") && self->series.empty()) {
        if (const char* seqName = findAttr(atts, "name")) {
          self->series = utf8ComposeNfc(trimWhitespace(seqName));
          if (const char* num = findAttr(atts, "number")) {
            char* end = nullptr;
            const float val = strtof(num, &end);
            if (end != num) {
              self->seriesIndex = val;
            }
          }
        }
      } else if (equalsIgnoreCase(tag, "book-title") ||
                 (self->authorDepth >= 0 && (equalsIgnoreCase(tag, "first-name") ||
                                             equalsIgnoreCase(tag, "middle-name") ||
                                             equalsIgnoreCase(tag, "last-name") ||
                                             equalsIgnoreCase(tag, "nickname")))) {
        self->currentTag = std::string(tag);
      }
      return;
    }

    if (self->wantCoverBinary && !self->coverId.empty() && equalsIgnoreCase(tag, "binary")) {
      const char* idAttr = findAttrLocal(atts, "id");
      if (idAttr && self->coverId == idAttr) {
        self->activeCoverBinaryDepth = d;
        const char* ct = findAttr(atts, "content-type");
        self->activeCoverContentType = ct ? ct : "";
        self->binaryDecoder.begin(self->coverTmpPath);
      }
    }
  }

  static void XMLCALL endElement(void* userData, const XML_Char* name) {
    auto* self = static_cast<Fb2MetaProbe*>(userData);
    self->depth--;
    const std::string_view tag = localName(name);

    if (self->activeCoverBinaryDepth == self->depth) {
      self->activeCoverBinaryDepth = -1;
      std::string ext;
      size_t sz = 0;
      if (self->binaryDecoder.finish(ext, sz)) {
        if (ext.empty()) ext = Base64BinaryDecoder::detectExtensionFromContentType(self->activeCoverContentType);
        self->coverExt = ext;
        self->coverExtracted = !ext.empty();
      }
      self->feed.stoppedEarly = true;
      XML_StopParser(self->feed.parser, XML_FALSE);
      return;
    }

    if (self->titleInfoDepth >= 0) {
      if (equalsIgnoreCase(tag, "author") && self->authorDepth == self->depth) {
        self->authorDepth = -1;
        std::string full;
        auto addPart = [&](const std::string& p) {
          const std::string t = trimWhitespace(p);
          if (!t.empty()) {
            if (!full.empty()) full.push_back(' ');
            full.append(t);
          }
        };
        addPart(self->firstName);
        addPart(self->middleName);
        addPart(self->lastName);
        if (full.empty()) addPart(self->nickname);
        if (!full.empty()) {
          if (!self->authorsJoined.empty()) self->authorsJoined.append(", ");
          self->authorsJoined.append(full);
        }
      } else if (equalsIgnoreCase(tag, "coverpage") && self->coverpageDepth == self->depth) {
        self->coverpageDepth = -1;
      } else if (equalsIgnoreCase(tag, "title-info") && self->titleInfoDepth == self->depth) {
        self->titleInfoDepth = -1;
        if (!self->wantCoverBinary || self->coverId.empty()) {
          self->feed.stoppedEarly = true;
          XML_StopParser(self->feed.parser, XML_FALSE);
        }
      }
      self->currentTag.clear();
    }
  }

  static void XMLCALL charData(void* userData, const XML_Char* s, int len) {
    auto* self = static_cast<Fb2MetaProbe*>(userData);
    if (len <= 0) return;

    if (self->activeCoverBinaryDepth >= 0) {
      self->binaryDecoder.feed(s, static_cast<size_t>(len));
      return;
    }
    if (self->titleInfoDepth < 0 || self->currentTag.empty()) return;

    const std::string_view sv(s, static_cast<size_t>(len));
    if (equalsIgnoreCase(self->currentTag, "book-title")) {
      self->bookTitle.append(sv);
    } else if (equalsIgnoreCase(self->currentTag, "first-name")) {
      self->firstName.append(sv);
    } else if (equalsIgnoreCase(self->currentTag, "middle-name")) {
      self->middleName.append(sv);
    } else if (equalsIgnoreCase(self->currentTag, "last-name")) {
      self->lastName.append(sv);
    } else if (equalsIgnoreCase(self->currentTag, "nickname")) {
      self->nickname.append(sv);
    }
  }
};

// ---------------- Full Streaming Builder ----------------

struct Fb2TocRecord {
  std::string title;
  std::string href;
  std::string anchor;
  uint8_t level = 0;
};

struct Fb2Builder {
  enum class Zone : uint8_t { None, TitleInfo, PrimaryBody, NotesBody, Binary };

  ExpatFeedCtx feed;
  std::string filepath;
  std::string cachePath;
  std::string htmlDir;
  std::string imagesDir;
  size_t sourceSize = 0;
  BookMetadataCache* bmc = nullptr;

  int depth = 0;
  Zone zone = Zone::None;
  int zoneDepth = -1;
  bool seenPrimaryBody = false;

  // Title-info fields
  int authorDepth = -1;
  int coverpageDepth = -1;
  int annotationDepth = -1;
  std::string metaTag;
  std::string bookTitle;
  std::string authorsJoined;
  std::string firstName;
  std::string middleName;
  std::string lastName;
  std::string nickname;
  std::string language;
  std::string coverBinId;

  // Open HTML writer (either current primary spine or notes temp file)
  HalFile htmlFile;
  std::unique_ptr<serialization::BufferedFileWriter> htmlWriter;
  uint16_t spineCount = 0;
  int currentSpineIdx = -1;
  bool currentSpineHasContent = false;
  std::vector<bool> spineNeedsResolve;

  // Notes HTML state
  bool notesCreated = false;
  bool notesNeedsResolve = false;
  std::string notesTmpPath;

  // Structural FB2 state
  int sectionDepth = 0;
  int titleCaptureDepth = -1;
  std::string titleCaptureText;
  std::string titleCaptureHtml;
  bool titleIsSubtitle = false;
  bool titleAnchorNeeded = false;
  std::string pendingSectionAnchor;
  int anchorCounter = 1;

  int poemDepth = 0;
  int stanzaDepth = 0;
  bool firstVerseInStanza = false;
  bool inVerseLine = false;
  bool inParagraph = false;
  int inlineLinkDepth = -1;
  std::string activeLinkHref;

  // Book cross-reference & binary tracking
  std::vector<Fb2TocRecord> tocRecords;
  std::unordered_map<std::string, uint16_t> idToSpine;
  std::unordered_set<std::string> noteIds;
  std::unordered_map<std::string, std::string> binIdToRelPath;
  std::vector<std::string> spineHrefs;

  // Streaming binary extraction
  Base64BinaryDecoder binaryDecoder;
  std::string activeBinId;
  std::string activeBinContentType;
  std::string activeBinSafeKey;
  int binCounter = 0;

  bool ioError = false;

  void writeRaw(std::string_view sv) {
    if (titleCaptureDepth >= 0) {
      titleCaptureHtml.append(sv);
    } else if (htmlWriter) {
      writeStr(*htmlWriter, sv);
    }
  }

  void writeEscaped(std::string_view sv) {
    if (titleCaptureDepth >= 0) {
      appendXmlEscaped(titleCaptureHtml, sv);
    } else if (htmlWriter) {
      writeXmlEscaped(*htmlWriter, sv);
    }
  }

  bool openNewPrimarySpine() {
    if (!closeCurrentHtml()) return false;
    const uint16_t idx = spineCount++;
    const std::string href = std::to_string(idx) + ".html";
    const std::string path = htmlDir + "/" + href;
    if (!Storage.openFileForWrite("FB2", path, htmlFile)) {
      ioError = true;
      return false;
    }
    htmlWriter = makeUniqueNoThrow<serialization::BufferedFileWriter>(htmlFile, IO_CHUNK_BYTES);
    currentSpineIdx = idx;
    currentSpineHasContent = false;
    spineHrefs.push_back(href);
    spineNeedsResolve.push_back(false);
    bmc->createSpineEntry(href);

    writeStr(*htmlWriter, "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n");
    if (idx == 0) {
      writeStr(*htmlWriter, "<!-- ");
      writeStr(*htmlWriter, FB2_CACHE_MAGIC);
      writeStr(*htmlWriter, " SIZE: ");
      writeStr(*htmlWriter, std::to_string(sourceSize));
      writeStr(*htmlWriter, " -->\n");
    }
    writeStr(*htmlWriter, "<html><body>\n");
    return true;
  }

  bool openNotesHtml() {
    if (notesCreated) {
      if (!closeCurrentHtml()) return false;
      // Multiple secondary bodies (e.g. notes + comments) shouldn't normally close cleanly,
      // append mode isn't needed if we open once, but reopen cleanly at end if multiple.
      notesTmpPath = htmlDir + "/.notes_tmp.html";
      if (!Storage.openFileForWrite("FB2", notesTmpPath, htmlFile)) {
        ioError = true;
        return false;
      }
      htmlWriter = makeUniqueNoThrow<serialization::BufferedFileWriter>(htmlFile, IO_CHUNK_BYTES);
      writeStr(*htmlWriter, "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<html><body>\n");
      return true;
    }
    if (!closeCurrentHtml()) return false;
    notesTmpPath = htmlDir + "/.notes_tmp.html";
    if (!Storage.openFileForWrite("FB2", notesTmpPath, htmlFile)) {
      ioError = true;
      return false;
    }
    htmlWriter = makeUniqueNoThrow<serialization::BufferedFileWriter>(htmlFile, IO_CHUNK_BYTES);
    notesCreated = true;
    writeStr(*htmlWriter, "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<html><body>\n");
    return true;
  }

  bool closeCurrentHtml() {
    if (!htmlWriter && !htmlFile.isOpen()) return true;
    if (htmlWriter) {
      writeStr(*htmlWriter, "\n</body></html>\n");
      const bool flushed = htmlWriter->flush();
      htmlWriter.reset();
      if (!flushed) ioError = true;
    }
    if (htmlFile.isOpen() && !htmlFile.close()) {
      ioError = true;
    }
    return !ioError;
  }

  void ensurePrimarySpineOpen() {
    if (zone == Zone::PrimaryBody && currentSpineIdx < 0) {
      openNewPrimarySpine();
    }
  }

  void markCurrentNeedsResolve() {
    if (zone == Zone::NotesBody) {
      notesNeedsResolve = true;
    } else if (currentSpineIdx >= 0 && static_cast<size_t>(currentSpineIdx) < spineNeedsResolve.size()) {
      spineNeedsResolve[static_cast<size_t>(currentSpineIdx)] = true;
    }
  }

  void registerAnchor(const std::string& id) {
    if (id.empty()) return;
    if (zone == Zone::NotesBody) {
      noteIds.insert(id);
    } else if (currentSpineIdx >= 0) {
      idToSpine.emplace(id, static_cast<uint16_t>(currentSpineIdx));
    }
  }

  static void XMLCALL startElement(void* userData, const XML_Char* name, const XML_Char** atts) {
    auto* self = static_cast<Fb2Builder*>(userData);
    if (self->ioError) return;

    const std::string_view tag = localName(name);
    const int d = self->depth++;

    // Detect top-level FB2 zones.
    if (self->zone == Zone::None) {
      if (equalsIgnoreCase(tag, "title-info")) {
        self->zone = Zone::TitleInfo;
        self->zoneDepth = d;
        return;
      }
      if (equalsIgnoreCase(tag, "body")) {
        const char* bodyName = findAttr(atts, "name");
        const bool isPrimary = (!self->seenPrimaryBody && (!bodyName || bodyName[0] == '\0'));
        if (isPrimary) {
          self->seenPrimaryBody = true;
          self->zone = Zone::PrimaryBody;
          self->zoneDepth = d;
          self->sectionDepth = 0;
          if (self->currentSpineIdx < 0 && !self->openNewPrimarySpine()) return;
        } else {
          self->zone = Zone::NotesBody;
          self->zoneDepth = d;
          self->sectionDepth = 0;
          if (!self->notesCreated && !self->openNotesHtml()) return;
        }
        return;
      }
      if (equalsIgnoreCase(tag, "binary")) {
        const char* idAttr = findAttrLocal(atts, "id");
        if (idAttr && idAttr[0] != '\0') {
          self->zone = Zone::Binary;
          self->zoneDepth = d;
          self->activeBinId = idAttr;
          const char* ct = findAttr(atts, "content-type");
          self->activeBinContentType = ct ? ct : "";
          self->activeBinSafeKey = "bin_" + std::to_string(self->binCounter++);
          const std::string tmpPath = self->imagesDir + "/" + self->activeBinSafeKey + ".tmp";
          if (!self->binaryDecoder.begin(tmpPath)) {
            self->ioError = true;
          }
        }
        return;
      }
      return;
    }

    if (self->zone == Zone::Binary) {
      return;  // No child elements expected inside <binary>.
    }

    if (self->zone == Zone::TitleInfo) {
      if (equalsIgnoreCase(tag, "author")) {
        self->authorDepth = d;
        self->firstName.clear();
        self->middleName.clear();
        self->lastName.clear();
        self->nickname.clear();
        return;
      }
      if (equalsIgnoreCase(tag, "coverpage")) {
        self->coverpageDepth = d;
        return;
      }
      if (self->coverpageDepth >= 0 && equalsIgnoreCase(tag, "image") && self->coverBinId.empty()) {
        if (const char* href = findAttrLocal(atts, "href")) {
          self->coverBinId = stripLeadingHash(href);
        }
        return;
      }
      if (equalsIgnoreCase(tag, "annotation") && self->annotationDepth < 0) {
        self->annotationDepth = d;
        self->openNewPrimarySpine();
        self->writeRaw("<blockquote style=\"margin-left:0.8em;margin-bottom:0.8em;font-style:italic\">");
        return;
      }
      if (self->annotationDepth >= 0) {
        // Format annotation paragraphs and inline tags right into spine 0.
        self->emitBodyStartTag(tag, atts, d);
        return;
      }
      if (equalsIgnoreCase(tag, "book-title") || equalsIgnoreCase(tag, "lang") ||
          (self->authorDepth >= 0 &&
           (equalsIgnoreCase(tag, "first-name") || equalsIgnoreCase(tag, "middle-name") ||
            equalsIgnoreCase(tag, "last-name") || equalsIgnoreCase(tag, "nickname")))) {
        self->metaTag = std::string(tag);
      }
      return;
    }

    // Zone::PrimaryBody or Zone::NotesBody
    if (equalsIgnoreCase(tag, "section")) {
      self->sectionDepth++;
      const char* idAttr = findAttrLocal(atts, "id");
      if (self->zone == Zone::PrimaryBody) {
        const size_t curBytes = self->htmlWriter ? self->htmlWriter->position() : 0;
        if (self->sectionDepth == 1) {
          if (self->currentSpineHasContent) {
            if (!self->openNewPrimarySpine()) return;
          }
        } else if (self->sectionDepth == 2 && curBytes >= NESTED_SECTION_SPLIT_BYTES && self->currentSpineHasContent) {
          if (!self->openNewPrimarySpine()) return;
        }
        self->pendingSectionAnchor = (idAttr && idAttr[0] != '\0')
                                         ? std::string(idAttr)
                                         : ("sec_" + std::to_string(self->anchorCounter++));
        self->registerAnchor(self->pendingSectionAnchor);
      } else {
        // Notes section target.
        if (idAttr && idAttr[0] != '\0') {
          self->registerAnchor(idAttr);
          self->writeRaw("<div id=\"");
          self->writeEscaped(idAttr);
          self->writeRaw("\">");
        } else {
          self->writeRaw("<div>");
        }
      }
      return;
    }

    self->emitBodyStartTag(tag, atts, d);
  }

  void emitBodyStartTag(std::string_view tag, const XML_Char** atts, int d) {
    if (equalsIgnoreCase(tag, "title") && titleCaptureDepth < 0) {
      titleCaptureDepth = d;
      titleCaptureText.clear();
      titleCaptureHtml.clear();
      titleIsSubtitle = false;
      titleAnchorNeeded = (zone == Zone::PrimaryBody);
      return;
    }
    if (equalsIgnoreCase(tag, "subtitle")) {
      writeRaw("<p style=\"text-align:center;margin-top:0.5em;margin-bottom:0.5em\"><strong>");
      currentSpineHasContent = true;
      return;
    }
    if (equalsIgnoreCase(tag, "p")) {
      if (titleCaptureDepth >= 0) {
        if (!titleCaptureHtml.empty()) titleCaptureHtml.append("<br/>");
        if (!titleCaptureText.empty()) titleCaptureText.push_back(' ');
        return;
      }
      inParagraph = true;
      currentSpineHasContent = true;
      if (const char* idAttr = findAttrLocal(atts, "id")) {
        registerAnchor(idAttr);
        writeRaw("<p id=\"");
        writeEscaped(idAttr);
        writeRaw("\">");
      } else if (zone == Zone::PrimaryBody && !pendingSectionAnchor.empty()) {
        writeRaw("<p id=\"");
        writeEscaped(pendingSectionAnchor);
        writeRaw("\">");
        pendingSectionAnchor.clear();
      } else {
        writeRaw("<p>");
      }
      return;
    }
    if (equalsIgnoreCase(tag, "empty-line")) {
      if (titleCaptureDepth >= 0) {
        titleCaptureHtml.append("<br/>");
      } else {
        currentSpineHasContent = true;
        writeRaw("<p>&#160;</p>\n");
      }
      return;
    }
    if (equalsIgnoreCase(tag, "emphasis")) {
      writeRaw("<em>");
      return;
    }
    if (equalsIgnoreCase(tag, "strong")) {
      writeRaw("<strong>");
      return;
    }
    if (equalsIgnoreCase(tag, "strikethrough")) {
      writeRaw("<del>");
      return;
    }
    if (equalsIgnoreCase(tag, "sup")) {
      writeRaw("<sup>");
      return;
    }
    if (equalsIgnoreCase(tag, "sub")) {
      writeRaw("<sub>");
      return;
    }
    if (equalsIgnoreCase(tag, "code")) {
      writeRaw("<code>");
      return;
    }
    if (equalsIgnoreCase(tag, "epigraph")) {
      currentSpineHasContent = true;
      writeRaw("<blockquote style=\"margin-left:1.5em;font-style:italic\">");
      return;
    }
    if (equalsIgnoreCase(tag, "cite")) {
      currentSpineHasContent = true;
      writeRaw("<blockquote style=\"margin-left:1.2em;padding-left:0.6em;border-left:2px solid #000\">");
      return;
    }
    if (equalsIgnoreCase(tag, "text-author")) {
      currentSpineHasContent = true;
      writeRaw("<p style=\"text-align:right\"><em>");
      return;
    }
    if (equalsIgnoreCase(tag, "poem")) {
      poemDepth++;
      currentSpineHasContent = true;
      writeRaw("<blockquote style=\"margin-left:1.2em\">");
      return;
    }
    if (equalsIgnoreCase(tag, "stanza")) {
      stanzaDepth++;
      firstVerseInStanza = true;
      currentSpineHasContent = true;
      writeRaw("<p style=\"margin-top:0.4em;margin-bottom:0.4em\">");
      return;
    }
    if (equalsIgnoreCase(tag, "v")) {
      if (!firstVerseInStanza) {
        writeRaw("<br/>");
      }
      firstVerseInStanza = false;
      inVerseLine = true;
      currentSpineHasContent = true;
      return;
    }
    if (equalsIgnoreCase(tag, "table")) {
      currentSpineHasContent = true;
      writeRaw("<table border=\"1\">");
      return;
    }
    if (equalsIgnoreCase(tag, "tr")) {
      writeRaw("<tr>");
      return;
    }
    if (equalsIgnoreCase(tag, "th") || equalsIgnoreCase(tag, "td")) {
      const char* tagName = equalsIgnoreCase(tag, "th") ? "th" : "td";
      writeRaw("<");
      writeRaw(tagName);
      if (const char* align = findAttr(atts, "align")) {
        if (equalsIgnoreCase(align, "left") || equalsIgnoreCase(align, "center") || equalsIgnoreCase(align, "right")) {
          writeRaw(" style=\"text-align:");
          writeEscaped(align);
          writeRaw("\"");
        }
      }
      if (const char* colspan = findAttr(atts, "colspan")) {
        writeRaw(" colspan=\"");
        writeEscaped(colspan);
        writeRaw("\"");
      }
      if (const char* rowspan = findAttr(atts, "rowspan")) {
        writeRaw(" rowspan=\"");
        writeEscaped(rowspan);
        writeRaw("\"");
      }
      writeRaw(">");
      return;
    }
    if (equalsIgnoreCase(tag, "a")) {
      const char* href = findAttrLocal(atts, "href");
      const char* type = findAttr(atts, "type");
      if (href && href[0] == '#' && href[1] != '\0') {
        const std::string targetId = stripLeadingHash(href);
        inlineLinkDepth = d;
        markCurrentNeedsResolve();
        if (type && equalsIgnoreCase(type, "note")) {
          writeRaw("<a href=\"notes.html#");
          writeEscaped(targetId);
          writeRaw("\">");
        } else {
          writeRaw("<a href=\"");
          writeRaw(REF_PH_PREFIX);
          writeEscaped(targetId);
          writeRaw(PH_SUFFIX);
          writeRaw("\">");
        }
      }
      return;
    }
    if (equalsIgnoreCase(tag, "image")) {
      const char* href = findAttrLocal(atts, "href");
      if (href && href[0] == '#' && href[1] != '\0') {
        const std::string imgId = stripLeadingHash(href);
        const char* alt = findAttr(atts, "alt");
        currentSpineHasContent = true;
        markCurrentNeedsResolve();
        writeRaw("<img src=\"");
        writeRaw(IMG_PH_PREFIX);
        writeEscaped(imgId);
        writeRaw(PH_SUFFIX);
        writeRaw("\" alt=\"");
        writeEscaped(alt ? alt : "");
        writeRaw("\"/>");
      }
      return;
    }
  }

  void emitBodyEndTag(std::string_view tag, int d) {
    if (titleCaptureDepth == d && equalsIgnoreCase(tag, "title")) {
      titleCaptureDepth = -1;
      const std::string cleanTitle = utf8ComposeNfc(trimWhitespace(titleCaptureText));
      if (!titleCaptureHtml.empty()) {
        if (zone == Zone::NotesBody) {
          writeRaw("<p><strong>");
          writeRaw(titleCaptureHtml);
          writeRaw("</strong></p>\n");
        } else {
          const int levelIdx = std::clamp(sectionDepth > 0 ? sectionDepth - 1 : 0, 0, 3);
          const char hDigit = static_cast<char>('1' + std::min(levelIdx, 2));
          std::string open = "<h";
          open.push_back(hDigit);
          if (!pendingSectionAnchor.empty() && currentSpineHasContent) {
            open.append(" id=\"");
            appendXmlEscaped(open, pendingSectionAnchor);
            open.push_back('"');
          }
          open.push_back('>');
          writeRaw(open);
          writeRaw(titleCaptureHtml);
          std::string close = "</h";
          close.push_back(hDigit);
          close.append(">\n");
          writeRaw(close);

          if (!cleanTitle.empty() && currentSpineIdx >= 0) {
            Fb2TocRecord rec;
            rec.title = cleanTitle;
            rec.href = std::to_string(currentSpineIdx) + ".html";
            rec.anchor = currentSpineHasContent ? pendingSectionAnchor : "";
            rec.level = static_cast<uint8_t>(levelIdx);
            tocRecords.push_back(std::move(rec));
          }
          pendingSectionAnchor.clear();
          currentSpineHasContent = true;
        }
      }
      titleCaptureText.clear();
      titleCaptureHtml.clear();
      return;
    }
    if (equalsIgnoreCase(tag, "subtitle")) {
      writeRaw("</strong></p>\n");
      return;
    }
    if (equalsIgnoreCase(tag, "p")) {
      if (titleCaptureDepth >= 0) return;
      inParagraph = false;
      writeRaw("</p>\n");
      return;
    }
    if (equalsIgnoreCase(tag, "emphasis")) {
      writeRaw("</em>");
      return;
    }
    if (equalsIgnoreCase(tag, "strong")) {
      writeRaw("</strong>");
      return;
    }
    if (equalsIgnoreCase(tag, "strikethrough")) {
      writeRaw("</del>");
      return;
    }
    if (equalsIgnoreCase(tag, "sup")) {
      writeRaw("</sup>");
      return;
    }
    if (equalsIgnoreCase(tag, "sub")) {
      writeRaw("</sub>");
      return;
    }
    if (equalsIgnoreCase(tag, "code")) {
      writeRaw("</code>");
      return;
    }
    if (equalsIgnoreCase(tag, "epigraph") || equalsIgnoreCase(tag, "cite")) {
      writeRaw("</blockquote>\n");
      return;
    }
    if (equalsIgnoreCase(tag, "text-author")) {
      writeRaw("</em></p>\n");
      return;
    }
    if (equalsIgnoreCase(tag, "poem")) {
      if (poemDepth > 0) poemDepth--;
      writeRaw("</blockquote>\n");
      return;
    }
    if (equalsIgnoreCase(tag, "stanza")) {
      if (stanzaDepth > 0) stanzaDepth--;
      writeRaw("</p>\n");
      return;
    }
    if (equalsIgnoreCase(tag, "v")) {
      inVerseLine = false;
      return;
    }
    if (equalsIgnoreCase(tag, "table")) {
      writeRaw("</table>\n");
      return;
    }
    if (equalsIgnoreCase(tag, "tr")) {
      writeRaw("</tr>\n");
      return;
    }
    if (equalsIgnoreCase(tag, "th")) {
      writeRaw("</th>");
      return;
    }
    if (equalsIgnoreCase(tag, "td")) {
      writeRaw("</td>");
      return;
    }
    if (equalsIgnoreCase(tag, "a") && inlineLinkDepth == d) {
      inlineLinkDepth = -1;
      writeRaw("</a>");
      return;
    }
  }

  static void XMLCALL endElement(void* userData, const XML_Char* name) {
    auto* self = static_cast<Fb2Builder*>(userData);
    self->depth--;
    if (self->ioError) return;

    const int d = self->depth;
    const std::string_view tag = localName(name);

    if (self->zone == Zone::Binary && self->zoneDepth == d && equalsIgnoreCase(tag, "binary")) {
      self->zone = Zone::None;
      self->zoneDepth = -1;
      std::string ext;
      size_t bytes = 0;
      if (self->binaryDecoder.finish(ext, bytes)) {
        if (ext.empty()) {
          ext = Base64BinaryDecoder::detectExtensionFromContentType(self->activeBinContentType);
        }
        const std::string tmpPath = self->imagesDir + "/" + self->activeBinSafeKey + ".tmp";
        if (!ext.empty() && !equalsIgnoreCase(ext, ".bmp")) {
          // ImageBlock/Epub natively supports .jpg, .png, .gif. (.bmp is used only via Txt cover fallback if needed.)
          const std::string finalPath = self->imagesDir + "/" + self->activeBinSafeKey + ext;
          if (Storage.rename(tmpPath.c_str(), finalPath.c_str())) {
            self->binIdToRelPath[self->activeBinId] = "images/" + self->activeBinSafeKey + ext;
          } else {
            Storage.remove(tmpPath.c_str());
          }
        } else {
          Storage.remove(tmpPath.c_str());
        }
      }
      self->activeBinId.clear();
      return;
    }

    if (self->zone == Zone::TitleInfo) {
      if (self->annotationDepth == d && equalsIgnoreCase(tag, "annotation")) {
        self->annotationDepth = -1;
        self->writeRaw("</blockquote>\n");
        self->currentSpineHasContent = true;
        return;
      }
      if (self->annotationDepth >= 0) {
        self->emitBodyEndTag(tag, d);
        return;
      }
      if (self->authorDepth == d && equalsIgnoreCase(tag, "author")) {
        self->authorDepth = -1;
        std::string full;
        auto addPart = [&](const std::string& p) {
          const std::string t = trimWhitespace(p);
          if (!t.empty()) {
            if (!full.empty()) full.push_back(' ');
            full.append(t);
          }
        };
        addPart(self->firstName);
        addPart(self->middleName);
        addPart(self->lastName);
        if (full.empty()) addPart(self->nickname);
        if (!full.empty()) {
          if (!self->authorsJoined.empty()) self->authorsJoined.append(", ");
          self->authorsJoined.append(full);
        }
      } else if (self->coverpageDepth == d && equalsIgnoreCase(tag, "coverpage")) {
        self->coverpageDepth = -1;
      } else if (self->zoneDepth == d && equalsIgnoreCase(tag, "title-info")) {
        self->zone = Zone::None;
        self->zoneDepth = -1;
      }
      self->metaTag.clear();
      return;
    }

    if (self->zone == Zone::PrimaryBody || self->zone == Zone::NotesBody) {
      if (self->zoneDepth == d && equalsIgnoreCase(tag, "body")) {
        if (self->zone == Zone::PrimaryBody) {
          self->closeCurrentHtml();
        }
        self->zone = Zone::None;
        self->zoneDepth = -1;
        return;
      }
      if (equalsIgnoreCase(tag, "section")) {
        if (self->zone == Zone::NotesBody) {
          self->writeRaw("</div>\n");
        }
        if (self->sectionDepth > 0) self->sectionDepth--;
        return;
      }
      self->emitBodyEndTag(tag, d);
    }
  }

  static void XMLCALL charData(void* userData, const XML_Char* s, int len) {
    auto* self = static_cast<Fb2Builder*>(userData);
    if (len <= 0 || self->ioError) return;

    if (self->zone == Zone::Binary) {
      self->binaryDecoder.feed(s, static_cast<size_t>(len));
      return;
    }

    const std::string_view sv(s, static_cast<size_t>(len));
    if (self->zone == Zone::TitleInfo) {
      if (self->annotationDepth >= 0) {
        if (self->titleCaptureDepth >= 0) {
          self->titleCaptureText.append(sv);
        }
        self->writeEscaped(sv);
        return;
      }
      if (self->metaTag.empty()) return;
      if (equalsIgnoreCase(self->metaTag, "book-title")) {
        self->bookTitle.append(sv);
      } else if (equalsIgnoreCase(self->metaTag, "lang")) {
        self->language.append(sv);
      } else if (equalsIgnoreCase(self->metaTag, "first-name")) {
        self->firstName.append(sv);
      } else if (equalsIgnoreCase(self->metaTag, "middle-name")) {
        self->middleName.append(sv);
      } else if (equalsIgnoreCase(self->metaTag, "last-name")) {
        self->lastName.append(sv);
      } else if (equalsIgnoreCase(self->metaTag, "nickname")) {
        self->nickname.append(sv);
      }
      return;
    }

    if (self->zone == Zone::PrimaryBody || self->zone == Zone::NotesBody) {
      if (self->titleCaptureDepth >= 0) {
        self->titleCaptureText.append(sv);
        self->writeEscaped(sv);
        return;
      }
      if (self->inParagraph || self->inVerseLine || self->inlineLinkDepth >= 0) {
        self->writeEscaped(sv);
      } else {
        for (const char c : sv) {
          if (!isspace(static_cast<unsigned char>(c))) {
            self->writeEscaped(sv);
            self->currentSpineHasContent = true;
            break;
          }
        }
      }
    }
  }
};

bool resolveHtmlPlaceholders(const std::string& htmlPath, const std::unordered_map<std::string, std::string>& binMap,
                             const std::unordered_set<std::string>& noteIds,
                             const std::unordered_map<std::string, uint16_t>& idToSpine) {
  const std::string tmpPath = htmlPath + ".rw";
  HalFile inFile;
  if (!Storage.openFileForRead("FB2", htmlPath, inFile)) return false;

  // Read whole spine html or rewrite if needed (spines are typically 4KB-64KB).
  const size_t sz = inFile.size();
  std::string content;
  content.resize(sz);
  if (sz > 0) {
    const int n = inFile.read(&content[0], sz);
    if (n < 0 || static_cast<size_t>(n) != sz) {
      inFile.close();
      return false;
    }
  }
  inFile.close();

  std::string out;
  out.reserve(content.size());
  size_t pos = 0;
  while (pos < content.size()) {
    const size_t nextImg = content.find(IMG_PH_PREFIX, pos);
    const size_t nextRef = content.find(REF_PH_PREFIX, pos);
    const size_t next = std::min(nextImg, nextRef);
    if (next == std::string::npos) {
      out.append(content, pos, content.size() - pos);
      break;
    }
    out.append(content, pos, next - pos);
    const bool isImg = (next == nextImg);
    const size_t prefixLen = strlen(isImg ? IMG_PH_PREFIX : REF_PH_PREFIX);
    const size_t suffixLen = strlen(PH_SUFFIX);
    const size_t end = content.find(PH_SUFFIX, next + prefixLen);
    if (end == std::string::npos) {
      out.append(content, next, content.size() - next);
      break;
    }
    const std::string key = content.substr(next + prefixLen, end - (next + prefixLen));
    if (isImg) {
      auto it = binMap.find(key);
      if (it != binMap.end()) {
        appendXmlEscaped(out, it->second);
      }
      // Unresolved image leaves src="" -> ChapterHtmlSlimParser displays [Image: alt] cleanly.
    } else {
      if (noteIds.find(key) != noteIds.end()) {
        out.append("notes.html#");
        appendXmlEscaped(out, key);
      } else {
        auto it = idToSpine.find(key);
        if (it != idToSpine.end()) {
          out.append(std::to_string(it->second));
          out.append(".html#");
          appendXmlEscaped(out, key);
        } else {
          out.push_back('#');
          appendXmlEscaped(out, key);
        }
      }
    }
    pos = end + suffixLen;
  }

  HalFile outFile;
  if (!Storage.openFileForWrite("FB2", tmpPath, outFile)) return false;
  bool ok = true;
  {
    serialization::BufferedFileWriter w(outFile, IO_CHUNK_BYTES);
    w.write(out.data(), out.size());
    ok = w.flush();
  }
  const bool closed = outFile.close();
  if (!ok || !closed) {
    Storage.remove(tmpPath.c_str());
    return false;
  }
  Storage.remove(htmlPath.c_str());
  return Storage.rename(tmpPath.c_str(), htmlPath.c_str());
}

bool resolveItemSdPath(const std::string& cachePath, const std::string& itemHref, std::string& sdPathOut) {
  sdPathOut.clear();
  if (itemHref.empty()) return false;
  const std::string norm = FsHelpers::normalisePath(itemHref);
  if (norm.find("..") != std::string::npos) return false;
  if (norm.rfind("images/", 0) == 0) {
    sdPathOut = cachePath + "/" + norm;
    return true;
  }
  const std::string direct = cachePath + "/html/" + norm;
  if (norm == "notes.html" && !Storage.exists(direct.c_str())) {
    auto bmc = makeUniqueNoThrow<BookMetadataCache>(cachePath);
    if (bmc && bmc->load()) {
      const int count = bmc->getSpineCount();
      for (int i = 0; i < count; i++) {
        if (bmc->getSpineEntry(i).href == "notes.html") {
          sdPathOut = cachePath + "/html/" + std::to_string(i) + ".html";
          return true;
        }
      }
    }
  }
  sdPathOut = direct;
  return true;
}

}  // namespace

bool Fb2::loadMetadata(const std::string& filepath, std::string& title, std::string& author) {
  title.clear();
  author.clear();

  auto probe = makeUniqueNoThrow<Fb2MetaProbe>();
  if (!probe) return false;

  XML_Parser parser = XML_ParserCreate(nullptr);
  if (!parser) return false;
  const ScopedCleanup freeParser{[&]() { XML_ParserFree(parser); }};

  XML_SetUserData(parser, probe.get());
  XML_SetElementHandler(parser, Fb2MetaProbe::startElement, Fb2MetaProbe::endElement);
  XML_SetCharacterDataHandler(parser, Fb2MetaProbe::charData);

  if (!streamFb2ThroughExpat(filepath, parser, probe->feed, /*allowEarlyStop=*/true)) {
    return false;
  }

  title = utf8ComposeNfc(trimWhitespace(probe->bookTitle));
  author = utf8ComposeNfc(trimWhitespace(probe->authorsJoined));
  if (title.empty()) {
    title = utf8ComposeNfc(FsHelpers::getFileNameWithoutExtension(filepath));
  }
  return true;
}

bool Fb2::loadSyncMetadata(const std::string& filepath, std::string& series, std::optional<float>& seriesIndex) {
  series.clear();
  seriesIndex.reset();

  auto probe = makeUniqueNoThrow<Fb2MetaProbe>();
  if (!probe) return false;

  XML_Parser parser = XML_ParserCreate(nullptr);
  if (!parser) return false;
  const ScopedCleanup freeParser{[&]() { XML_ParserFree(parser); }};

  XML_SetUserData(parser, probe.get());
  XML_SetElementHandler(parser, Fb2MetaProbe::startElement, Fb2MetaProbe::endElement);
  XML_SetCharacterDataHandler(parser, Fb2MetaProbe::charData);

  if (!streamFb2ThroughExpat(filepath, parser, probe->feed, /*allowEarlyStop=*/true)) {
    return false;
  }

  series = std::move(probe->series);
  seriesIndex = probe->seriesIndex;
  return true;
}

bool Fb2::generateThumbBmpFromSource(const std::string& filepath, const std::string& cachePath,
                                     const std::string& destThumbPath, int height) {
  if (Storage.exists(destThumbPath.c_str())) return true;
  if (!Storage.exists(cachePath.c_str())) {
    Storage.mkdir(cachePath.c_str());
  }

  auto probe = makeUniqueNoThrow<Fb2MetaProbe>();
  if (!probe) return false;
  probe->wantCoverBinary = true;
  probe->coverTmpPath = cachePath + "/.fb2_cover.tmp";

  XML_Parser parser = XML_ParserCreate(nullptr);
  if (!parser) return false;
  const ScopedCleanup cleanup{[&]() {
    probe->binaryDecoder.abort();
    XML_ParserFree(parser);
  }};

  XML_SetUserData(parser, probe.get());
  XML_SetElementHandler(parser, Fb2MetaProbe::startElement, Fb2MetaProbe::endElement);
  XML_SetCharacterDataHandler(parser, Fb2MetaProbe::charData);

  if (!streamFb2ThroughExpat(filepath, parser, probe->feed, /*allowEarlyStop=*/true) || !probe->coverExtracted) {
    Storage.remove(probe->coverTmpPath.c_str());
    // Cache negative marker matching EPUB behavior so Home cover grid doesn't rescan.
    HalFile marker;
    if (Storage.openFileForWrite("FB2", destThumbPath, marker)) {
      marker.close();
    }
    return false;
  }

  HalFile imgFile;
  if (!Storage.openFileForRead("FB2", probe->coverTmpPath, imgFile)) {
    Storage.remove(probe->coverTmpPath.c_str());
    return false;
  }
  HalFile bmpFile;
  if (!Storage.openFileForWrite("FB2", destThumbPath, bmpFile)) {
    imgFile.close();
    Storage.remove(probe->coverTmpPath.c_str());
    return false;
  }

  const int targetW = static_cast<int>(height * 0.6f);
  bool success = false;
  if (probe->coverExt == ".jpg") {
    success = JpegToBmpConverter::jpegFileTo1BitBmpStreamWithSize(imgFile, bmpFile, targetW, height);
  } else if (probe->coverExt == ".png") {
    success = PngToBmpConverter::pngFileTo1BitBmpStreamWithSize(imgFile, bmpFile, targetW, height);
  } else if (probe->coverExt == ".gif") {
    success = GifToBmpConverter::gifFileTo1BitBmpStreamWithSize(imgFile, bmpFile, targetW, height);
  }

  imgFile.close();
  bmpFile.close();
  Storage.remove(probe->coverTmpPath.c_str());
  if (!success) {
    HalFile marker;
    if (Storage.openFileForWrite("FB2", destThumbPath, marker)) {
      marker.close();
    }
  }
  return success;
}

void Fb2::invalidateCache(const std::string& cachePath) {
  Storage.removeDir((cachePath + "/html").c_str());
  Storage.removeDir((cachePath + "/sections").c_str());
  Storage.removeDir((cachePath + "/images").c_str());
}

bool Fb2::validateCache(const std::string& filepath, const std::string& cachePath) {
  const std::string htmlPath = cachePath + "/html/0.html";
  if (!Storage.exists(htmlPath.c_str())) {
    invalidateCache(cachePath);
    return false;
  }

  HalFile htmlFile;
  if (!Storage.openFileForRead("FB2", htmlPath, htmlFile)) {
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

  if (strstr(header, FB2_CACHE_MAGIC) == nullptr) {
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
  if (!Storage.openFileForRead("FB2", filepath, src)) {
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

bool Fb2::buildCache(const std::string& filepath, const std::string& cachePath,
                     std::unique_ptr<BookMetadataCache>& bookMetadataCache) {
  LOG_DBG("FB2", "Building cache for %s", filepath.c_str());

  if (!Storage.exists(cachePath.c_str())) {
    Storage.mkdir(cachePath.c_str());
  } else {
    invalidateCache(cachePath);
  }
  const std::string htmlDir = cachePath + "/html";
  const std::string imagesDir = cachePath + "/images";
  if (!Storage.mkdir(htmlDir.c_str()) || !Storage.mkdir(imagesDir.c_str())) {
    LOG_ERR("FB2", "Failed to create FB2 cache subdirs");
    return false;
  }

  if (!bookMetadataCache->beginWrite() || !bookMetadataCache->beginContentOpfPass()) {
    return false;
  }

  auto builder = makeUniqueNoThrow<Fb2Builder>();
  if (!builder) return false;
  builder->filepath = filepath;
  builder->cachePath = cachePath;
  builder->htmlDir = htmlDir;
  builder->imagesDir = imagesDir;
  builder->bmc = bookMetadataCache.get();

  HalFile srcSizeProbe;
  if (Storage.openFileForRead("FB2", filepath, srcSizeProbe)) {
    builder->sourceSize = srcSizeProbe.size();
    srcSizeProbe.close();
  }

  XML_Parser parser = XML_ParserCreate(nullptr);
  if (!parser) return false;
  const ScopedCleanup cleanup{[&]() {
    builder->binaryDecoder.abort();
    builder->closeCurrentHtml();
    XML_ParserFree(parser);
  }};

  XML_SetUserData(parser, builder.get());
  XML_SetElementHandler(parser, Fb2Builder::startElement, Fb2Builder::endElement);
  XML_SetCharacterDataHandler(parser, Fb2Builder::charData);

  const bool parsed = streamFb2ThroughExpat(filepath, parser, builder->feed, /*allowEarlyStop=*/false);
  builder->closeCurrentHtml();
  if (!parsed || builder->ioError) {
    LOG_ERR("FB2", "Failed parsing FB2: %s", filepath.c_str());
    invalidateCache(cachePath);
    return false;
  }

  // Ensure at least one empty primary spine exists if a file had no primary body.
  if (builder->spineCount == 0) {
    if (!builder->openNewPrimarySpine()) return false;
    builder->closeCurrentHtml();
  }

  // If <body name="notes"> produced content, promote .notes_tmp.html -> html/<spineCount>.html
  // and register SpineEntry("notes.html").
  int notesSpineIdx = -1;
  if (builder->notesCreated) {
    notesSpineIdx = builder->spineCount++;
    const std::string notesHtmlPath = htmlDir + "/" + std::to_string(notesSpineIdx) + ".html";
    if (!Storage.rename(builder->notesTmpPath.c_str(), notesHtmlPath.c_str())) {
      LOG_ERR("FB2", "Failed to promote notes spine HTML");
      Storage.remove(builder->notesTmpPath.c_str());
      invalidateCache(cachePath);
      return false;
    }
    builder->spineHrefs.push_back("notes.html");
    bookMetadataCache->createSpineEntry("notes.html");
  }

  if (!bookMetadataCache->endContentOpfPass() || !bookMetadataCache->beginTocPass()) {
    invalidateCache(cachePath);
    return false;
  }

  // Resolve deferred image/link placeholders only in spines that contain them.
  for (size_t i = 0; i < builder->spineNeedsResolve.size(); i++) {
    if (builder->spineNeedsResolve[i]) {
      const std::string spinePath = htmlDir + "/" + std::to_string(i) + ".html";
      if (!resolveHtmlPlaceholders(spinePath, builder->binIdToRelPath, builder->noteIds, builder->idToSpine)) {
        invalidateCache(cachePath);
        return false;
      }
    }
  }
  if (notesSpineIdx >= 0 && builder->notesNeedsResolve) {
    const std::string notesPath = htmlDir + "/" + std::to_string(notesSpineIdx) + ".html";
    if (!resolveHtmlPlaceholders(notesPath, builder->binIdToRelPath, builder->noteIds, builder->idToSpine)) {
      invalidateCache(cachePath);
      return false;
    }
  }

  std::string docTitle = utf8ComposeNfc(trimWhitespace(builder->bookTitle));
  if (docTitle.empty()) {
    docTitle = utf8ComposeNfc(FsHelpers::getFileNameWithoutExtension(filepath));
  }
  const std::string docAuthor = utf8ComposeNfc(trimWhitespace(builder->authorsJoined));
  std::string docLang = trimWhitespace(builder->language);
  if (docLang.empty()) docLang = "en";

  if (builder->tocRecords.empty()) {
    bookMetadataCache->createTocEntry(docTitle, "0.html", "", 0);
  } else {
    for (const auto& rec : builder->tocRecords) {
      bookMetadataCache->createTocEntry(rec.title, rec.href, rec.anchor, rec.level);
    }
  }
  if (notesSpineIdx >= 0) {
    bookMetadataCache->createTocEntry("Notes", "notes.html", "", 0);
  }

  if (!bookMetadataCache->endTocPass() || !bookMetadataCache->endWrite()) {
    invalidateCache(cachePath);
    return false;
  }

  BookMetadataCache::BookMetadata bookMetadata;
  bookMetadata.title = docTitle;
  bookMetadata.author = docAuthor;
  bookMetadata.language = docLang;
  if (!builder->coverBinId.empty()) {
    auto it = builder->binIdToRelPath.find(builder->coverBinId);
    if (it != builder->binIdToRelPath.end()) {
      bookMetadata.coverItemHref = it->second;
    }
  }

  if (!bookMetadataCache->buildBookBin(filepath, bookMetadata)) {
    LOG_ERR("FB2", "Could not build book.bin for FB2");
    return false;
  }
  bookMetadataCache->cleanupTmpFiles();

  bookMetadataCache = makeUniqueNoThrow<BookMetadataCache>(cachePath);
  if (!bookMetadataCache || !bookMetadataCache->load()) {
    LOG_ERR("FB2", "Failed to reload FB2 cache after build");
    return false;
  }
  LOG_DBG("FB2", "Built FB2 cache: %u spines, %zu TOC entries, %zu binaries", builder->spineCount,
          builder->tocRecords.size(), builder->binIdToRelPath.size());
  return true;
}

bool Fb2::readItemToStream(const std::string& filepath, const std::string& cachePath, const std::string& itemHref,
                           Print& out, const bool allowEarlyStop) {
  (void)filepath;
  std::string sdPath;
  if (!resolveItemSdPath(cachePath, itemHref, sdPath)) return false;
  HalFile f;
  if (!Storage.openFileForRead("FB2", sdPath, f)) return false;
  auto buf = makeUniqueNoThrow<uint8_t[]>(IO_CHUNK_BYTES);
  if (!buf) {
    f.close();
    return false;
  }
  bool ok = true;
  while (true) {
    const int n = f.read(buf.get(), IO_CHUNK_BYTES);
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

bool Fb2::getItemSize(const std::string& filepath, const std::string& cachePath, const std::string& itemHref,
                      size_t* size) {
  (void)filepath;
  std::string sdPath;
  if (!resolveItemSdPath(cachePath, itemHref, sdPath)) return false;
  HalFile f;
  if (!Storage.openFileForRead("FB2", sdPath, f)) return false;
  if (size) *size = f.size();
  f.close();
  return true;
}
