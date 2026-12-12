#include "AppSandboxFs.h"

#include <ArduinoJson.h>
#include <Logging.h>

#include <cctype>
#include <cstdio>
#include <cstring>
#include <vector>

#include "AppManifest.h"

namespace {
constexpr const char* kSensitiveFiles[] = {"/.crosspoint/wifi.json", "/.crosspoint/opds.json",
                                           "/.crosspoint/koreader.json"};

bool isShortAliasSegment(std::string_view seg) {
  while (!seg.empty() && seg.front() == ' ') seg.remove_prefix(1);
  while (!seg.empty() && (seg.back() == ' ' || seg.back() == '.')) seg.remove_suffix(1);
  const size_t tilde = seg.find('~');
  if (tilde == std::string_view::npos || tilde + 1 >= seg.size()) return false;
  if (!std::isdigit(static_cast<unsigned char>(seg[tilde + 1]))) return false;
  const size_t dot = seg.find('.');
  const size_t baseLen = (dot == std::string_view::npos) ? seg.size() : dot;
  const size_t extLen = (dot == std::string_view::npos) ? 0 : (seg.size() - dot - 1);
  return baseLen <= 8 && extLen <= 3;
}

bool startsWithCaseInsensitive(std::string_view s, std::string_view prefix) {
  if (s.size() < prefix.size()) return false;
  for (size_t i = 0; i < prefix.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(s[i])) != std::tolower(static_cast<unsigned char>(prefix[i]))) {
      return false;
    }
  }
  return true;
}

bool isValidRelDataPath(std::string_view relPath, std::string& cleanOut) {
  cleanOut.clear();
  if (relPath.empty() || relPath.front() == '/' || relPath.front() == '\\') return false;
  for (unsigned char c : relPath) {
    if (c < 0x20 || c == '\\' || c == ':' || c == '*' || c == '?' || c == '<' || c == '>' || c == '|') {
      return false;
    }
  }
  size_t pos = 0;
  while (pos < relPath.size()) {
    size_t next = relPath.find('/', pos);
    if (next == std::string_view::npos) next = relPath.size();
    const std::string_view seg = relPath.substr(pos, next - pos);
    if (seg.empty() || seg == "." || seg == ".." || isShortAliasSegment(seg)) {
      cleanOut.clear();
      return false;
    }
    if (!cleanOut.empty()) cleanOut.push_back('/');
    cleanOut.append(seg);
    pos = next + 1;
  }
  return !cleanOut.empty();
}

void ensureParentTree(const std::string& dirPath) {
  if (dirPath.empty() || Storage.exists(dirPath.c_str())) return;
  size_t pos = 1;
  while (pos <= dirPath.size()) {
    size_t slash = dirPath.find('/', pos);
    const std::string sub = (slash == std::string::npos) ? dirPath : dirPath.substr(0, slash);
    if (!sub.empty() && !Storage.exists(sub.c_str())) {
      Storage.mkdir(sub.c_str());
    }
    if (slash == std::string::npos) break;
    pos = slash + 1;
  }
}
}  // namespace

AppSandboxFs::~AppSandboxFs() { closeAll(); }

void AppSandboxFs::init(std::string appId, uint32_t permissions, std::string appDataRoot) {
  closeAll();
  appId_ = std::move(appId);
  permissions_ = permissions;
  appDataRoot_ = std::move(appDataRoot);
  while (appDataRoot_.size() > 1 && appDataRoot_.back() == '/') appDataRoot_.pop_back();
  sandboxDir_ = isValidAppId(appId_) ? (appDataRoot_ + "/" + appId_) : std::string();
  kvLoaded_ = false;
  kvMap_.clear();
}

void AppSandboxFs::closeAll() {
  for (auto& h : handles_) {
    if (h.inUse && h.file.isOpen()) {
      h.file.close();
    }
    h.inUse = false;
    h.writable = false;
  }
}

bool AppSandboxFs::isSensitiveExternalPath(std::string_view absPath) const {
  if (absPath.empty() || absPath.front() != '/') return true;
  if (absPath.find("..") != std::string_view::npos) return true;

  std::string canon;
  canon.reserve(absPath.size() + 1);
  int depth = 0;
  size_t pos = 0;
  while (pos < absPath.size()) {
    while (pos < absPath.size() && absPath[pos] == '/') ++pos;
    if (pos >= absPath.size()) break;
    size_t next = absPath.find('/', pos);
    if (next == std::string_view::npos) next = absPath.size();
    std::string_view seg = absPath.substr(pos, next - pos);
    while (!seg.empty() && seg.front() == ' ') seg.remove_prefix(1);
    while (!seg.empty() && (seg.back() == ' ' || seg.back() == '.')) seg.remove_suffix(1);
    if (depth < 2 && isShortAliasSegment(seg)) return true;
    if (!seg.empty()) {
      canon.push_back('/');
      canon.append(seg);
      ++depth;
    }
    pos = next + 1;
  }

  for (const char* sensitive : kSensitiveFiles) {
    if (startsWithCaseInsensitive(canon, sensitive)) return true;
  }
  return false;
}

