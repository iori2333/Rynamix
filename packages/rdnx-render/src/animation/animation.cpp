#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

#include <dnx/render/animation.h>

namespace dnx::render {
float smoothStep(double progress) {
  const float t = static_cast<float>(std::clamp(progress, 0., 1.));
  return t * t * (3 - 2 * t);
}

float applyEase(Interpolation mode, float t) {
  switch (mode) {
  case Interpolation::Step:
    return 0;
  case Interpolation::Linear:
    return t;
  case Interpolation::SmoothStep:
    return t * t * (3 - 2 * t);
  case Interpolation::EaseInQuad:
    return t * t;
  case Interpolation::EaseOutQuad:
    return 1 - (1 - t) * (1 - t);
  case Interpolation::EaseInOutQuad: {
    if (t < .5f) {
      return 2 * t * t;
    }
    const float u = -2 * t + 2;
    return 1 - u * u / 2;
  }
  case Interpolation::EaseInCubic:
    return t * t * t;
  case Interpolation::EaseOutCubic: {
    const float u = 1 - t;
    return 1 - u * u * u;
  }
  case Interpolation::EaseInOutCubic: {
    if (t < .5f) {
      return 4 * t * t * t;
    }
    const float u = -2 * t + 2;
    return 1 - u * u * u / 2;
  }
  case Interpolation::EaseOutBack: {
    constexpr float c1 = 1.70158f;
    constexpr float c3 = c1 + 1.f;
    const float u = t - 1;
    return 1 + c3 * u * u * u + c1 * u * u;
  }
  case Interpolation::Sqrt:
    return std::sqrt(std::max(0.f, t));
  case Interpolation::Hermite:
    return t;
  }
  return t;
}

float AnimationTrack::Curve::sample(double time) const {
  if (keys.empty()) {
    return constant;
  }

  if (!std::isfinite(time) || time <= keys.front().time) {
    return keys.front().value;
  }

  if (time >= keys.back().time) {
    return keys.back().value;
  }

  const auto right = std::ranges::upper_bound(keys, time, {}, &Key::time);
  const auto &a = *std::prev(right), &b = *right;
  const auto segmentMode = a.ease.value_or(mode);

  if (segmentMode == Interpolation::Step) {
    return a.value;
  }

  const double span = b.time - a.time;
  const float t = static_cast<float>((time - a.time) / span);

  if (segmentMode == Interpolation::Hermite) {
    const float t2 = t * t, t3 = t2 * t, length = static_cast<float>(span);
    return (2 * t3 - 3 * t2 + 1) * a.value +
           (t3 - 2 * t2 + t) * length * a.outSlope +
           (-2 * t3 + 3 * t2) * b.value + (t3 - t2) * length * b.inSlope;
  }

  return std::lerp(a.value, b.value, applyEase(segmentMode, t));
}

float AnimationTrack::Envelope::sample(double time) const {
  if (!std::isfinite(time) || span <= 0 || time <= 0 || time >= span) {
    return base;
  }
  float weight = 1.f;
  if (fadeIn > 0 && time < fadeIn) {
    weight = std::min(weight, smoothStep(time / fadeIn));
  }
  if (fadeOut > 0 && time > span - fadeOut) {
    weight = std::min(weight, smoothStep((span - time) / fadeOut));
  }
  return std::lerp(base, peak, weight);
}

float AnimationTrack::Wave::sample(double time) const {
  if (!std::isfinite(time) || period <= 0) {
    return base;
  }
  double cycle = std::fmod(time / period + phase, 1.0);
  if (cycle < 0) {
    cycle += 1.0;
  }
  float unit = 0;
  switch (kind) {
  case Kind::Sine:
    unit = static_cast<float>(std::sin(cycle * 2 * std::numbers::pi));
    break;
  case Kind::Cosine:
    unit = static_cast<float>(std::cos(cycle * 2 * std::numbers::pi));
    break;
  case Kind::Triangle: {
    const double t = cycle * 4.0;
    if (t < 1.0) {
      unit = static_cast<float>(t);
    } else if (t < 3.0) {
      unit = static_cast<float>(2.0 - t);
    } else {
      unit = static_cast<float>(t - 4.0);
    }
    break;
  }
  }
  return base + amp * unit;
}

float AnimationTrack::Pulse::sample(double time, float random) const {
  if (!std::isfinite(time) || every <= 0 || duty <= 0) {
    return base;
  }
  const double bucket =
      stagger > 1
          ? std::floor(std::clamp(random, 0.f, .999999f) * stagger) / stagger
          : 0.0;
  double phase = std::fmod((time - offset) / every - bucket, 1.0);
  if (phase < 0) {
    phase += 1.0;
  }
  if (phase >= duty) {
    return base;
  }
  const double rise = duty * std::clamp(attack, 0.0, 1.0);
  float level = 0;
  if (rise > 0 && phase < rise) {
    level = static_cast<float>(phase / rise);
  } else if (duty > rise) {
    const float decay =
        static_cast<float>(1.0 - (phase - rise) / (duty - rise));
    level = decay * decay;
  } else {
    level = 1.f;
  }
  return base + amp * level;
}

struct AnimationTrack::RangeExpr {
  AnimationTrack lower, upper;
};

AnimationTrack::AnimationTrack(AnimationTrack lower, AnimationTrack upper)
    : range_(true) {
  if (!lower.expr_ && !lower.rangeExpr_ && !lower.range_ && !upper.expr_ &&
      !upper.rangeExpr_ && !upper.range_) {
    lower_ = std::move(lower.upper_);
    upper_ = std::move(upper.upper_);
  } else {
    rangeExpr_ = std::make_shared<RangeExpr>(
        RangeExpr{std::move(lower), std::move(upper)});
  }
}

AnimationTrack AnimationTrack::constant(float value) {
  Curve curve;
  curve.constant = value;
  return AnimationTrack(std::move(curve));
}

AnimationTrack AnimationTrack::range(float minValue, float maxValue) {
  Curve low, high;
  low.constant = minValue;
  high.constant = maxValue;
  return AnimationTrack(std::move(low), std::move(high));
}

AnimationTrack AnimationTrack::envelope(Envelope value) {
  AnimationTrack track;
  track.expr_ = std::make_shared<Expr>(std::move(value));
  return track;
}

AnimationTrack AnimationTrack::wave(Wave value) {
  AnimationTrack track;
  track.expr_ = std::make_shared<Expr>(std::move(value));
  return track;
}

AnimationTrack AnimationTrack::pulse(Pulse value) {
  AnimationTrack track;
  track.expr_ = std::make_shared<Expr>(std::move(value));
  return track;
}

AnimationTrack AnimationTrack::compose(Compose::Op op,
                                       std::vector<AnimationTrack> terms) {
  AnimationTrack track;
  track.expr_ = std::make_shared<Expr>(Compose{op, std::move(terms)});
  return track;
}

float AnimationTrack::sampleAt(double localTime, double clipTime,
                               float random) const {
  if (rangeExpr_) {
    return std::lerp(rangeExpr_->lower.sampleAt(localTime, clipTime, random),
                     rangeExpr_->upper.sampleAt(localTime, clipTime, random),
                     random);
  }
  if (expr_) {
    return std::visit(
        [&](const auto &node) -> float {
          using T = std::decay_t<decltype(node)>;
          if constexpr (std::is_same_v<T, Envelope>) {
            return node.sample(localTime);
          } else if constexpr (std::is_same_v<T, Wave>) {
            const double t =
                node.clock == TrackClock::Clip ? clipTime : localTime;
            return node.sample(t);
          } else if constexpr (std::is_same_v<T, Pulse>) {
            const double t =
                node.clock == TrackClock::Clip ? clipTime : localTime;
            return node.sample(t, random);
          } else {
            if (node.terms.empty()) {
              return node.op == Compose::Op::Mul ? 1.f : 0.f;
            }
            float acc = node.op == Compose::Op::Mul ? 1.f : 0.f;
            for (const auto &term : node.terms) {
              const float v = term.sampleAt(localTime, clipTime, random);
              if (node.op == Compose::Op::Mul) {
                acc *= v;
              } else {
                acc += v;
              }
            }
            return acc;
          }
        },
        *expr_);
  }
  const auto upper = upper_.sample(localTime);
  return range_ ? std::lerp(lower_.sample(localTime), upper, random) : upper;
}

void AnimationTrack::validateFrames(std::size_t imageCount) const {
  const auto valid = [&](float v) {
    return v >= 0 && v < imageCount && v == std::floor(v);
  };
  if (range_ || expr_ || rangeExpr_ ||
      (upper_.keys.empty()
           ? !valid(upper_.constant)
           : upper_.mode != Interpolation::Step ||
                 !std::ranges::all_of(upper_.keys, valid, &Key::value))) {
    throw std::invalid_argument("frame track requires valid integer image "
                                "indices and step interpolation");
  }
}

ColorTrack ColorTrack::constant(Color c) {
  return {AnimationTrack::constant(c.r), AnimationTrack::constant(c.g),
          AnimationTrack::constant(c.b), AnimationTrack::constant(c.a)};
}

ColorTrack ColorTrack::between(Color low, Color high) {
  return {AnimationTrack::range(low.r, high.r),
          AnimationTrack::range(low.g, high.g),
          AnimationTrack::range(low.b, high.b),
          AnimationTrack::range(low.a, high.a)};
}

std::size_t AnimationClip::frame(double elapsed, bool reverse) const {
  double time = localTime(elapsed);
  // A reverse step switches on the same boundary as a forward step.
  if (reverse) {
    time = std::nextafter(duration_ - time, -1.);
  }
  const auto value = track("frame").sample(time);
  constexpr float maxFrame = 16777216.f;
  if (!(value >= 0.f && value < maxFrame)) {
    throw std::out_of_range("invalid sprite index");
  }
  return static_cast<std::size_t>(std::llround(std::floor(value)));
}

double AnimationClip::localTime(double elapsed) const {
  if (!std::isfinite(elapsed)) {
    return 0;
  }
  if (!loop_ || duration_ <= 0) {
    return std::clamp(elapsed, 0., duration_);
  }
  const auto time = std::fmod(elapsed, duration_);
  return time < 0 ? time + duration_ : time;
}

const AnimationTrack &AnimationClip::track(std::string_view name) const {
  const auto it = tracks_.find(name);
  if (it == tracks_.end()) {
    throw std::invalid_argument("missing animation track: " +
                                std::string(name));
  }
  return it->second;
}

float AnimationClip::sample(std::string_view name, double elapsed) const {
  return track(name).sample(localTime(elapsed));
}

void AnimationPlayer::seek(double time) {
  if (!std::isfinite(time)) {
    throw std::invalid_argument("invalid animation time");
  }
  previous_ = elapsed_ = time;
}

void AnimationPlayer::advance(double delta, double rate) {
  previous_ = elapsed_;
  if (!paused_) {
    elapsed_ += delta * rate;
  }
}

bool AnimationPlayer::crossed(double time, double period) const {
  if (elapsed_ < time || elapsed_ <= previous_) {
    return false;
  }
  if (previous_ < time) {
    return true;
  }
  return period > 0 && std::floor((elapsed_ - time) / period) >
                           std::floor((previous_ - time) / period);
}
} // namespace dnx::render
