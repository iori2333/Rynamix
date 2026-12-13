#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

#include <dnx/ui/decoration_view.h>

namespace dnx::ui {
namespace {
// The level2 Avator collider at the shared display scale.
constexpr float halfBody = 150 * DecorationMotion::displayScale;
constexpr float bodyOffset = 7.7f * DecorationMotion::displayScale;
constexpr float linearDrag = 4;
constexpr float movingSpeed = 1000 * DecorationMotion::displayScale;

bool moveAxis(float &position, float &velocity, float travel, float low,
              float high) {
  if (low >= high || travel <= 0 || velocity == 0) {
    return false;
  }
  bool continuingContact = position == (velocity < 0 ? low : high);
  bool hit = false;
  position += velocity * travel;
  // The original avatar material has zero friction and full restitution.
  while (velocity < 0 ? position <= low : position >= high) {
    const float wall = velocity < 0 ? low : high;
    position = 2 * wall - position;
    velocity = -velocity;
    hit |= !continuingContact;
    continuingContact = false;
  }
  return hit;
}
} // namespace

DecorationMotion::DecorationMotion() : DecorationMotion({0, 0, 1920, 1080}) {
  origin_ = {1434, 180};
}

DecorationMotion::DecorationMotion(Rect bounds)
    : origin_{bounds.x + bounds.w / 2, bounds.y + bounds.h / 2} {
  const float dx = std::max(0.f, bounds.w / 2 - halfBody);
  const float dy = std::max(0.f, bounds.h / 2 - halfBody);
  const float offset = std::min(dy, bodyOffset);
  minimum_ = {origin_.x - dx, origin_.y - dy - offset};
  maximum_ = {origin_.x + dx, origin_.y + dy - offset};
}

bool DecorationMotion::process(Drag phase, Point point,
                               std::uint64_t timestamp) {
  using enum Drag;

  if (grabbed_ && phase == Begin) {
    return false;
  }

  if (!grabbed_) {
    if (phase != Begin || std::abs(point.x - origin_.x) > halfBody ||
        std::abs(point.y - (origin_.y + bodyOffset)) > halfBody) {
      return false;
    }
    stop();
    grabbed_ = true;
    pointer_ = {point.x, point.y};
    sampleTime_ = timestamp;
    return true;
  }

  if (phase == Cancel) {
    stop();
  } else if (phase == Move || phase == End) {
    drag(point, timestamp);

    if (phase == End) {
      grabbed_ = false;
      Point sum{};
      int count = 0;

      for (const auto &sample : samples_) {
        if (sample.time && sample.time <= timestamp &&
            std::chrono::nanoseconds(timestamp - sample.time) <=
                std::chrono::milliseconds(120)) {
          sum.x += sample.velocity.x;
          sum.y += sample.velocity.y;
          ++count;
        }
      }

      if (count > 0) {
        velocity_ = {sum.x / count, sum.y / count};
      }

      moving_ = std::hypot(velocity_.x, velocity_.y) > movingSpeed;
    }
  }

  return true;
}

void DecorationMotion::drag(Point point, std::uint64_t timestamp) {
  const Point delta{point.x - pointer_.x, point.y - pointer_.y};
  if (timestamp > sampleTime_) {
    const auto elapsed = std::chrono::nanoseconds(timestamp - sampleTime_);
    const float seconds =
        std::max(.001f, std::chrono::duration<float>(elapsed).count());
    // Match the three most recent drag samples in CFP_Avator.
    constexpr float speedLimit = 12000;
    samples_[nextSample_] = {
        {std::clamp(delta.x / seconds, -speedLimit, speedLimit),
         std::clamp(delta.y / seconds, -speedLimit, speedLimit)},
        timestamp};
    nextSample_ = (nextSample_ + 1) % samples_.size();
  }
  pointer_ = {point.x, point.y};
  sampleTime_ = timestamp;
  const Point target{origin_.x + delta.x, origin_.y + delta.y};
  const Point next{std::clamp(target.x, minimum_.x, maximum_.x),
                   std::clamp(target.y, minimum_.y, maximum_.y)};
  collision_ |= (next.x == minimum_.x && origin_.x > minimum_.x) ||
                (next.x == maximum_.x && origin_.x < maximum_.x) ||
                (next.y == minimum_.y && origin_.y > minimum_.y) ||
                (next.y == maximum_.y && origin_.y < maximum_.y);
  origin_ = next;
}

void DecorationMotion::update(double seconds) {
  if (grabbed_ || (velocity_.x == 0 && velocity_.y == 0)) {
    return;
  }
  const float decay = std::exp(-linearDrag * seconds);
  const float travel = (1 - decay) / linearDrag;
  collision_ |=
      moveAxis(origin_.x, velocity_.x, travel, minimum_.x, maximum_.x);
  collision_ |=
      moveAxis(origin_.y, velocity_.y, travel, minimum_.y, maximum_.y);
  velocity_ = {velocity_.x * decay, velocity_.y * decay};
  const float speed = std::hypot(velocity_.x, velocity_.y);
  if (speed < movingSpeed) {
    moving_ = false;
  }
  if (speed < 1.5f) {
    velocity_ = {};
  }
}

void DecorationMotion::stop() {
  grabbed_ = false;
  velocity_ = {};
  samples_ = {};
  nextSample_ = 0;
  moving_ = false;
  collision_ = false;
}

bool DecorationMotion::takeCollision() {
  return std::exchange(collision_, false);
}
} // namespace dnx::ui
