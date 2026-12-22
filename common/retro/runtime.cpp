// Start-up, heap, formatted text, storage, drawing and the main loop of the
// apps that keep CrossRetro's screens. See README.md here. GPL-3.0-or-later.
#include <Arduino.h>
#include <FreeInkUIGfxRenderer.h>
#include <HalStorage.h>
#include <Retro.h>
#include <esp_random.h>
#include <pthread.h>
#include <reent.h>
#include <stdarg.h>

#include "deckpp.h"
#include "src/activities/Activity.h"

namespace fui = freeink::ui;

// ---- Heap --------------------------------------------------------------------

extern "C" char _end[];
extern "C" char __heap_end[];

namespace {

// First fit, neighbours joined when freed.
struct Block {
  uint32_t size;  // bytes after this header; bit 0 set while in use
  uint32_t before;
};
constexpr uint32_t kHead = 8;
Block* heapFirst = nullptr;

Block* after(Block* b) {
  char* p = reinterpret_cast<char*>(b) + kHead + (b->size & ~1u);
  return p < __heap_end ? reinterpret_cast<Block*>(p) : nullptr;
}

void heapStart() {
  heapFirst = reinterpret_cast<Block*>(_end);
  heapFirst->size = static_cast<uint32_t>(__heap_end - _end) - kHead;
  heapFirst->size &= ~7u;
  heapFirst->before = 0;
}

void split(Block* b, const uint32_t want) {
  const uint32_t have = b->size & ~1u;
  if (have < want + kHead + 16) return;
  Block* rest = reinterpret_cast<Block*>(reinterpret_cast<char*>(b) + kHead + want);
  rest->size = have - want - kHead;
  rest->before = want + kHead;
  if (Block* next = after(rest)) next->before = rest->size + kHead;
  b->size = want | (b->size & 1u);
}

}  // namespace

