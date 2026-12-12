#include "AppPackage.h"

#include <FsHelpers.h>
#include <HalStorage.h>
#include <Logging.h>
#include <ZipFile.h>

#include <algorithm>
#include <cctype>
#include <cstring>

#include "InkadeArena.h"

namespace {
class ArenaPrintAdapter final : public Print {
 public:
  ArenaPrintAdapter(InkadeArena& arena, size_t maxBytes) : arena_(arena), maxBytes_(maxBytes) {}
  ~ArenaPrintAdapter() override { release(); }

  bool reserveInitial(size_t expectedSize) {
    if (expectedSize == 0 || expectedSize > maxBytes_) return false;
    cap_ = expectedSize;
    buf_ = static_cast<uint8_t*>(arena_.alloc(cap_));
    return buf_ != nullptr;
  }

  size_t write(uint8_t b) override { return write(&b, 1); }

  size_t write(const uint8_t* data, size_t len) override {
    if (failed_ || !data) return 0;
    if (len == 0) return 0;
    if (size_ + len > maxBytes_) {
      failed_ = true;
      return 0;
    }
    if (size_ + len > cap_) {
      size_t newCap = std::max(cap_ * 2, size_ + len);
      newCap = std::min(newCap, maxBytes_);
      uint8_t* grown = static_cast<uint8_t*>(arena_.realloc(buf_, newCap));
      if (!grown) {
        failed_ = true;
        return 0;
      }
      buf_ = grown;
      cap_ = newCap;
    }
    std::memcpy(buf_ + size_, data, len);
    size_ += len;
    return len;
  }

  bool ok() const { return !failed_ && buf_ != nullptr; }

  uint8_t* releaseBuffer(size_t& outLen) {
    outLen = size_;
    uint8_t* p = buf_;
    buf_ = nullptr;
    size_ = 0;
    cap_ = 0;
    return p;
  }

  void release() {
    if (buf_) {
      arena_.free(buf_);
      buf_ = nullptr;
    }
    size_ = 0;
    cap_ = 0;
  }

 private:
  InkadeArena& arena_;
  size_t maxBytes_;
  uint8_t* buf_ = nullptr;
  size_t size_ = 0;
  size_t cap_ = 0;
  bool failed_ = false;
};

class StringPrintAdapter final : public Print {
 public:
  explicit StringPrintAdapter(size_t maxBytes) : maxBytes_(maxBytes) {}

  size_t write(uint8_t b) override { return write(&b, 1); }

  size_t write(const uint8_t* data, size_t len) override {
    if (overflowed_ || !data) return 0;
    if (out.size() + len > maxBytes_) {
      overflowed_ = true;
      return 0;
    }
    out.append(reinterpret_cast<const char*>(data), len);
    return len;
  }

  bool ok() const { return !overflowed_; }
  std::string out;

 private:
  size_t maxBytes_;
  bool overflowed_ = false;
};

bool hasIkdExtension(std::string_view name) {
  if (name.size() < 4) return false;
  const std::string_view ext = name.substr(name.size() - 4);
  return (ext[0] == '.' && std::tolower(static_cast<unsigned char>(ext[1])) == 'i' &&
          std::tolower(static_cast<unsigned char>(ext[2])) == 'k' &&
          std::tolower(static_cast<unsigned char>(ext[3])) == 'd');
}

std::string joinPath(std::string_view base, std::string_view child) {
  std::string out(base);
  if (!out.empty() && out.back() != '/') out.push_back('/');
  out.append(child);
  return out;
}
}  // namespace

