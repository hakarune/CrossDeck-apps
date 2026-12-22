#pragma once

// A file on the card that Study reads and changes in place. The runtime opens
// it for each call, so what write() returns true for is on the card.
// GPL-3.0-or-later.
#include <HalStorage.h>
#include <deck.h>

#include <string>

#include "StudyDeck.h"

namespace study {

class CardFile final : public WritableByteSource {
 public:
  bool open(const std::string& path, const bool create = false) {
    close();
    HalFile file;
    if (Storage.openFileForRead("STUDY", path.c_str(), file)) {
      size_ = static_cast<uint32_t>(file.size());
    } else if (!create || dsn_fs_write_at(path.c_str(), static_cast<uint32_t>(path.size()), 0, "", 0) < 0) {
      return false;
    }
    path_ = path;
    return true;
  }
  void close() {
    path_.clear();
    size_ = 0;
  }
  bool isOpen() const { return !path_.empty(); }

  bool read(const uint32_t offset, void* dst, const uint32_t length) override {
    if (!isOpen() || offset > size_ || length > size_ - offset) return false;
    uint32_t done = 0;
    while (done < length) {
      const int n = dsn_fs_read_at(path_.c_str(), static_cast<uint32_t>(path_.size()), offset + done,
                                   static_cast<uint8_t*>(dst) + done, length - done);
      if (n <= 0) return false;
      done += static_cast<uint32_t>(n);
    }
    return true;
  }
  // At the end it appends.
  bool write(const uint32_t offset, const void* src, const uint32_t length) override {
    if (!isOpen() || offset > size_) return false;
    if (dsn_fs_write_at(path_.c_str(), static_cast<uint32_t>(path_.size()), offset, src, length) !=
        static_cast<int>(length)) {
      return false;
    }
    if (offset + length > size_) size_ = offset + length;
    return true;
  }
  bool flush() override { return true; }
  uint32_t size() const override { return size_; }

 private:
  std::string path_;
  uint32_t size_ = 0;
};

}  // namespace study