extern "C" {

void* malloc(size_t n) {
  if (heapFirst == nullptr) heapStart();
  const uint32_t want = (static_cast<uint32_t>(n) + 7u) & ~7u;
  if (want < n) return nullptr;
  for (Block* b = heapFirst; b != nullptr; b = after(b)) {
    if ((b->size & 1u) || b->size < want) continue;
    split(b, want ? want : 8);
    b->size |= 1u;
    return reinterpret_cast<char*>(b) + kHead;
  }
  return nullptr;
}

void free(void* p) {
  if (p == nullptr) return;
  Block* b = reinterpret_cast<Block*>(static_cast<char*>(p) - kHead);
  b->size &= ~1u;
  if (Block* next = after(b); next != nullptr && !(next->size & 1u)) {
    b->size += next->size + kHead;
    if (Block* third = after(b)) third->before = b->size + kHead;
  }
  if (b->before != 0) {
    Block* prev = reinterpret_cast<Block*>(reinterpret_cast<char*>(b) - b->before);
    if (!(prev->size & 1u)) {
      prev->size += b->size + kHead;
      if (Block* third = after(prev)) third->before = prev->size + kHead;
    }
  }
}

void* calloc(size_t n, size_t size) {
  const uint64_t bytes = static_cast<uint64_t>(n) * size;
  if (bytes > 0x7FFFFFFF) return nullptr;
  void* p = malloc(static_cast<size_t>(bytes));
  if (p != nullptr) memset(p, 0, static_cast<size_t>(bytes));
  return p;
}

void* realloc(void* p, size_t n) {
  if (p == nullptr) return malloc(n);
  const size_t have = reinterpret_cast<Block*>(static_cast<char*>(p) - kHead)->size & ~1u;
  if (n <= have) return p;
  void* q = malloc(n);
  if (q == nullptr) return nullptr;
  memcpy(q, p, have);
  free(p);
  return q;
}

[[noreturn]] void abort() {
  static const char text[] = "out of memory or a failed check";
  dsn_panic(text, sizeof text - 1);
  dsn_exit(1);
}

// One thread: the library's locks have nothing to do.
int pthread_mutex_init(pthread_mutex_t*, const pthread_mutexattr_t*) { return 0; }
int pthread_mutex_destroy(pthread_mutex_t*) { return 0; }
int pthread_mutex_lock(pthread_mutex_t*) { return 0; }
int pthread_mutex_unlock(pthread_mutex_t*) { return 0; }
void* pthread_getspecific(pthread_key_t) { return nullptr; }
int pthread_setspecific(pthread_key_t, const void*) { return 0; }

// Where the C library keeps errno.
struct _reent* __getreent() {
  static struct _reent state;
  return &state;
}

void* __dso_handle = nullptr;
int __cxa_atexit(void (*)(void*), void*, void*) { return 0; }
void __cxa_pure_virtual() { abort(); }

// ---- Formatted text ----------------------------------------------------------

int vsnprintf(char* out, size_t cap, const char* f, va_list args) {
  size_t n = 0;
  const auto put = [&](const char c) {
    if (n + 1 < cap) out[n] = c;
    ++n;
  };
  for (; *f != '\0'; ++f) {
    if (*f != '%') {
      put(*f);
      continue;
    }
    ++f;
    bool left = false, zero = false, plus = false, space = false;
    for (;; ++f) {
      if (*f == '-') left = true;
      else if (*f == '0') zero = true;
      else if (*f == '+') plus = true;
      else if (*f == ' ') space = true;
      else if (*f != '#') break;
    }
    int width = 0, precision = -1;
    if (*f == '*') {
      width = va_arg(args, int);
      if (width < 0) left = true, width = -width;
      ++f;
    } else {
      while (*f >= '0' && *f <= '9') width = width * 10 + (*f++ - '0');
    }
    if (*f == '.') {
      ++f;
      precision = 0;
      if (*f == '*') {
        precision = va_arg(args, int);
        ++f;
      } else {
        while (*f >= '0' && *f <= '9') precision = precision * 10 + (*f++ - '0');
      }
    }
    int longs = 0;
    for (;; ++f) {
      if (*f == 'l') ++longs;
      else if (*f == 'j') longs = 2;
      else if (*f != 'h' && *f != 'z' && *f != 't') break;
    }
    char digits[32];
    const char* text = digits;
    int len = 0;
    char sign = 0;
    bool number = false;
    switch (*f) {
      case 'c':
        digits[0] = static_cast<char>(va_arg(args, int));
        len = 1;
        break;
      case 's':
        text = va_arg(args, const char*);
        if (text == nullptr) text = "(null)";
        while ((precision < 0 || len < precision) && text[len] != '\0') ++len;
        break;
      case 'd': case 'i': case 'u': case 'x': case 'X': case 'o': case 'p': {
        number = true;
        uint64_t v;
        if (*f == 'd' || *f == 'i') {
          const int64_t s = longs > 1 ? va_arg(args, int64_t) : va_arg(args, int);
          if (s < 0) sign = '-';
          else if (plus) sign = '+';
          else if (space) sign = ' ';
          v = s < 0 ? 0 - static_cast<uint64_t>(s) : static_cast<uint64_t>(s);
        } else {
          v = longs > 1 ? va_arg(args, uint64_t) : va_arg(args, unsigned);
        }
        const unsigned base = *f == 'x' || *f == 'X' || *f == 'p' ? 16 : *f == 'o' ? 8 : 10;
        const char ten = *f == 'X' ? 'A' : 'a';
        char* end = digits + sizeof digits;
        char* at = end;
        do {
          // 32-bit steps where they do: the 64-bit divide is slow.
          unsigned d;
          if (v >> 32) {
            d = static_cast<unsigned>(v % base);
            v /= base;
          } else {
            d = static_cast<uint32_t>(v) % base;
            v = static_cast<uint32_t>(v) / base;
          }
          *--at = static_cast<char>(d < 10 ? '0' + d : ten + d - 10);
        } while (v != 0);
        while (end - at < precision && at > digits) *--at = '0';
        text = at;
        len = static_cast<int>(end - at);
        break;
      }
      case 'f': {
        number = true;
        double v = va_arg(args, double);
        if (v < 0) sign = '-', v = -v;
        else if (plus) sign = '+';
        const int places = precision < 0 ? 6 : precision > 9 ? 9 : precision;
        uint32_t scale = 1;
        for (int i = 0; i < places; ++i) scale *= 10;
        uint64_t all = static_cast<uint64_t>(v * scale + 0.5);
        char* end = digits + sizeof digits;
        char* at = end;
        for (int i = 0; i < places; ++i, all /= 10) *--at = static_cast<char>('0' + all % 10);
        if (places > 0) *--at = '.';
        do {
          *--at = static_cast<char>('0' + all % 10);
          all /= 10;
        } while (all != 0 && at > digits);
        text = at;
        len = static_cast<int>(end - at);
        precision = -1;
        break;
      }
      case '\0':
        --f;
        continue;
      default:
        put(*f);
        continue;
    }
    int pad = width - len - (sign ? 1 : 0);
    const bool zeros = zero && number && !left && precision < 0;
    if (!left && !zeros) while (pad-- > 0) put(' ');
    if (sign) put(sign);
    if (zeros) while (pad-- > 0) put('0');
    for (int i = 0; i < len; ++i) put(text[i]);
    if (left) while (pad-- > 0) put(' ');
  }
  if (cap > 0) out[n < cap ? n : cap - 1] = '\0';
  return static_cast<int>(n);
}

int snprintf(char* out, size_t cap, const char* f, ...) {
  va_list args;
  va_start(args, f);
  const int n = vsnprintf(out, cap, f, args);
  va_end(args);
  return n;
}

// What the saves read back: spaces, literal text, %d %i %u %x %c %s %n with a
// width, h or l.
int vsscanf(const char* in, const char* f, va_list args) {
  const char* const start = in;
  int found = 0;
  const auto blank = [](const char c) { return c == ' ' || (c >= '\t' && c <= '\r'); };
  for (; *f != '\0'; ++f) {
    if (blank(*f)) {
      while (blank(*in)) ++in;
      continue;
    }
    if (*f != '%') {
      if (*in != *f) return found;
      ++in;
      continue;
    }
    ++f;
    const bool drop = *f == '*';
    if (drop) ++f;
    int width = 0;
    while (*f >= '0' && *f <= '9') width = width * 10 + (*f++ - '0');
    int size = 0;
    for (;; ++f) {
      if (*f == 'l') ++size;
      else if (*f == 'h') --size;
      else break;
    }
    if (*f == 'n') {
      *va_arg(args, int*) = static_cast<int>(in - start);
      continue;
    }
    if (*f == 'c') {
      if (*in == '\0') return found > 0 ? found : -1;
      if (!drop) *va_arg(args, char*) = *in, ++found;
      ++in;
      continue;
    }
    while (blank(*in)) ++in;
    if (*in == '\0') return found > 0 ? found : -1;
    if (width == 0) width = 0x7FFFFFFF;
    if (*f == 's') {
      char* out = drop ? nullptr : va_arg(args, char*);
      for (; *in != '\0' && !blank(*in) && width-- > 0; ++in) {
        if (out) *out++ = *in;
      }
      if (out) *out = '\0', ++found;
      continue;
    }
    bool minus = false;
    if (*in == '-' || *in == '+') minus = *in++ == '-', --width;
    const unsigned base = *f == 'x' || *f == 'X' ? 16 : 10;
    uint64_t v = 0;
    int digits = 0;
    for (; width-- > 0; ++in, ++digits) {
      const char c = *in;
      const unsigned d = c >= '0' && c <= '9'                 ? static_cast<unsigned>(c - '0')
                         : base == 16 && c >= 'a' && c <= 'f' ? static_cast<unsigned>(c - 'a' + 10)
                         : base == 16 && c >= 'A' && c <= 'F' ? static_cast<unsigned>(c - 'A' + 10)
                                                              : 99u;
      if (d >= base) break;
      v = v * base + d;
    }
    if (digits == 0) return found;
    if (minus) v = 0 - v;
    if (drop) continue;
    ++found;
    if (size >= 2) *va_arg(args, uint64_t*) = v;
    else if (size >= 0) *va_arg(args, uint32_t*) = static_cast<uint32_t>(v);
    else if (size == -1) *va_arg(args, uint16_t*) = static_cast<uint16_t>(v);
    else *va_arg(args, uint8_t*) = static_cast<uint8_t>(v);
  }
  return found;
}

int sscanf(const char* in, const char* f, ...) {
  va_list args;
  va_start(args, f);
  const int n = vsscanf(in, f, args);
  va_end(args);
  return n;
}

}  // extern "C"

