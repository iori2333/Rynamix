#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include <SDL3/SDL.h>

namespace dnx {

class Renderer;

class PointerInput {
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
    Uint64 timestamp = 0;
  };

  struct Pointer {
    Id id;
    float x = 0;
    float y = 0;
  };

  bool processEvent(const SDL_Event &event, const Renderer &renderer);
  void restoreFrame(std::span<const Event> events,
                    std::span<const Pointer> active, Uint64 frameTime);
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

} // namespace dnx
