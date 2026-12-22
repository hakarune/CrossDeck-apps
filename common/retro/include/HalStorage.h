#pragma once

// CrossRetro's card access over the runtime's file calls. Paths under
// /.crosspoint/, where CrossRetro keeps its saves, go to the app's own folder.
// A file open for writing is gathered in memory and written whole when it is
// closed. GPL-3.0-or-later.
#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

using String = std::string;

class HalFile {
 public:
  HalFile() = default;
  ~HalFile() { close(); }
  HalFile(HalFile&& other) noexcept { *this = static_cast<HalFile&&>(other); }
  HalFile& operator=(HalFile&& other) noexcept;
  HalFile(const HalFile&) = delete;
  HalFile& operator=(const HalFile&) = delete;

  int read(void* buf, size_t count);
  int read();
  size_t write(const void* buf, size_t count);
  size_t write(uint8_t b) { return write(&b, 1); }
  size_t size();
  size_t fileSize() { return size(); }
  size_t position() const { return pos_; }
  int available();
  bool seek(size_t pos);
  bool seekSet(size_t pos) { return seek(pos); }
  bool seekCur(int64_t offset) { return seek(static_cast<size_t>(static_cast<int64_t>(pos_) + offset)); }
  void flush() {}
  bool close();
  bool isOpen() const { return mode_ != Mode::Closed; }
  explicit operator bool() const { return isOpen(); }

 private:
  friend class HalStorage;
  enum class Mode : uint8_t { Closed, Read, Write };
  std::string path_;
  std::string out_;
  Mode mode_ = Mode::Closed;
  size_t pos_ = 0;
  int64_t size_ = -1;
};

class HalStorage {
 public:
  bool ready() const { return true; }
  bool exists(const char* path);
  bool remove(const char* path);
  bool rename(const char* from, const char* to);
  bool replaceFile(const char* from, const char* to) { return rename(from, to); }
  bool mkdir(const char*, bool = true) { return true; }
  bool ensureDirectoryExists(const char*) { return true; }
  bool openFileForRead(const char*, const char* path, HalFile& file);
  bool openFileForRead(const char* m, const std::string& path, HalFile& f) { return openFileForRead(m, path.c_str(), f); }
  bool openFileForWrite(const char*, const char* path, HalFile& file);
  bool openFileForWrite(const char* m, const std::string& path, HalFile& f) {
    return openFileForWrite(m, path.c_str(), f);
  }
  bool readFileToString(const char*, const std::string& path, size_t cap, std::string& out);
  // Reads up to cap - 1 bytes and ends them with a NUL; returns how many.
  size_t readFileToBuffer(const char* path, char* buffer, size_t cap);
  bool writeFile(const char* path, const std::string& content);
  // Without the copy an open file makes.
  bool writeFile(const char* path, const uint8_t* data, size_t size);
  // The names in a folder; a folder's own name ends in '/'.
  std::vector<std::string> names(const char* path);

  static std::string mapped(const char* path);
};

extern HalStorage Storage;