void* operator new(const size_t n) {
  void* p = malloc(n);
  if (p == nullptr) abort();
  return p;
}
void* operator new[](const size_t n) { return operator new(n); }
void* operator new(const size_t n, const std::nothrow_t&) noexcept { return malloc(n); }
void* operator new[](const size_t n, const std::nothrow_t&) noexcept { return malloc(n); }
void operator delete(void* p) noexcept { free(p); }
void operator delete[](void* p) noexcept { free(p); }
void operator delete(void* p, size_t) noexcept { free(p); }
void operator delete[](void* p, size_t) noexcept { free(p); }

namespace std {
const nothrow_t nothrow{};
void __throw_length_error(const char*) { abort(); }
void __throw_logic_error(const char*) { abort(); }
void __throw_out_of_range_fmt(const char*, ...) { abort(); }
void __throw_out_of_range(const char*) { abort(); }
void __throw_bad_alloc() { abort(); }
void __throw_bad_array_new_length() { abort(); }
void __throw_bad_function_call() { abort(); }
}  // namespace std

// ---- Time and chance ---------------------------------------------------------

namespace {
unsigned long now = 0;
}
unsigned long millis() { return now; }
void delay(const unsigned long ms) { now += ms; }
uint32_t esp_random() { return dsn_random(); }
void esp_fill_random(void* buf, const size_t len) { dsn_random_bytes(buf, static_cast<uint32_t>(len)); }

// ---- Storage -----------------------------------------------------------------

HalStorage Storage;

std::string HalStorage::mapped(const char* path) {
  static const char kPrivate[] = "/.crosspoint/";
  if (strncmp(path, kPrivate, sizeof kPrivate - 1) != 0) return path;
  char dir[160];
  const int n = dsn_fs_app_dir(dir, sizeof dir);
  std::string out(dir, n > 0 ? static_cast<size_t>(n) : 0);
  if (out.empty() || out.back() != '/') out += '/';
  return out + (path + sizeof kPrivate - 1);
}

bool HalStorage::exists(const char* path) {
  const std::string p = mapped(path);
  char one;
  return dsn_fs_read_at(p.c_str(), static_cast<uint32_t>(p.size()), 0, &one, 1) >= 0;
}

bool HalStorage::remove(const char* path) {
  const std::string p = mapped(path);
  return dsn_fs_delete(p.c_str(), static_cast<uint32_t>(p.size())) == 0;
}

bool HalStorage::rename(const char* from, const char* to) {
  std::string all;
  if (!readFileToString("", from, 1u << 20, all) || !writeFile(to, all)) return false;
  remove(from);
  return true;
}

bool HalStorage::openFileForRead(const char*, const char* path, HalFile& file) {
  file.close();
  if (!exists(path)) return false;
  file.path_ = mapped(path);
  file.mode_ = HalFile::Mode::Read;
  file.pos_ = 0;
  file.size_ = -1;
  return true;
}

bool HalStorage::openFileForWrite(const char*, const char* path, HalFile& file) {
  file.close();
  file.path_ = mapped(path);
  file.out_.clear();
  file.mode_ = HalFile::Mode::Write;
  file.pos_ = 0;
  return true;
}

bool HalStorage::readFileToString(const char*, const std::string& path, const size_t cap, std::string& out) {
  HalFile f;
  if (!openFileForRead("", path.c_str(), f)) return false;
  const size_t n = f.size();
  if (n > cap) return false;
  out.resize(n);
  return n == 0 || f.read(&out[0], n) == static_cast<int>(n);
}

size_t HalStorage::readFileToBuffer(const char* path, char* buffer, const size_t cap) {
  HalFile f;
  if (cap == 0 || !openFileForRead("", path, f)) return 0;
  const int n = f.read(buffer, cap - 1);
  buffer[n > 0 ? n : 0] = '\0';
  return n > 0 ? static_cast<size_t>(n) : 0;
}

bool HalStorage::writeFile(const char* path, const std::string& content) {
  const std::string p = mapped(path);
  return dsn_fs_write(p.c_str(), static_cast<uint32_t>(p.size()), content.data(),
                      static_cast<uint32_t>(content.size())) == static_cast<int>(content.size());
}

