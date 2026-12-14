#pragma once

#include <Arduino.h>
#include <Print.h>
#include <fcntl.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

typedef int oflag_t;
#ifndef O_AT_END
#define O_AT_END 0x0400
#endif

class HalFile : public Print {
 public:
  HalFile() = default;
  ~HalFile() override {
    if (isOpen()) close();
  }
  HalFile(const HalFile&) = delete;
  HalFile& operator=(const HalFile&) = delete;
  HalFile(HalFile&& other) noexcept
      : file_(other.file_),
        isDir_(other.isDir_),
        dirPath_(std::move(other.dirPath_)),
        dirEntries_(std::move(other.dirEntries_)),
        dirCursor_(other.dirCursor_),
        name_(std::move(other.name_)) {
    other.file_ = nullptr;
    other.isDir_ = false;
  }
  HalFile& operator=(HalFile&& other) noexcept {
    if (this != &other) {
      if (isOpen()) close();
      file_ = other.file_;
      isDir_ = other.isDir_;
      dirPath_ = std::move(other.dirPath_);
      dirEntries_ = std::move(other.dirEntries_);
      dirCursor_ = other.dirCursor_;
      name_ = std::move(other.name_);
      other.file_ = nullptr;
      other.isDir_ = false;
    }
    return *this;
  }

  bool openFile(const std::string& fullPath, const char* mode, const std::string& displayName) {
    if (isOpen()) close();
    file_ = std::fopen(fullPath.c_str(), mode);
    if (file_) {
      isDir_ = false;
      name_ = displayName;
    }
    return file_ != nullptr;
  }

  bool openDirectory(const std::string& fullPath, const std::string& displayName) {
    if (isOpen()) close();
    std::error_code ec;
    if (!std::filesystem::is_directory(fullPath, ec)) return false;
    isDir_ = true;
    dirPath_ = fullPath;
    name_ = displayName;
    dirEntries_.clear();
    for (const auto& entry : std::filesystem::directory_iterator(fullPath, ec)) {
      dirEntries_.push_back(entry.path().string());
    }
    dirCursor_ = 0;
    return true;
  }

  size_t getName(char* out, size_t len) const {
    if (!out || len == 0) return 0;
    std::strncpy(out, name_.c_str(), len - 1);
    out[len - 1] = '\0';
    return std::strlen(out);
  }
  bool isDirectory() const { return isDir_; }

  HalFile openNextFile() {
    HalFile next;
    if (!isDir_ || dirCursor_ >= dirEntries_.size()) return next;
    const std::string& p = dirEntries_[dirCursor_++];
    const std::string base = std::filesystem::path(p).filename().string();
    std::error_code ec;
    if (std::filesystem::is_directory(p, ec)) {
      next.openDirectory(p, base);
    } else {
      next.openFile(p, "rb", base);
    }
    return next;
  }

  int available() const { return file_ ? static_cast<int>(constSize() - position()) : 0; }
  int read() { return file_ ? std::fgetc(file_) : -1; }
  int read(void* dst, size_t count) {
    if (!file_) return -1;
    return static_cast<int>(std::fread(dst, 1, count, file_));
  }
  size_t write(uint8_t b) override { return write(&b, 1); }
  size_t write(const uint8_t* buffer, size_t count) override {
    if (!file_) return 0;
    return std::fwrite(buffer, 1, count, file_);
  }
  size_t write(const void* buffer, size_t count) { return write(static_cast<const uint8_t*>(buffer), count); }
  void flush() {
    if (file_) std::fflush(file_);
  }
  bool seek(size_t pos) { return file_ && std::fseek(file_, static_cast<long>(pos), SEEK_SET) == 0; }
  bool seekSet(size_t offset) { return seek(offset); }
  bool seekCur(int64_t offset) { return file_ && std::fseek(file_, static_cast<long>(offset), SEEK_CUR) == 0; }
  size_t position() const { return file_ ? static_cast<size_t>(std::ftell(file_)) : 0; }
  size_t size() { return constSize(); }
  size_t fileSize() { return constSize(); }

  bool close() {
    if (isDir_) {
      isDir_ = false;
      dirEntries_.clear();
      dirPath_.clear();
      return true;
    }
    if (!file_) return false;
    const bool ok = std::fclose(file_) == 0;
    file_ = nullptr;
    return ok;
  }
  bool isOpen() const { return file_ != nullptr || isDir_; }
  explicit operator bool() const { return isOpen(); }

 private:
  size_t constSize() const {
    if (!file_) return 0;
    const long cur = std::ftell(file_);
    std::fseek(file_, 0, SEEK_END);
    const long end = std::ftell(file_);
    std::fseek(file_, cur, SEEK_SET);
    return end > 0 ? static_cast<size_t>(end) : 0;
  }

