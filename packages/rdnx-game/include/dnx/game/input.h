#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace dnx {

class PointerFrame {
public:
  enum class Phase { Down, Move, Up, Cancel };
  enum class Source { Mouse, Touch };
  enum class DeviceId : std::uint64_t {};
  enum class FingerId : std::uint64_t {};

  struct Id {
    Source source = Source::Mouse;
    DeviceId device{};
    FingerId finger{};

    bool operator==(const Id &) const = default;
  };

  struct Event {
    Id id;
    Phase phase = Phase::Down;
    float x = 0;
    float y = 0;
    std::uint64_t timestamp = 0;
  };

  struct Pointer {
    Id id;
    float x = 0;
    float y = 0;
  };

  bool push(Event pointerEvent);
  void restoreFrame(std::span<const Event> events,
                    std::span<const Pointer> active, std::uint64_t frameTime);
  void beginFrame() { events_.clear(); }

  void reset() {
    events_.clear();
    active_.clear();
  }

  std::span<const Event> events() const { return events_; }
  std::span<const Pointer> active() const { return active_; }

  bool pressedInside(float x, float y, float width, float height) const;
  bool releasedInside(float x, float y, float width, float height) const;
  bool activeInside(float x, float y, float width, float height) const;

private:
  std::vector<Event> events_;
  std::vector<Pointer> active_;
};

inline constexpr std::size_t maxReplayFrames = 1'000'000;

struct ReplayFrame {
  double bars = 0;
  double dt = 0;
  bool interactive = false;
  bool playing = true;
  // Event timestamps are stored as nanoseconds before this frame.
  std::vector<PointerFrame::Event> events;
  std::vector<PointerFrame::Pointer> active;
};
} // namespace dnx