bool HalStorage::writeFile(const char* path, const uint8_t* data, const size_t size) {
  const std::string p = mapped(path);
  return dsn_fs_write(p.c_str(), static_cast<uint32_t>(p.size()), data, static_cast<uint32_t>(size)) ==
         static_cast<int>(size);
}

std::vector<std::string> HalStorage::names(const char* path) {
  std::vector<std::string> out;
  const std::string p = mapped(path);
  for (size_t cap = 4096; cap <= 65536; cap *= 4) {
    std::string all(cap, '\0');
    const int n = dsn_fs_list(p.c_str(), static_cast<uint32_t>(p.size()), &all[0], static_cast<uint32_t>(cap));
    if (n == DSN_ERR_TOO_BIG) continue;
    if (n <= 0) return out;
    size_t at = 0;
    while (at < static_cast<size_t>(n)) {
      size_t end = all.find('\n', at);
      if (end == std::string::npos || end > static_cast<size_t>(n)) end = static_cast<size_t>(n);
      if (end > at) out.push_back(all.substr(at, end - at));
      at = end + 1;
    }
    return out;
  }
  return out;
}

HalFile& HalFile::operator=(HalFile&& other) noexcept {
  if (this != &other) {
    close();
    path_.swap(other.path_);
    out_.swap(other.out_);
    mode_ = other.mode_;
    pos_ = other.pos_;
    size_ = other.size_;
    other.mode_ = Mode::Closed;
  }
  return *this;
}

int HalFile::read(void* buf, const size_t count) {
  if (mode_ != Mode::Read) return -1;
  size_t done = 0;
  while (done < count) {
    const int n = dsn_fs_read_at(path_.c_str(), static_cast<uint32_t>(path_.size()), static_cast<uint32_t>(pos_),
                                 static_cast<char*>(buf) + done, static_cast<uint32_t>(count - done));
    if (n < 0) return done > 0 ? static_cast<int>(done) : -1;
    if (n == 0) break;
    done += static_cast<size_t>(n);
    pos_ += static_cast<size_t>(n);
  }
  return static_cast<int>(done);
}

int HalFile::read() {
  uint8_t b;
  return read(&b, 1) == 1 ? b : -1;
}

size_t HalFile::write(const void* buf, const size_t count) {
  if (mode_ != Mode::Write) return 0;
  if (pos_ < out_.size()) {
    if (pos_ + count > out_.size()) out_.resize(pos_ + count);
    memcpy(&out_[pos_], buf, count);
  } else {
    out_.append(static_cast<const char*>(buf), count);
  }
  pos_ += count;
  return count;
}

// The runtime has no call for a file's length: find it by reading a byte at
// doubling places, then halving between the last hit and the first miss.
size_t HalFile::size() {
  if (mode_ == Mode::Write) return out_.size();
  if (mode_ == Mode::Closed) return 0;
  if (size_ < 0) {
    const auto has = [&](const uint32_t at) {
      char one;
      return dsn_fs_read_at(path_.c_str(), static_cast<uint32_t>(path_.size()), at, &one, 1) == 1;
    };
    uint32_t low = 0, high = 1;
    if (!has(0)) {
      size_ = 0;
    } else {
      while (high < 0x40000000u && has(high)) low = high, high *= 2;
      while (high - low > 1) {
        const uint32_t mid = low + (high - low) / 2;
        if (has(mid)) low = mid;
        else high = mid;
      }
      size_ = high;
    }
  }
  return static_cast<size_t>(size_);
}

int HalFile::available() {
  const size_t n = size();
  return n > pos_ ? static_cast<int>(n - pos_) : 0;
}

bool HalFile::seek(const size_t pos) {
  if (mode_ == Mode::Closed) return false;
  pos_ = pos;
  return true;
}

bool HalFile::close() {
  if (mode_ == Mode::Closed) return false;
  bool ok = true;
  if (mode_ == Mode::Write) {
    ok = dsn_fs_write(path_.c_str(), static_cast<uint32_t>(path_.size()), out_.data(),
                      static_cast<uint32_t>(out_.size())) == static_cast<int>(out_.size());
  }
  mode_ = Mode::Closed;
  std::string().swap(out_);
  return ok;
}

// ---- Drawing -----------------------------------------------------------------

uint8_t retroFont(const int id) {
  switch (id) {
    case 1: case 5: case 12: case 13:
      return DSN_FONT_TITLE;
    case 3: case 6: case 9: case 10: case 11:
      return DSN_FONT_SMALL;
    default:
      return DSN_FONT_BODY;
  }
}

namespace {

uint8_t inkOf(const fui::Paint& p) {
  switch (p.color) {
    case fui::Color::White: return DSN_COLOR_WHITE;
    case fui::Color::LightGray: return DSN_COLOR_LIGHT_GRAY;
    case fui::Color::DarkGray: return DSN_COLOR_DARK_GRAY;
    default: return DSN_COLOR_BLACK;
  }
}

uint8_t grey(const Color c) {
  return c == White || c == Clear ? DSN_COLOR_WHITE
         : c == LightGray         ? DSN_COLOR_LIGHT_GRAY
         : c == DarkGray          ? DSN_COLOR_DARK_GRAY
                                  : DSN_COLOR_BLACK;
}

ui::Rect to(const fui::Rect& r) { return ui::Rect{r.x, r.y, r.width, r.height}; }

void round(const ui::Rect& r, const uint8_t color, int radius, const uint8_t corners = 15) {
  const int most = (r.w < r.h ? r.w : r.h) / 2;
  if (radius > most) radius = most;
  if (radius <= 0) return ui::fill(r, color);
  dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                 static_cast<int16_t>(r.h), color, static_cast<uint8_t>(radius), corners);
}

}  // namespace

