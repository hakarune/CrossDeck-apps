#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace questnav {
class Input {
 public:
  enum class Kind : uint8_t { Step, Section, Back, Confirm };
  struct Event {
    Kind kind;
    int16_t amount;
  };
  bool push(Kind kind, int amount = 1) {
    if (count && (kind == Kind::Step || kind == Kind::Section)) {
      auto& last = events[(first + count - 1) % capacity];
      if (last.kind == kind && ((last.amount > 0) == (amount > 0))) {
        last.amount = int16_t(std::clamp(int(last.amount) + amount, -32767, 32767));
        return true;
      }
    }
    if (count == capacity) return false;
    events[(first + count++) % capacity] = {kind, int16_t(amount)};
    return true;
  }
  bool pop(Event& event, int maxSteps = 32767) {
    if (!count) return false;
    event = events[first];
    if (event.kind == Kind::Step && std::abs(int(event.amount)) > maxSteps) {
      event.amount = int16_t(event.amount > 0 ? maxSteps : -maxSteps);
      events[first].amount -= event.amount;
    } else {
      first = (first + 1) % capacity;
      --count;
    }
    return true;
  }
  bool backPending() const { return count && events[first].kind == Kind::Back; }
  bool hasPending() const { return count != 0; }
  void clear() { first = count = 0; }
  template <typename Buttons>
  bool capture(const Buttons& input) {
    using Button = typename Buttons::Button;
    if (input.wasReleased(Button::Back)) {
      clear();
      return push(Kind::Back);
    }
    if (input.wasReleased(Button::Confirm)) return push(Kind::Confirm);
    if (input.wasReleased(Button::NavNext)) return push(Kind::Step, 1);
    if (input.wasReleased(Button::NavPrevious)) return push(Kind::Step, -1);
    return true;
  }

 private:
  static constexpr unsigned capacity = 32;
  Event events[capacity]{};
  unsigned first = 0, count = 0;
};
}  // namespace questnav