bool AppPackage::loadManifestFromPath(const std::string& packagePath, AppManifest& outManifest, std::string& outError) {
  outError.clear();
  if (packagePath.empty()) {
    outError = "Empty package path";
    return false;
  }

  std::string cleanPkg = packagePath;
  while (cleanPkg.size() > 1 && cleanPkg.back() == '/') {
    cleanPkg.pop_back();
  }

  if (hasIkdExtension(cleanPkg)) {
    ZipFile zip(cleanPkg);
    if (!zip.open()) {
      outError = "Cannot open .ikd cartridge";
      return false;
    }

    std::string manifestMember;
    std::string zipPrefix;
    size_t dummySize = 0;
    if (zip.getInflatedFileSize("app.json", &dummySize)) {
      manifestMember = "app.json";
    } else {
      zip.enumerateFilePaths([&](std::string_view entry) {
        if (!manifestMember.empty()) return;
        constexpr std::string_view kSuffix = "/app.json";
        if (entry.size() > kSuffix.size() && entry.substr(entry.size() - kSuffix.size()) == kSuffix) {
          const std::string_view prefix = entry.substr(0, entry.size() - kSuffix.size());
          if (prefix.find('/') == std::string_view::npos && prefix != ".." && prefix != ".") {
            zipPrefix = std::string(prefix) + "/";
            manifestMember = std::string(entry);
          }
        }
      });
    }

    if (manifestMember.empty()) {
      zip.close();
      outError = "Cartridge missing app.json";
      return false;
    }

    StringPrintAdapter sink(64 * 1024);
    const bool readOk = zip.readFileToStream(manifestMember.c_str(), sink, 1024);
    zip.close();
    if (!readOk || !sink.ok()) {
      outError = "Failed to read app.json from cartridge";
      return false;
    }

    if (!parseAppManifestJson(sink.out, outManifest, outError)) {
      return false;
    }
    outManifest.packagePath = cleanPkg;
    outManifest.isZipCartridge = true;
    outManifest.zipPrefix = std::move(zipPrefix);
    return true;
  }

  // Unpacked directory package
  const std::string manifestPath = joinPath(cleanPkg, "app.json");
  std::string json;
  if (!Storage.readFileToString("APPPKG", manifestPath, 64 * 1024, json)) {
    outError = "Missing or unreadable app.json";
    return false;
  }
  if (!parseAppManifestJson(json, outManifest, outError)) {
    return false;
  }
  outManifest.packagePath = cleanPkg;
  outManifest.isZipCartridge = false;
  outManifest.zipPrefix.clear();
  return true;
}

std::vector<AppManifest> AppPackage::scanInstalledApps(const char* appsRoot) {
  std::vector<AppManifest> apps;
  const char* rootPath = (appsRoot && appsRoot[0] != '\0') ? appsRoot : "/apps";

  HalFile dir = Storage.open(rootPath);
  if (!dir || !dir.isDirectory()) {
    if (dir.isOpen()) dir.close();
    return apps;
  }

  char nameBuf[256];
  while (true) {
    HalFile entry = dir.openNextFile();
    if (!entry) break;
    entry.getName(nameBuf, sizeof(nameBuf));
    const bool isDir = entry.isDirectory();
    if (entry.isOpen()) entry.close();

    if (nameBuf[0] == '\0' || nameBuf[0] == '.' || std::strcmp(nameBuf, ".") == 0 ||
        std::strcmp(nameBuf, "..") == 0) {
      continue;
    }
    if (!isDir && !hasIkdExtension(nameBuf)) {
      continue;
    }

    const std::string candidatePath = joinPath(rootPath, nameBuf);
    AppManifest manifest;
    std::string err;
    if (loadManifestFromPath(candidatePath, manifest, err)) {
      apps.push_back(std::move(manifest));
    } else {
      LOG_ERR("APPPKG", "Skipping '%s': %s", candidatePath.c_str(), err.c_str());
    }
  }
  if (dir.isOpen()) dir.close();

  std::sort(apps.begin(), apps.end(), [](const AppManifest& a, const AppManifest& b) {
    std::string la = a.name;
    std::string lb = b.name;
    for (char& c : la) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (char& c : lb) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (la != lb) return la < lb;
    return a.id < b.id;
  });
  return apps;
}

bool AppPackage::open(const std::string& packagePath, std::string& outError) {
  close();
  if (!loadManifestFromPath(packagePath, manifest_, outError)) {
    return false;
  }
  if (!assetExists(manifest_.entry)) {
    outError = "Entry file missing: " + manifest_.entry;
    manifest_ = AppManifest{};
    return false;
  }
  open_ = true;
  return true;
}

void AppPackage::close() {
  open_ = false;
  manifest_ = AppManifest{};
}

std::string AppPackage::resolveDiskPath(std::string_view cleanRel) const {
  return joinPath(manifest_.packagePath, cleanRel);
}

std::string AppPackage::resolveZipMember(std::string_view cleanRel) const {
  if (manifest_.zipPrefix.empty()) return std::string(cleanRel);
  return manifest_.zipPrefix + std::string(cleanRel);
}