namespace freeink {
namespace ui {

Size GfxRendererTarget::measureText(const FontId font, const char* text, const TextStyle style) const {
  Size out;
  if (text == nullptr) return out;
  out.width = static_cast<int16_t>(
      ::ui::textWidth(text, ::ui::len(text), slot(font), style.bold ? DSN_TEXT_BOLD : 0));
  out.height = lineHeight(font);
  return out;
}

int16_t GfxRendererTarget::lineHeight(const FontId font) const {
  return static_cast<int16_t>(dsn_line_height(slot(font)));
}

#ifdef RETRO_CLIP
bool GfxRendererTarget::setClipRect(const Rect r) {
  clip_ = r;
  dsn_set_clip(r.x, r.y, r.width, r.height);
  return true;
}
#endif

void GfxRendererTarget::fill(const Rect r, const Paint paint, const uint8_t radius, const uint8_t corners) {
  if (paint.kind == PaintKind::None || r.empty() || paint.color == Color::Transparent) return;
  round(to(r), inkOf(paint), radius, corners);
}

void GfxRendererTarget::stroke(const Rect r, const Paint paint, const uint8_t width, const uint8_t radius,
                               const uint8_t corners) {
  if (paint.kind == PaintKind::None || r.empty() || width == 0) return;
  const int most = (r.width < r.height ? r.width : r.height) / 2;
  dsn_stroke(r.x, r.y, r.width, r.height, inkOf(paint), width, static_cast<uint8_t>(radius > most ? most : radius),
             corners);
}

void GfxRendererTarget::line(const Point a, const Point b, const uint8_t width, const Paint paint) {
  if (paint.kind == PaintKind::None) return;
  dsn_line(a.x, a.y, b.x, b.y, width < 1 ? 1 : width > 8 ? 8 : width, inkOf(paint));
}

void GfxRendererTarget::triangle(const Point a, const Point b, const Point c, const Paint paint) {
  if (paint.kind == PaintKind::None) return;
  dsn_triangle(a.x, a.y, b.x, b.y, c.x, c.y, inkOf(paint));
}

void GfxRendererTarget::text(const Rect r, const char* text, const TextStyle style) {
  if (text == nullptr || *text == '\0' || r.empty()) return;
  uint8_t flags = style.bold ? DSN_TEXT_BOLD : 0;
  if (style.inverted || style.color == Color::White) flags |= DSN_TEXT_INVERTED;
  if (style.rotation == Rotation::CW90) flags |= DSN_TEXT_ROTATE_CW;
  uint8_t lines = style.maxLines ? style.maxLines : 1;
  // The reader's small font is wider than CrossRetro's: a label too long for
  // its button takes a second line where there is height for one.
  if (lines == 1 && r.height >= 2 * dsn_line_height(DSN_FONT_SMALL) &&
      ::ui::textWidth(text, ::ui::len(text), DSN_FONT_SMALL, flags) > r.width) {
    lines = 2;
  }
  if ((flags & DSN_TEXT_INVERTED) == 0 || style.rotation != Rotation::None || lines > 1) {
    ::ui::text(to(r), text, slot(style.font), static_cast<uint8_t>(style.align), lines, flags);
    return;
  }
  // The firmware blacks out the whole box of white text, so the box is cut to
  // the words and the font to the height there is.
  uint8_t font = slot(style.font);
  const uint32_t length = ::ui::len(text);
  while (font > DSN_FONT_SMALL &&
         (dsn_line_height(font) > r.height || ::ui::textWidth(text, length, font, flags) > r.width)) {
    --font;
  }
  ::ui::Rect box = to(r);
  const int width = ::ui::textWidth(text, length, font, flags) + 8;
  const int height = dsn_line_height(font);
  if (width < box.w) {
    if (style.align == TextAlign::Center) box.x += (box.w - width) / 2;
    if (style.align == TextAlign::Right) box.x += box.w - width;
    box.w = width;
  }
  box.y += (box.h - height) / 2;
  box.h = height;
  ::ui::text(box, text, font, static_cast<uint8_t>(style.align), 1, flags);
}

void GfxRendererTarget::bitmap(const Rect r, const BitmapRef b, const BitmapMode mode, const Paint paint,
                               const Rotation rotation) {
  if (!b || r.empty() || paint.kind == PaintKind::None) return;
  ::ui::Rect box = to(r);
  const bool turned = rotation == Rotation::CW90 || rotation == Rotation::CCW90;
  const int bw = turned ? b.height : b.width;
  const int bh = turned ? b.width : b.height;
  bool stretch = mode == BitmapMode::Stretch;
  if (mode == BitmapMode::Contain && (bw != box.w || bh != box.h)) {
    int w = box.w;
    int h = bh * w / bw;
    if (h > box.h) h = box.h, w = bw * h / bh;
    box = ::ui::Rect{box.x + (box.w - w) / 2, box.y + (box.h - h) / 2, w, h};
    stretch = true;
  }
  const uint8_t turn = rotation == Rotation::CW90    ? 1
                       : rotation == Rotation::R180 ? 2
                       : rotation == Rotation::CCW90 ? 3
                                                     : 0;
  dsn_bitmap(static_cast<int16_t>(box.x), static_cast<int16_t>(box.y), static_cast<int16_t>(box.w),
             static_cast<int16_t>(box.h), b.data, static_cast<uint32_t>((b.width + 7) / 8 * b.height), b.width,
             b.height, b.format == BitmapFormat::Mask1 ? 0 : 1, stretch ? 1 : 0, inkOf(paint), turn);
}

}  // namespace ui
}  // namespace freeink