bool AppSandboxFs::resolveDataPath(std::string_view relPath, std::string& fullPathOut) const {
  fullPathOut.clear();
  if (sandboxDir_.empty()) return false;
  std::string cleanRel;
  if (!isValidRelDataPath(relPath, cleanRel)) return false;
  const std::string candidate = sandboxDir_ + "/" + cleanRel;
  if (isSensitiveExternalPath(candidate)) return false;
  fullPathOut = candidate;
  return true;
}

bool AppSandboxFs::ensureSandboxDir() {
  if (sandboxDir_.empty()) return false;
  ensureParentTree(sandboxDir_);
  return Storage.exists(sandboxDir_.c_str());
}

bool AppSandboxFs::ensureKvLoaded() {
  if (kvLoaded_) return true;
  kvMap_.clear();
  kvLoaded_ = true;
  if (sandboxDir_.empty()) return false;

  const std::string kvPath = sandboxDir_ + "/kv.json";
  if (!Storage.exists(kvPath.c_str())) return true;

  std::string json;
  if (!Storage.readFileToString("APPDATA", kvPath, kMaxKvFileBytes, json)) {
    LOG_ERR("APPDATA", "Failed to read kv.json for %s", appId_.c_str());
    return false;
  }
  if (json.empty()) return true;

  JsonDocument doc;
  if (deserializeJson(doc, json) != DeserializationError::Ok || !doc.is<JsonObjectConst>()) {
    LOG_ERR("APPDATA", "Corrupt kv.json for %s", appId_.c_str());
    return false;
  }
  for (JsonPairConst kv : doc.as<JsonObjectConst>()) {
    if (kv.value().is<const char*>()) {
      kvMap_[kv.key().c_str()] = kv.value().as<const char*>();
    }
  }
  return true;
}

bool AppSandboxFs::saveKv() {
  if (!ensureSandboxDir()) return false;
  JsonDocument doc;
  JsonObject root = doc.to<JsonObject>();
  for (const auto& [k, v] : kvMap_) {
    root[k] = v;
  }
  std::string serialized;
  serializeJson(doc, serialized);
  if (serialized.size() > kMaxKvFileBytes) {
    LOG_ERR("APPDATA", "kv.json exceeds %u byte limit", static_cast<unsigned>(kMaxKvFileBytes));
    return false;
  }

  const std::string tmpPath = sandboxDir_ + "/kv.json.tmp";
  const std::string finalPath = sandboxDir_ + "/kv.json";

  if (Storage.exists(tmpPath.c_str())) Storage.remove(tmpPath.c_str());
  HalFile tmpFile;
  if (!Storage.openFileForWrite("APPDATA", tmpPath, tmpFile)) {
    if (tmpFile.isOpen()) tmpFile.close();
    return false;
  }
  const size_t written = tmpFile.write(reinterpret_cast<const uint8_t*>(serialized.data()), serialized.size());
  if (tmpFile.isOpen()) tmpFile.close();
  if (written != serialized.size()) {
    Storage.remove(tmpPath.c_str());
    return false;
  }
  if (!Storage.replaceFile(tmpPath.c_str(), finalPath.c_str())) {
    if (Storage.exists(finalPath.c_str())) Storage.remove(finalPath.c_str());
    if (!Storage.rename(tmpPath.c_str(), finalPath.c_str())) {
      Storage.remove(tmpPath.c_str());
      return false;
    }
  }
  return true;
}

bool AppSandboxFs::kvGet(std::string_view key, std::string& valueOut) {
  valueOut.clear();
  if (!ensureKvLoaded()) return false;
  const auto it = kvMap_.find(std::string(key));
  if (it == kvMap_.end()) return false;
  valueOut = it->second;
  return true;
}

bool AppSandboxFs::kvSet(std::string_view key, std::string_view value) {
  if (key.empty() || key.size() > 128 || value.size() > kMaxKvValueBytes) return false;
  ensureKvLoaded();
  kvMap_[std::string(key)] = std::string(value);
  return saveKv();
}

