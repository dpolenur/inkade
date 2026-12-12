#pragma once

#include <Print.h>

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

class HalFile : public Print {
 public:
  HalFile() = default;
  ~HalFile() override { close(); }
  HalFile(const HalFile&) = delete;
  HalFile& operator=(const HalFile&) = delete;
  HalFile(HalFile&& other) noexcept : file_(other.file_), path_(std::move(other.path_)) { other.file_ = nullptr; }
  HalFile& operator=(HalFile&& other) noexcept {
    if (this != &other) {
      close();
      file_ = other.file_;
      path_ = std::move(other.path_);
      other.file_ = nullptr;
    }
    return *this;
  }

  bool open(const char* path, const char* mode) {
    close();
    file_ = std::fopen(path, mode);
    if (file_) path_ = path;
    return file_ != nullptr;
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
    if (!file_) return true;
    const bool ok = std::fclose(file_) == 0;
    file_ = nullptr;
    path_.clear();
    return ok;
  }
  bool isOpen() const { return file_ != nullptr; }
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
  std::string path_;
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

  bool removeDir(const char* path) {
    if (!path) return false;
    std::error_code ec;
    std::filesystem::remove_all(resolve(path), ec);
    return !ec;
  }

  bool openFileForRead(const char*, const char* path, HalFile& file) {
    return path && file.open(resolve(path).c_str(), "rb");
  }
  bool openFileForRead(const char* m, const std::string& path, HalFile& file) {
    return openFileForRead(m, path.c_str(), file);
  }
  bool openFileForWrite(const char*, const char* path, HalFile& file) {
    if (!path) return false;
    std::filesystem::path fp(resolve(path));
    std::error_code ec;
    std::filesystem::create_directories(fp.parent_path(), ec);
    return file.open(fp.string().c_str(), "wb");
  }
  bool openFileForWrite(const char* m, const std::string& path, HalFile& file) {
    return openFileForWrite(m, path.c_str(), file);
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

inline uint32_t millis() { return 0; }
inline void delay(uint32_t) {}
