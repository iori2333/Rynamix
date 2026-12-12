#include "dnx/decoration_motion.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

namespace dnx {
namespace {
// The level2 Avator collider at the shared display scale.
constexpr float halfBody = 150 * DecorationMotion::displayScale;
constexpr float bodyOffset = 7.7f * DecorationMotion::displayScale;
constexpr float linearDrag = 4;
constexpr float movingSpeed = 1000 * DecorationMotion::displayScale;

bool moveAxis(float &position, float &velocity, float travel, float low,
              float high) {
  if (travel <= 0 || velocity == 0) {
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

DecorationMotion::DecorationMotion(Point origin, Point topLeft,
                                   Point bottomRight)
    : origin_(origin),
      minimum_{topLeft.x + halfBody, topLeft.y + halfBody - bodyOffset},
      maximum_{bottomRight.x - halfBody,
               bottomRight.y - halfBody - bodyOffset} {}

bool DecorationMotion::process(const PointerFrame::Event &event, bool canGrab) {
  using enum PointerFrame::Phase;
  if (!grabbed_) {
    if (!canGrab || event.phase != Down ||
        std::abs(event.x - origin_.x) > halfBody ||
        std::abs(event.y - (origin_.y + bodyOffset)) > halfBody) {
      return false;
    }
    stop();
    grabbed_ = event.id;
    pointer_ = {event.x, event.y};
    sampleTime_ = event.timestamp;
    return true;
  }
  if (grabbed_ != event.id) {
    return false;
  }
  if (event.phase == Cancel) {
    stop();
  } else if (event.phase == Move || event.phase == Up) {
    drag(event);
    if (event.phase == Up) {
      grabbed_.reset();
      Point sum{};
      int count = 0;
      for (const auto &sample : samples_) {
        if (sample.time && sample.time <= event.timestamp &&
            std::chrono::nanoseconds(event.timestamp - sample.time) <=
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

void DecorationMotion::drag(const PointerFrame::Event &event) {
  const Point delta{event.x - pointer_.x, event.y - pointer_.y};
  if (event.timestamp > sampleTime_) {
    const auto elapsed =
        std::chrono::nanoseconds(event.timestamp - sampleTime_);
    const float seconds =
        std::max(.001f, std::chrono::duration<float>(elapsed).count());
    // Match the three most recent drag samples in CFP_Avator.
    constexpr float speedLimit = 12000;
    samples_[nextSample_] = {
        {std::clamp(delta.x / seconds, -speedLimit, speedLimit),
         std::clamp(delta.y / seconds, -speedLimit, speedLimit)},
        event.timestamp};
    nextSample_ = (nextSample_ + 1) % samples_.size();
  }
  pointer_ = {event.x, event.y};
  sampleTime_ = event.timestamp;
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
  grabbed_.reset();
  velocity_ = {};
  samples_ = {};
  nextSample_ = 0;
  moving_ = false;
  collision_ = false;
}

bool DecorationMotion::takeCollision() {
  return std::exchange(collision_, false);
}
} // namespace dnx