int GfxRenderer::getScreenWidth() const { return retro::screenWidth(); }
int GfxRenderer::getScreenHeight() const { return retro::screenHeight(); }
void GfxRenderer::clearScreen(uint8_t) const { dsn_clear(); }
int GfxRenderer::getLineHeight(const int font) const { return dsn_line_height(retroFont(font)); }
void GfxRenderer::displayBuffer(int) const { retro::present(); }
void GfxRenderer::drawPixel(const int x, const int y, const bool ink) const { fillRect(x, y, 1, 1, ink); }
void GfxRenderer::drawLine(const int x1, const int y1, const int x2, const int y2, const int w, const bool ink) const {
  dsn_line(static_cast<int16_t>(x1), static_cast<int16_t>(y1), static_cast<int16_t>(x2), static_cast<int16_t>(y2),
           static_cast<uint8_t>(w), ink ? DSN_COLOR_BLACK : DSN_COLOR_WHITE);
}
void GfxRenderer::drawRect(const int x, const int y, const int w, const int h, const int lw, const bool ink) const {
  ui::frame(ui::Rect{x, y, w, h}, ink ? DSN_COLOR_BLACK : DSN_COLOR_WHITE, static_cast<uint8_t>(lw), 0);
}
void GfxRenderer::drawRoundedRect(const int x, const int y, const int w, const int h, const int lw, const int radius,
                                  const bool ink) const {
  ui::frame(ui::Rect{x, y, w, h}, ink ? DSN_COLOR_BLACK : DSN_COLOR_WHITE, static_cast<uint8_t>(lw),
            static_cast<uint8_t>(radius));
}
void GfxRenderer::fillRect(const int x, const int y, const int w, const int h, const bool ink) const {
  ui::fill(ui::Rect{x, y, w, h}, ink ? DSN_COLOR_BLACK : DSN_COLOR_WHITE);
}
void GfxRenderer::fillRectDither(const int x, const int y, const int w, const int h, const Color c) const {
  ui::fill(ui::Rect{x, y, w, h}, grey(c));
}
void GfxRenderer::fillRoundedRect(const int x, const int y, const int w, const int h, const int r,
                                  const Color c) const {
  round(ui::Rect{x, y, w, h}, grey(c), r);
}
int GfxRenderer::getTextWidth(const int font, const char* text, const EpdFontFamily::Style style) const {
  return ui::textWidth(text, ui::len(text), retroFont(font), style & 1 ? DSN_TEXT_BOLD : 0);
}
void GfxRenderer::drawText(const int font, const int x, const int y, const char* text, const bool ink,
                           const EpdFontFamily::Style style) const {
  const int lh = getLineHeight(font);
  dsn_text_box(static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(getTextWidth(font, text, style) + 2),
               static_cast<int16_t>(lh), text, ui::len(text), retroFont(font), DSN_ALIGN_LEFT, 1,
               static_cast<uint8_t>((style & 1 ? DSN_TEXT_BOLD : 0) | (ink ? 0 : DSN_TEXT_INVERTED)));
}
void GfxRenderer::drawCenteredText(const int font, const int y, const char* text, const bool ink,
                                   const EpdFontFamily::Style style) const {
  drawText(font, (getScreenWidth() - getTextWidth(font, text, style)) / 2, y, text, ink, style);
}
std::string GfxRenderer::truncatedText(const int font, const char* text, const int width,
                                       const EpdFontFamily::Style style) const {
  std::string s(text);
  if (getTextWidth(font, text, style) <= width) return s;
  while (!s.empty() && getTextWidth(font, (s + "...").c_str(), style) > width) {
    while (!s.empty() && (static_cast<uint8_t>(s.back()) & 0xC0) == 0x80) s.pop_back();
    if (!s.empty()) s.pop_back();
  }
  return s + "...";
}
std::vector<std::string> GfxRenderer::wrappedText(const int font, const char* text, const int width, const int lines,
                                                  const EpdFontFamily::Style style) const {
  std::vector<std::string> out;
  std::string line;
  const char* p = text;
  while (*p != '\0') {
    const char* end = p;
    while (*end != '\0' && *end != ' ' && *end != '\n') ++end;
    const std::string word(p, static_cast<size_t>(end - p));
    const std::string joined = line.empty() ? word : line + " " + word;
    if (!line.empty() && getTextWidth(font, joined.c_str(), style) > width) {
      if (static_cast<int>(out.size()) + 1 >= lines) {
        out.push_back(truncatedText(font, (line + " " + p).c_str(), width, style));
        return out;
      }
      out.push_back(line);
      line = word;
    } else {
      line = joined;
    }
    if (*end == '\n') {
      out.push_back(line);
      line.clear();
      if (static_cast<int>(out.size()) >= lines) return out;
    }
    p = *end == '\0' ? end : end + 1;
  }
  if (!line.empty()) out.push_back(truncatedText(font, line.c_str(), width, style));
  return out;
}

// ---- Input -------------------------------------------------------------------

