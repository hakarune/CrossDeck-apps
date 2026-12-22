// The save: two files written in turn, so a write that is cut short leaves the
// one before it.
#include <HalStorage.h>

#include <cstring>

#include "QuestCore.h"

namespace quest {
namespace {
constexpr const char* PATHS[] = {"/.crosspoint/quest-a.bin", "/.crosspoint/quest-b.bin"};
enum class ReadStatus : uint8_t { Missing, Valid, Damaged, Newer };

// Reads one file into w.candidate.
ReadStatus read(const char* path, StoreWork& w) {
  if (!Storage.exists(path)) return ReadStatus::Missing;
  HalFile file;
  if (!Storage.openFileForRead("QUEST", path, file)) return ReadStatus::Damaged;
  const int got = file.read(w.bytes, kProfileBytes);
  if (got < 4 || std::memcmp(w.bytes, "RQU", 3) != 0) return ReadStatus::Damaged;
  if (w.bytes[3] != 'A') return ReadStatus::Newer;
  if (got != kProfileBytes) return ReadStatus::Damaged;
  uint32_t crc = 0;
  for (int n = 0; n < 4; ++n) crc |= uint32_t(w.bytes[kProfileBytes - 4 + n]) << (8 * n);
  if (crc != questreading::checksum(w.bytes, kProfileBytes - 4)) return ReadStatus::Damaged;
  if (hasNewerBalance(w.bytes)) return ReadStatus::Newer;
  return decode(w.bytes, w.candidate) ? ReadStatus::Valid : ReadStatus::Damaged;
}
}  // namespace

bool load(Profile& p, bool& writable, StoreWork& w, bool* foundProfile) {
  static constexpr Profile fresh;
  p = fresh;
  writable = true;
  w.notice = StoreNotice::None;
  bool found = false, damaged = false;
  for (const char* const path : PATHS) {
    const auto status = read(path, w);
    // A newer version's save is left alone.
    if (status == ReadStatus::Newer) {
      p = fresh;
      if (foundProfile) *foundProfile = false;
      return writable = false;
    }
    damaged |= status == ReadStatus::Damaged;
    if (status == ReadStatus::Valid && (!found || int32_t(w.candidate.sequence - p.sequence) > 0)) {
      p = w.candidate;
      found = true;
    }
  }
  if (foundProfile) *foundProfile = found;
  if (found) {
    reconcileCollection(p);
    if (damaged) w.notice = StoreNotice::Recovered;
    return true;
  }
  return writable = !damaged;
}

bool save(Profile& p, bool writable, StoreWork& w) {
  if (!writable) return false;
  w.candidate = p;
  const uint32_t sequence = ++w.candidate.sequence;
  const char* const path = PATHS[sequence & 1];
  if (read(path, w) == ReadStatus::Newer) return false;
  w.candidate = p;
  w.candidate.sequence = sequence;
  encode(w.candidate, w.bytes);
  if (!Storage.writeFile(path, w.bytes, size_t(kProfileBytes))) return false;
  if (read(path, w) != ReadStatus::Valid || w.candidate.sequence != sequence) return false;
  p.sequence = sequence;
  w.notice = StoreNotice::None;
  return true;
}
}  // namespace quest