  std::FILE* file_ = nullptr;
  bool isDir_ = false;
  std::string dirPath_;
  std::vector<std::string> dirEntries_;
  size_t dirCursor_ = 0;
  std::string name_;
};

class HalStorage {
 public:
  static HalStorage& getInstance() {
    static HalStorage instance;
    return instance;
  }

  void setRoot(const std::string& rootDir) {
    root_ = rootDir;
    std::error_code ec;
    std::filesystem::create_directories(root_, ec);
  }

  std::string resolve(const std::string& p) const {
    if (root_.empty() || p.rfind(root_, 0) == 0) return p;
    if (!p.empty() && p.front() == '/') return root_ + p;
    return root_ + "/" + p;
  }

  HalFile open(const char* path, oflag_t oflag = O_RDONLY) {
    HalFile f;
    if (!path) return f;
    const std::string full = resolve(path);
    const std::string base = std::filesystem::path(full).filename().string();
    std::error_code ec;
    if ((oflag & O_WRONLY) || (oflag & O_RDWR)) {
      std::filesystem::create_directories(std::filesystem::path(full).parent_path(), ec);
      const char* mode = (oflag & O_AT_END) ? "ab" : "wb";
      f.openFile(full, mode, base);
      return f;
    }
    if (std::filesystem::is_directory(full, ec)) {
      f.openDirectory(full, base);
      return f;
    }
    f.openFile(full, "rb", base);
    return f;
  }

  bool exists(const char* path) const {
    if (!path) return false;
    std::error_code ec;
    return std::filesystem::exists(resolve(path), ec);
  }

  bool mkdir(const char* path, bool pFlag = true) {
    if (!path) return false;
    std::error_code ec;
    const std::string full = resolve(path);
    if (std::filesystem::is_directory(full, ec)) return true;
    return pFlag ? std::filesystem::create_directories(full, ec) : std::filesystem::create_directory(full, ec);
  }

  bool remove(const char* path) {
    if (!path) return false;
    std::error_code ec;
    return std::filesystem::remove(resolve(path), ec);
  }

  bool rename(const char* oldPath, const char* newPath) {
    if (!oldPath || !newPath) return false;
    std::error_code ec;
    std::filesystem::rename(resolve(oldPath), resolve(newPath), ec);
    return !ec;
  }

  bool replaceFile(const char* tmpPath, const char* path) {
    if (!tmpPath || !path) return false;
    std::error_code ec;
    std::filesystem::remove(resolve(path), ec);
    std::filesystem::rename(resolve(tmpPath), resolve(path), ec);
    return !ec;
  }

  bool removeDir(const char* path) {
    if (!path) return false;
    std::error_code ec;
    std::filesystem::remove_all(resolve(path), ec);
    return !ec;
  }

  bool openFileForRead(const char*, const char* path, HalFile& file) {
    if (!path) return false;
    const std::string full = resolve(path);
    return file.openFile(full, "rb", std::filesystem::path(full).filename().string());
  }
  bool openFileForRead(const char* m, const std::string& path, HalFile& file) {
    return openFileForRead(m, path.c_str(), file);
  }
  bool openFileForWrite(const char*, const char* path, HalFile& file) {
    if (!path) return false;
    const std::string full = resolve(path);
    std::filesystem::path fp(full);
    std::error_code ec;
    std::filesystem::create_directories(fp.parent_path(), ec);
    return file.openFile(fp.string(), "wb", fp.filename().string());
  }
  bool openFileForWrite(const char* m, const std::string& path, HalFile& file) {
    return openFileForWrite(m, path.c_str(), file);
  }

  bool readFileToString(const char*, const std::string& path, size_t cap, std::string& out) {
    out.clear();
    HalFile f;
    if (!openFileForRead("TST", path, f)) return false;
    const size_t sz = f.size();
    if (sz > cap) return false;
    out.resize(sz);
    const int n = sz > 0 ? f.read(out.data(), sz) : 0;
    f.close();
    return n == static_cast<int>(sz);
  }

  bool readFileToStream(const char* path, Print& out, size_t chunkSize = 256) {
    HalFile f;
    if (!openFileForRead("TST", path, f)) return false;
    std::vector<uint8_t> buf(chunkSize > 0 ? chunkSize : 256);
    while (true) {
      const int n = f.read(buf.data(), buf.size());
      if (n < 0) return false;
      if (n == 0) break;
      if (out.write(buf.data(), static_cast<size_t>(n)) != static_cast<size_t>(n)) return false;
    }
    return true;
  }

 private:
  std::string root_;
};

#define Storage HalStorage::getInstance()