bool MappedInputManager::hasTouch() const { return retro::hasTouch(); }
void MappedInputManager::clear() {
  tapped_ = longPress_ = false;
  event_ = 0;
}
void MappedInputManager::tap(const int x, const int y, const bool held) {
  tapped_ = true;
  longPress_ = held;
  x_ = x;
  y_ = y;
}
void MappedInputManager::key(const uint32_t event) { event_ = event; }
bool MappedInputManager::wasScreenTapped(int& x, int& y) const {
  if (!tapped_) return false;
  x = x_;
  y = y_;
  return true;
}
bool MappedInputManager::wasReleased(const Button b) const {
  const uint32_t type = DSN_EV_TYPE(event_);
  const bool across = (event_ & DSN_EV_HORIZONTAL) != 0;
  switch (b) {
    case Button::Back: return type == DSN_EV_BACK;
    case Button::Confirm: return type == DSN_EV_CONFIRM;
    case Button::Up: case Button::ScreenUp: return type == DSN_EV_PREV && !across;
    case Button::Down: case Button::ScreenDown: return type == DSN_EV_NEXT && !across;
    case Button::Left: case Button::ScreenLeft: return type == DSN_EV_PREV && across;
    case Button::Right: case Button::ScreenRight: return type == DSN_EV_NEXT && across;
    case Button::PageBack: case Button::NavPrevious: return type == DSN_EV_PREV;
    case Button::PageForward: case Button::NavNext: return type == DSN_EV_NEXT;
    default: return false;
  }
}
MappedInputManager::SwipeDir MappedInputManager::wasSwipe(int* x, int* y) const {
  if (x) *x = retro::screenWidth() / 2;
  if (y) *y = retro::screenHeight() / 2;
  switch (DSN_EV_TYPE(event_)) {
    case DSN_EV_SWIPE_UP: return SwipeDir::Up;
    case DSN_EV_SWIPE_DOWN: return SwipeDir::Down;
    case DSN_EV_SWIPE_LEFT: return SwipeDir::Left;
    case DSN_EV_SWIPE_RIGHT: return SwipeDir::Right;
    default: return SwipeDir::None;
  }
}

// ---- The main loop and the button frame --------------------------------------

namespace retro {
namespace {

bool updateAsked = false;
bool left = false;
bool ownsKeys = false;
const char* labels = nullptr;

const void* table = nullptr;
TargetData tableData = nullptr;
TargetCount tableCount = nullptr;

constexpr int kMaxSpots = 384;
struct Small {
  int16_t x, y, w, h;
};
Small spots[kMaxSpots];
int spotCount = 0;

// Where the frame is: the middle of the place it was last on.
int focusX = -1;
int focusY = -1;
bool framed = false;

DsnDevice device;

// The back arrow at the left of the header band: a tap there is the Back key,
// and the frame does not stop on it, since the reader has that key.
bool isBackArrow(const fui::Rect& r) { return r.x < 24 && r.width < 100 && r.bottom() < 84; }

bool backArrowAt(const int x, const int y) {
  if (table == nullptr) return false;
  const fui::Interaction* d = tableData(table);
  for (int i = tableCount(table) - 1; i >= 0; --i) {
    if (isBackArrow(d[i].rect) && x < d[i].rect.right() + 12 && y < d[i].rect.bottom() + 6) return true;
  }
  return false;
}

int stops(Small* out, const int cap) {
  int n = 0;
  if (table == nullptr) return 0;
  const fui::Interaction* d = tableData(table);
  const int count = tableCount(table);
  for (int i = 0; i < count && n < cap; ++i) {
    const fui::Rect& r = d[i].rect;
    if (isBackArrow(r)) continue;
    // A picture that does what a button beside it does needs no stop of its own.
    bool twin = false;
    for (int k = 0; k < count && !twin; ++k) {
      twin = k != i && d[k].action == d[i].action && d[k].value == d[i].value &&
             d[k].rect.width * d[k].rect.height < r.width * r.height;
    }
    if (twin) continue;
    bool divided = false;
    for (int k = 0; k < spotCount && !divided; ++k) {
      divided = r.contains(static_cast<int16_t>(spots[k].x + spots[k].w / 2),
                           static_cast<int16_t>(spots[k].y + spots[k].h / 2)) &&
                spots[k].w * 2 < r.width;
    }
    if (!divided) out[n++] = Small{r.x, r.y, r.width, r.height};
  }
  return n;
}

Small stopAt[64 + kMaxSpots];
int stopCount = 0;

int gather() {
  stopCount = stops(stopAt, 64);
  for (int i = 0; i < spotCount; ++i) stopAt[stopCount++] = spots[i];
  return stopCount;
}

int nearest(const int x, const int y) {
  int best = -1;
  int bestDistance = 0;
  for (int i = 0; i < stopCount; ++i) {
    const int dx = stopAt[i].x + stopAt[i].w / 2 - x;
    const int dy = stopAt[i].y + stopAt[i].h / 2 - y;
    const int d = dx * dx + dy * dy;
    if (best < 0 || d < bestDistance) best = i, bestDistance = d;
  }
  return best;
}

// Up and Down go to the nearest place on another row, Left and Right along the
// row, and either wraps through the rest in reading order.
void moveFocus(const bool forward, const bool across) {
  if (gather() == 0) return;
  const int from = nearest(focusX, focusY);
  const Small& a = stopAt[from];
  const int ax = a.x + a.w / 2;
  const int ay = a.y + a.h / 2;
  int best = -1;
  int bestScore = 0;
  for (int i = 0; i < stopCount; ++i) {
    if (i == from) continue;
    const Small& b = stopAt[i];
    const int bx = b.x + b.w / 2;
    const int by = b.y + b.h / 2;
    const int along = (across ? bx - ax : by - ay) * (forward ? 1 : -1);
    int side = across ? by - ay : bx - ax;
    if (side < 0) side = -side;
    const int reach = (a.h + b.h) / 4;
    if (along <= 0 || (across && side >= reach) || (!across && along < reach)) continue;
    const int score = along * (across ? 1 : 3) + side;
    if (best < 0 || score < bestScore) best = i, bestScore = score;
  }
  if (best < 0) {
    // Nothing further that way: the next or previous place in reading order.
    const auto order = [&](const int i) {
      return static_cast<int64_t>(stopAt[i].y + stopAt[i].h / 2) * 4096 + stopAt[i].x + stopAt[i].w / 2;
    };
    const int64_t here = order(from);
    int wrap = -1;
    for (int i = 0; i < stopCount; ++i) {
      if (i == from) continue;
      const int64_t o = order(i);
      const bool beyond = forward ? o > here : o < here;
      if (beyond && (best < 0 || (forward ? o < order(best) : o > order(best)))) best = i;
      if (wrap < 0 || (forward ? o < order(wrap) : o > order(wrap))) wrap = i;
    }
    if (best < 0) best = wrap;
  }
  if (best < 0) return;
  focusX = stopAt[best].x + stopAt[best].w / 2;
  focusY = stopAt[best].y + stopAt[best].h / 2;
}

}  // namespace

void setTargets(const void* t, const TargetData data, const TargetCount count) {
  table = t;
  tableData = data;
  tableCount = count;
  spotCount = 0;
}
void spot(const fui::Rect& r) {
  if (spotCount < kMaxSpots) spots[spotCount++] = Small{r.x, r.y, r.width, r.height};
}
void grid(const fui::Rect& r, const int columns, const int rows) {
  if (hasTouch()) return;
  for (int y = 0; y < rows; ++y) {
    for (int x = 0; x < columns; ++x) {
      const int x0 = r.x + r.width * x / columns;
      const int y0 = r.y + r.height * y / rows;
      spot(fui::Rect{static_cast<int16_t>(x0), static_cast<int16_t>(y0),
                     static_cast<int16_t>(r.x + r.width * (x + 1) / columns - x0),
                     static_cast<int16_t>(r.y + r.height * (y + 1) / rows - y0)});
    }
  }
}
void focusAt(const int x, const int y) { focusX = x, focusY = y; }
void ownKeys(const bool own) { ownsKeys = own; }
void hints(const char* l) { labels = l; }
void requestUpdate() { updateAsked = true; }
void leave() { left = true; }
bool leaving() { return left; }
int screenWidth() { return device.width; }
int screenHeight() { return device.height - device.hint_height; }
bool hasTouch() { return device.has_touch != 0; }

void present() {
  framed = false;
  if (!hasTouch() && !ownsKeys && gather() > 0) {
    if (focusX < 0) focusX = stopAt[0].x + stopAt[0].w / 2, focusY = stopAt[0].y + stopAt[0].h / 2;
    const Small& s = stopAt[nearest(focusX, focusY)];
    focusX = s.x + s.w / 2;
    focusY = s.y + s.h / 2;
    // Black outside white, so it shows on a black button and on paper.
    dsn_stroke(static_cast<int16_t>(s.x + 3), static_cast<int16_t>(s.y + 3), static_cast<int16_t>(s.w - 6),
               static_cast<int16_t>(s.h - 6), DSN_COLOR_WHITE, 2, 0, 0);
    dsn_stroke(s.x, s.y, s.w, s.h, DSN_COLOR_BLACK, 4, 0, 0);
    framed = true;
  }
  if (device.hint_height > 0) ui::hints(labels != nullptr ? labels : "Back\nSelect\nPrev\nNext");
  dsn_refresh();
}

}  // namespace retro