bool AppSandboxFs::kvDelete(std::string_view key) {
  ensureKvLoaded();
  const auto it = kvMap_.find(std::string(key));
  if (it == kvMap_.end()) return true;
  kvMap_.erase(it);
  return saveKv();
}

bool AppSandboxFs::validMarkdown(std::string_view text) {
  return !text.empty() && text.size() <= 4096 && text.find('\0') == std::string_view::npos;
}

bool AppSandboxFs::exportMarkdown(std::string_view text, uint32_t stamp, char (&path)[32]) {
  if (!(permissions_ & INK_PERM_STORAGE_WRITE) || !validMarkdown(text)) {
    return false;
  }
  if (!Storage.exists("/notes") && !Storage.mkdir("/notes")) return false;
  for (unsigned attempt = 0; attempt < 32; ++attempt) {
    snprintf(path, sizeof(path), "/notes/Inkade-%08lx.md", static_cast<unsigned long>(stamp + attempt));
    if (Storage.exists(path)) continue;
    HalFile file = Storage.open(path, O_WRONLY | O_CREAT | O_EXCL);
    if (!file) return false;
    const size_t written = file.write(text.data(), text.size());
    if (file.close() && written == text.size()) return true;
    Storage.remove(path);
    return false;
  }
  return false;
}

int AppSandboxFs::openData(std::string_view relPath, std::string_view mode) {
  std::string fullPath;
  if (!resolveDataPath(relPath, fullPath)) return -1;

  bool isRead = (mode == "r" || mode == "rb");
  bool isWrite = (mode == "w" || mode == "wb");
  bool isAppend = (mode == "a" || mode == "ab");
  if (!isRead && !isWrite && !isAppend) return -1;

  int slot = -1;
  for (int i = 0; i < static_cast<int>(kMaxOpenHandles); ++i) {
    if (!handles_[i].inUse) {
      slot = i;
      break;
    }
  }
  if (slot < 0) return -1;

  if (!isRead) {
    if (!ensureSandboxDir()) return -1;
    const size_t lastSlash = fullPath.find_last_of('/');
    if (lastSlash != std::string::npos) {
      ensureParentTree(fullPath.substr(0, lastSlash));
    }
    if (isWrite && Storage.exists(fullPath.c_str())) {
      Storage.remove(fullPath.c_str());
    }
    const oflag_t flags = O_WRONLY | O_CREAT | (isAppend ? O_AT_END : O_TRUNC);
    handles_[slot].file = Storage.open(fullPath.c_str(), flags);
  } else {
    handles_[slot].file = Storage.open(fullPath.c_str(), O_RDONLY);
  }

  if (!handles_[slot].file || !handles_[slot].file.isOpen()) {
    if (handles_[slot].file.isOpen()) handles_[slot].file.close();
    return -1;
  }

  handles_[slot].inUse = true;
  handles_[slot].writable = !isRead;
  return slot + 1;
}

int AppSandboxFs::readData(int handle, uint8_t* dst, size_t len) {
  if (handle < 1 || handle > static_cast<int>(kMaxOpenHandles) || !dst || len == 0) return -1;
  OpenHandle& h = handles_[handle - 1];
  if (!h.inUse || h.writable || !h.file.isOpen()) return -1;
  return h.file.read(dst, len);
}

int AppSandboxFs::writeData(int handle, const uint8_t* src, size_t len) {
  if (handle < 1 || handle > static_cast<int>(kMaxOpenHandles) || !src || len == 0) return -1;
  OpenHandle& h = handles_[handle - 1];
  if (!h.inUse || !h.writable || !h.file.isOpen()) return -1;
  return static_cast<int>(h.file.write(src, len));
}

bool AppSandboxFs::closeData(int handle) {
  if (handle < 1 || handle > static_cast<int>(kMaxOpenHandles)) return false;
  OpenHandle& h = handles_[handle - 1];
  if (!h.inUse) return false;
  bool ok = true;
  if (h.file.isOpen()) ok = h.file.close();
  h.inUse = false;
  h.writable = false;
  return ok;
}

bool AppSandboxFs::wipeAppData(const std::string& appId, const char* appDataRoot) {
  if (!isValidAppId(appId)) return false;
  std::string root = (appDataRoot && appDataRoot[0] != '\0') ? appDataRoot : "/.crosspoint/appdata";
  while (root.size() > 1 && root.back() == '/') root.pop_back();
  const std::string target = root + "/" + appId;
  if (!Storage.exists(target.c_str())) return true;
  return Storage.removeDir(target.c_str());
}
