#pragma once

// The table of places a screen can be tapped, kept where the main loop can
// find it to move the button frame. GPL-3.0-or-later.
#include <FreeInkUI.h>
#include <PaintClock.h>
#include <Retro.h>

namespace paintclock {

template <size_t Capacity>
class RevealedInteractions {
 public:
  using Buffer = freeink::ui::InteractionBuffer<Capacity>;

  operator Buffer&() { return buffer_; }              // NOLINT(google-explicit-constructor)
  operator const Buffer&() const { return buffer_; }  // NOLINT(google-explicit-constructor)

  void beginBuild() {
    retro::setTargets(
        &buffer_, [](const void* b) { return static_cast<const Buffer*>(b)->data(); },
        [](const void* b) { return static_cast<int>(static_cast<const Buffer*>(b)->count()); });
  }
  freeink::ui::ActionEvent route(const freeink::ui::InputSnapshot& input) { return buffer_.route(input); }
  void clear() { buffer_.clear(); }
  size_t count() const { return buffer_.count(); }
  bool overflowed() const { return buffer_.overflowed(); }
  const freeink::ui::Interaction* data() const { return buffer_.data(); }
  bool routable() const { return true; }

 private:
  Buffer buffer_;
};

class SurfaceGate {
 public:
  void noteBuilt(uint32_t) {}
  bool routable(uint32_t) const { return true; }
};

inline uint32_t mixMeaning(const uint32_t a, const uint32_t v) { return a * 16777619u ^ v; }
constexpr uint32_t kMeaningSeed = 2166136261u;

}  // namespace paintclock