bool AppPackage::assetExists(std::string_view relPath) const {
  std::string clean;
  if (!normalizeRelativeAssetPath(relPath, clean)) return false;

  if (manifest_.isZipCartridge) {
    ZipFile zip(manifest_.packagePath);
    if (!zip.open()) return false;
    size_t sz = 0;
    const bool exists = zip.getInflatedFileSize(resolveZipMember(clean).c_str(), &sz);
    zip.close();
    return exists;
  }

  return Storage.exists(resolveDiskPath(clean).c_str());
}

bool AppPackage::readAssetToString(std::string_view relPath, std::string& outData, size_t maxBytes) const {
  outData.clear();
  std::string clean;
  if (!normalizeRelativeAssetPath(relPath, clean)) return false;

  if (manifest_.isZipCartridge) {
    ZipFile zip(manifest_.packagePath);
    if (!zip.open()) return false;
    const std::string member = resolveZipMember(clean);
    size_t inflatedSize = 0;
    if (!zip.getInflatedFileSize(member.c_str(), &inflatedSize) || inflatedSize > maxBytes) {
      zip.close();
      return false;
    }
    StringPrintAdapter sink(maxBytes);
    if (inflatedSize > 0) sink.out.reserve(inflatedSize);
    const bool ok = zip.readFileToStream(member.c_str(), sink, 2048);
    zip.close();
    if (!ok || !sink.ok()) return false;
    outData = std::move(sink.out);
    return true;
  }

  const std::string fullPath = resolveDiskPath(clean);
  HalFile file = Storage.open(fullPath.c_str());
  if (!file || file.isDirectory()) {
    if (file.isOpen()) file.close();
    return false;
  }
  const size_t sz = file.size();
  if (sz > maxBytes) {
    if (file.isOpen()) file.close();
    return false;
  }
  outData.resize(sz);
  size_t totalRead = 0;
  while (totalRead < sz) {
    const int n = file.read(reinterpret_cast<uint8_t*>(&outData[totalRead]), sz - totalRead);
    if (n <= 0) break;
    totalRead += static_cast<size_t>(n);
  }
  if (file.isOpen()) file.close();
  if (totalRead != sz) {
    outData.clear();
    return false;
  }
  return true;
}

bool AppPackage::readAssetToArena(std::string_view relPath, InkadeArena& arena, uint8_t*& outBuffer, size_t& outSize,
                                  size_t maxBytes) const {
  outBuffer = nullptr;
  outSize = 0;
  std::string clean;
  if (!normalizeRelativeAssetPath(relPath, clean)) return false;

  if (manifest_.isZipCartridge) {
    ZipFile zip(manifest_.packagePath);
    if (!zip.open()) return false;
    const std::string member = resolveZipMember(clean);
    size_t inflatedSize = 0;
    if (!zip.getInflatedFileSize(member.c_str(), &inflatedSize) || inflatedSize > maxBytes) {
      zip.close();
      return false;
    }
    if (inflatedSize == 0) {
      zip.close();
      outBuffer = static_cast<uint8_t*>(arena.alloc(1));
      outSize = 0;
      return outBuffer != nullptr;
    }
    ArenaPrintAdapter sink(arena, maxBytes);
    if (!sink.reserveInitial(inflatedSize)) {
      zip.close();
      return false;
    }
    const bool ok = zip.readFileToStream(member.c_str(), sink, 2048);
    zip.close();
    if (!ok || !sink.ok()) {
      sink.release();
      return false;
    }
    outBuffer = sink.releaseBuffer(outSize);
    return outBuffer != nullptr;
  }

  const std::string fullPath = resolveDiskPath(clean);
  HalFile file = Storage.open(fullPath.c_str());
  if (!file || file.isDirectory()) {
    if (file.isOpen()) file.close();
    return false;
  }
  const size_t sz = file.size();
  if (sz > maxBytes) {
    if (file.isOpen()) file.close();
    return false;
  }
  uint8_t* buf = static_cast<uint8_t*>(arena.alloc(std::max<size_t>(1, sz)));
  if (!buf) {
    if (file.isOpen()) file.close();
    return false;
  }
  size_t totalRead = 0;
  while (totalRead < sz) {
    const int n = file.read(buf + totalRead, sz - totalRead);
    if (n <= 0) break;
    totalRead += static_cast<size_t>(n);
  }
  if (file.isOpen()) file.close();
  if (totalRead != sz) {
    arena.free(buf);
    return false;
  }
  outBuffer = buf;
  outSize = sz;
  return true;
}
