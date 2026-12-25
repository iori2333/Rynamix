#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <dnx/animation_reader.h>

namespace dnx {
namespace {
render::Interpolation interpolation(std::string_view name) {
  if (name == "step") {
    return render::Interpolation::Step;
  }
  if (name == "linear") {
    return render::Interpolation::Linear;
  }
  if (name == "smooth") {
    return render::Interpolation::SmoothStep;
  }
  if (name == "inQuad") {
    return render::Interpolation::EaseInQuad;
  }
  if (name == "outQuad") {
    return render::Interpolation::EaseOutQuad;
  }
  if (name == "inOutQuad") {
    return render::Interpolation::EaseInOutQuad;
  }
  if (name == "inCubic") {
    return render::Interpolation::EaseInCubic;
  }
  if (name == "outCubic") {
    return render::Interpolation::EaseOutCubic;
  }
  if (name == "inOutCubic") {
    return render::Interpolation::EaseInOutCubic;
  }
  if (name == "outBack") {
    return render::Interpolation::EaseOutBack;
  }
  if (name == "sqrt") {
    return render::Interpolation::Sqrt;
  }
  if (name == "hermite") {
    return render::Interpolation::Hermite;
  }
  throw std::invalid_argument("unknown ease mode: " + std::string(name));
}

render::TrackClock trackClock(std::string_view name) {
  if (name == "local") {
    return render::TrackClock::Local;
  }
  if (name == "clip") {
    return render::TrackClock::Clip;
  }
  throw std::invalid_argument("unknown track clock: " + std::string(name));
}

float number(const nlohmann::json &data) {
  if (!data.is_number()) {
    throw std::invalid_argument("expected numeric animation value");
  }
  const auto value = data.get<float>();
  if (!std::isfinite(value)) {
    throw std::invalid_argument("non-finite animation value");
  }
  return value;
}

void checkTimeInRange(double time, const TrackContext &ctx) {
  if (!std::isfinite(time) || time < 0 ||
      (!ctx.unbounded && time > ctx.duration + 1e-6)) {
    throw std::invalid_argument("key time outside clip");
  }
}

render::AnimationTrack::Curve readKeyCurve(const nlohmann::json &data,
                                           const TrackContext &ctx) {
  render::AnimationTrack::Curve curve;
  curve.mode = interpolation(data.value("ease", "linear"));
  const auto &keys = data.at("keys");
  if (!keys.is_array() || keys.empty()) {
    throw std::invalid_argument("empty animation curve");
  }
  const bool hermite = curve.mode == render::Interpolation::Hermite;
  for (const auto &item : keys) {
    if (!item.is_array()) {
      throw std::invalid_argument("invalid keyframe");
    }
    if (hermite) {
      if (item.size() != 4u) {
        throw std::invalid_argument("hermite keyframe requires 4 elements");
      }
    } else if (item.size() != 2u && item.size() != 3u) {
      throw std::invalid_argument("keyframe requires 2 or 3 elements");
    }
    const double t = readTimeValue(item.at(0), ctx.bpm);
    checkTimeInRange(t, ctx);
    if (!curve.keys.empty() && t <= curve.keys.back().time) {
      throw std::invalid_argument("key times must be strictly increasing");
    }
    render::AnimationTrack::Key key;
    key.time = t;
    key.value = number(item.at(1));
    if (hermite) {
      key.inSlope = number(item.at(2));
      key.outSlope = number(item.at(3));
    } else if (item.size() == 3u) {
      const auto seg = interpolation(item.at(2).get<std::string>());
      if (seg == render::Interpolation::Hermite) {
        throw std::invalid_argument("per-keyframe hermite is not supported");
      }
      key.ease = seg;
    }
    curve.keys.push_back(key);
  }
  return curve;
}

render::AnimationTrack readTrackImpl(const nlohmann::json &data,
                                     const TrackContext &ctx, int depth) {
  if (depth > 16) {
    throw std::invalid_argument("animation expression nested too deeply");
  }
  if (data.is_number()) {
    return render::AnimationTrack::constant(number(data));
  }
  if (!data.is_object()) {
    throw std::invalid_argument("expected numeric value or track object");
  }

  if (data.contains("range")) {
    const auto &pair = data.at("range");
    if (!pair.is_array() || pair.size() != 2u) {
      throw std::invalid_argument("expected [min, max] range");
    }
    return render::AnimationTrack::range(number(pair.at(0)),
                                         number(pair.at(1)));
  }

  if (data.contains("min") || data.contains("max")) {
    return render::AnimationTrack(
        readTrackImpl(data.at("min"), ctx, depth + 1),
        readTrackImpl(data.at("max"), ctx, depth + 1));
  }

  if (data.contains("from") || data.contains("to")) {
    const float from = number(data.at("from"));
    const float to = number(data.at("to"));
    double t0 = 0;
    double t1 = ctx.duration;
    if (data.contains("at")) {
      const auto &at = data.at("at");
      if (!at.is_array() || at.size() != 2u) {
        throw std::invalid_argument("expected [start, end] in from/to track");
      }
      t0 = readTimeValue(at.at(0), ctx.bpm);
      t1 = readTimeValue(at.at(1), ctx.bpm);
    }
    checkTimeInRange(t0, ctx);
    checkTimeInRange(t1, ctx);
    if (!(t1 > t0)) {
      throw std::invalid_argument("from/to end time must exceed start time");
    }
    const auto mode = interpolation(data.value("ease", "linear"));
    if (mode == render::Interpolation::Hermite) {
      throw std::invalid_argument("from/to does not support hermite");
    }
    render::AnimationTrack::Curve curve;
    curve.mode = mode;
    curve.keys = {{t0, from, 0, 0, std::nullopt}, {t1, to, 0, 0, std::nullopt}};
    return render::AnimationTrack(std::move(curve));
  }

  if (data.contains("keys")) {
    return render::AnimationTrack(readKeyCurve(data, ctx));
  }

  if (data.contains("fadeIn") || data.contains("fadeOut")) {
    render::AnimationTrack::Envelope env;
    env.fadeIn =
        data.contains("fadeIn") ? readTimeValue(data.at("fadeIn"), ctx.bpm) : 0;
    env.fadeOut = data.contains("fadeOut")
                      ? readTimeValue(data.at("fadeOut"), ctx.bpm)
                      : 0;
    env.span = ctx.duration > 0 ? ctx.duration : 1.0;
    env.peak = data.contains("peak") ? number(data.at("peak")) : 1.f;
    env.base = data.contains("base") ? number(data.at("base")) : 0.f;
    return render::AnimationTrack::envelope(env);
  }

  if (data.contains("wave")) {
    render::AnimationTrack::Wave w;
    const auto kind = data.at("wave").get<std::string>();
    if (kind == "sine") {
      w.kind = render::AnimationTrack::Wave::Kind::Sine;
    } else if (kind == "cosine") {
      w.kind = render::AnimationTrack::Wave::Kind::Cosine;
    } else if (kind == "triangle") {
      w.kind = render::AnimationTrack::Wave::Kind::Triangle;
    } else {
      throw std::invalid_argument("unknown wave kind: " + kind);
    }
    w.period =
        data.contains("period") ? readTimeValue(data.at("period"), ctx.bpm) : 1;
    if (!(w.period > 0)) {
      throw std::invalid_argument("wave period must be positive");
    }
    w.amp = data.contains("amp") ? number(data.at("amp")) : 1.f;
    w.base = data.contains("base") ? number(data.at("base")) : 0.f;
    w.phase = data.contains("phase") ? number(data.at("phase")) : 0.0;
    if (data.contains("clock")) {
      w.clock = trackClock(data.at("clock").get<std::string>());
    }
    return render::AnimationTrack::wave(w);
  }

  if (data.contains("pulse")) {
    const auto &p = data.at("pulse");
    if (!p.is_object()) {
      throw std::invalid_argument("pulse must be an object");
    }
    render::AnimationTrack::Pulse pulse;
    pulse.every = readTimeValue(p.at("every"), ctx.bpm);
    if (!(pulse.every > 0)) {
      throw std::invalid_argument("pulse interval must be positive");
    }
    pulse.duty = p.contains("duty") ? number(p.at("duty")) : .32;
    pulse.attack = p.contains("attack") ? number(p.at("attack")) : .25;
    if (!(pulse.duty > 0 && pulse.duty <= 1 && pulse.attack >= 0 &&
          pulse.attack <= 1)) {
      throw std::invalid_argument("invalid pulse duty or attack");
    }
    pulse.amp = p.contains("amp") ? number(p.at("amp")) : 1.f;
    pulse.base = p.contains("base") ? number(p.at("base")) : 0.f;
    pulse.offset =
        p.contains("offset") ? readTimeValue(p.at("offset"), ctx.bpm) : 0;
    if (p.contains("stagger")) {
      if (!p.at("stagger").is_number_integer()) {
        throw std::invalid_argument("pulse stagger must be an integer");
      }
      pulse.stagger = p.at("stagger").get<int>();
      if (pulse.stagger < 1 || pulse.stagger > 64) {
        throw std::invalid_argument("pulse stagger out of range");
      }
    }
    if (p.contains("clock")) {
      pulse.clock = trackClock(p.at("clock").get<std::string>());
    }
    return render::AnimationTrack::pulse(pulse);
  }

  if (data.contains("add") || data.contains("mul")) {
    const bool mul = data.contains("mul");
    const auto &list = data.at(mul ? "mul" : "add");
    if (!list.is_array() || list.empty()) {
      throw std::invalid_argument("composed track requires non-empty array");
    }
    std::vector<render::AnimationTrack> terms;
    terms.reserve(list.size());
    for (const auto &item : list) {
      terms.push_back(readTrackImpl(item, ctx, depth + 1));
    }
    return render::AnimationTrack::compose(
        mul ? render::AnimationTrack::Compose::Op::Mul
            : render::AnimationTrack::Compose::Op::Add,
        std::move(terms));
  }

  throw std::invalid_argument("unrecognized animation track object");
}
} // namespace

double readTimeValue(const nlohmann::json &data, double bpm) {
  if (data.is_number()) {
    const double t = data.get<double>();
    if (!std::isfinite(t) || t < 0) {
      throw std::invalid_argument("invalid time value");
    }
    return t;
  }
  if (data.is_string()) {
    const auto &s = data.get_ref<const std::string &>();
    if (s.size() < 2 || s.back() != 'b') {
      throw std::invalid_argument("invalid beat time string: " + s);
    }
    if (!(bpm > 0 && std::isfinite(bpm))) {
      throw std::invalid_argument("beat time requires positive clip bpm");
    }
    const std::string_view count(s.data(), s.size() - 1);
    if (count.empty() || count.front() == '+' || count.front() == '-' ||
        std::isspace(static_cast<unsigned char>(count.front()))) {
      throw std::invalid_argument("invalid beat count: " + s);
    }
    std::istringstream stream{std::string(count)};
    stream.imbue(std::locale::classic());
    double beats = -1.0;
    stream >> beats;
    if (!stream || stream.peek() != std::char_traits<char>::eof() ||
        !std::isfinite(beats) || beats < 0) {
      throw std::invalid_argument("invalid beat count: " + s);
    }
    return beats * (60.0 / bpm);
  }
  throw std::invalid_argument("expected time number or beat string");
}

render::Color readColorValue(const nlohmann::json &data) {
  if (data.is_string()) {
    const auto &text = data.get_ref<const std::string &>();
    if ((text.size() != 7 && text.size() != 9) || text.front() != '#') {
      throw std::invalid_argument("expected #RRGGBB or #RRGGBBAA color");
    }
    std::uint32_t value = 0;
    const auto end = text.data() + text.size();
    const auto res = std::from_chars(text.data() + 1, end, value, 16);
    if (res.ec != std::errc{} || res.ptr != end) {
      throw std::invalid_argument("invalid hex color");
    }
    if (text.size() == 7) {
      return {static_cast<float>((value >> 16) & 0xff) / 255.f,
              static_cast<float>((value >> 8) & 0xff) / 255.f,
              static_cast<float>(value & 0xff) / 255.f, 1.f};
    }
    return {static_cast<float>((value >> 24) & 0xff) / 255.f,
            static_cast<float>((value >> 16) & 0xff) / 255.f,
            static_cast<float>((value >> 8) & 0xff) / 255.f,
            static_cast<float>(value & 0xff) / 255.f};
  }
  if (data.is_array() && (data.size() == 3u || data.size() == 4u)) {
    const auto ch = [&](std::size_t i) {
      const float v = number(data.at(i));
      if (v < 0 || v > 1) {
        throw std::invalid_argument("color channel out of [0, 1]");
      }
      return v;
    };
    return {ch(0), ch(1), ch(2), data.size() == 4u ? ch(3) : 1.f};
  }
  throw std::invalid_argument("invalid color value");
}

render::ColorTrack readColorTrack(const nlohmann::json &data,
                                  TrackContext ctx) {
  if (data.is_string() || data.is_array()) {
    return render::ColorTrack::constant(readColorValue(data));
  }
  if (!data.is_object()) {
    throw std::invalid_argument("invalid color track");
  }
  if (data.contains("between")) {
    const auto &pair = data.at("between");
    if (!pair.is_array() || pair.size() != 2u) {
      throw std::invalid_argument("color between requires 2 colors");
    }
    return render::ColorTrack::between(readColorValue(pair.at(0)),
                                       readColorValue(pair.at(1)));
  }
  if (data.contains("stops")) {
    const auto mode = interpolation(data.value("ease", "linear"));
    if (mode == render::Interpolation::Hermite) {
      throw std::invalid_argument("color stops do not support hermite");
    }
    const auto &stops = data.at("stops");
    if (!stops.is_array() || stops.empty()) {
      throw std::invalid_argument("empty color stops");
    }
    render::AnimationTrack::Curve rc, gc, bc, ac;
    rc.mode = gc.mode = bc.mode = ac.mode = mode;
    for (const auto &stop : stops) {
      if (!stop.is_array() || stop.size() != 2u) {
        throw std::invalid_argument("color stop requires [time, color]");
      }
      const double t = readTimeValue(stop.at(0), ctx.bpm);
      checkTimeInRange(t, ctx);
      if (!rc.keys.empty() && t <= rc.keys.back().time) {
        throw std::invalid_argument("color stop times must increase");
      }
      const auto c = readColorValue(stop.at(1));
      rc.keys.push_back({t, c.r, 0, 0, std::nullopt});
      gc.keys.push_back({t, c.g, 0, 0, std::nullopt});
      bc.keys.push_back({t, c.b, 0, 0, std::nullopt});
      ac.keys.push_back({t, c.a, 0, 0, std::nullopt});
    }
    return {render::AnimationTrack(std::move(rc)),
            render::AnimationTrack(std::move(gc)),
            render::AnimationTrack(std::move(bc)),
            render::AnimationTrack(std::move(ac))};
  }
  throw std::invalid_argument("unrecognized color track");
}

render::AnimationTrack readAnimationTrack(const nlohmann::json &data,
                                          TrackContext ctx) {
  return readTrackImpl(data, ctx, 0);
}

render::AnimationTrack readAnimationTrack(const nlohmann::json &data,
                                          double duration) {
  return readTrackImpl(data, {.duration = duration}, 0);
}
} // namespace dnx