extern "C" {
typedef void (*InitFunction)();
extern InitFunction __init_array_start[];
extern InitFunction __init_array_end[];
}

int main() {
  using namespace retro;
  for (InitFunction* f = __init_array_start; f != __init_array_end; ++f) (*f)();
  dsn_device(&device, sizeof device);

  static GfxRenderer renderer;
  static MappedInputManager input;
  std::unique_ptr<Activity> activity = retroCreate(renderer, input);
  if (!activity) abort();
  activity->onEnter();
  for (;;) {
    // Let the activity finish what it can without input: paint, then the
    // device's reply. One that never settles (a clock) is woken by the second.
    int quiet = 0;
    int turns = 0;
    for (; quiet < 2 && turns < 24 && !leaving(); ++turns) {
      if (updateAsked) {
        updateAsked = false;
        activity->render(RenderLock());
        quiet = 0;
      }
      now += 1000;
      input.clear();
      activity->loop();
      if (!updateAsked) ++quiet;
    }
    if (leaving()) break;
    const uint32_t event = quiet < 2 ? dsn_wait_event_timeout(1000) : dsn_wait_event();
    input.clear();
    const uint32_t type = DSN_EV_TYPE(event);
    const int x = static_cast<int>(DSN_EV_X(event));
    const int y = static_cast<int>(DSN_EV_Y(event));
    if (type == DSN_EV_TAP || type == DSN_EV_LONG_PRESS) {
      if (backArrowAt(x, y)) input.key(DSN_EV_BACK);
      else input.tap(x, y, type == DSN_EV_LONG_PRESS);
    } else if (framed && (type == DSN_EV_PREV || type == DSN_EV_NEXT)) {
      moveFocus(type == DSN_EV_NEXT, (event & DSN_EV_HORIZONTAL) != 0);
      requestUpdate();
      continue;
    } else if (framed && type == DSN_EV_CONFIRM) {
      input.tap(focusX, focusY, (event & DSN_EV_LONG_PRESS_FLAG) != 0);
    } else {
      input.key(event);
    }
    activity->loop();
  }
  activity->onExit();
  return 0;
}
