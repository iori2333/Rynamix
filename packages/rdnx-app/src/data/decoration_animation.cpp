#include "dnx/decoration_animation.h"
#include "dnx/json.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <random>
#include <stdexcept>
#include <unordered_map>

namespace dnx {
namespace {
using Json = nlohmann::json;

struct Frame {
  ResourceId image;
  double end;
};
using Frames = std::vector<Frame>;

struct Transition {
  std::vector<std::string> targets;
  std::optional<double> at;
  Json conditions;
  double blend = 0;
  bool blendInCycles = false;
  bool self = true;
  bool usesCollision = false;
};

struct Action {
  Frames frames;
  std::vector<Transition> transitions;
  std::array<Transition, 3> events;
  Transition next;
  std::unordered_map<std::string, std::array<int, 2>> random;
  std::vector<int> cycles;
  Transition after;
  std::string trigger;
  double speed = 1;
  bool loop = false;

  double duration() const { return frames.empty() ? 0 : frames.back().end; }
};

std::vector<std::string> choices(const Json &value) {
  if (value.is_string()) {
    return {value.get<std::string>()};
  }
  return value.is_array() ? value.get<std::vector<std::string>>()
                          : std::vector<std::string>{};
}

Transition transition(const Json &value) {
  Transition result;
  if (value.is_object()) {
    result.targets = choices(value.value("to", Json{}));
    if (const auto at = value.find("at"); at != value.end()) {
      result.at = at->get<double>();
    }
    result.conditions = value.value("when", Json::array());
    if (!result.conditions.is_array()) {
      throw std::invalid_argument("Expected a list of decoration conditions");
    }
    for (const auto &condition : result.conditions) {
      const bool valid =
          condition.is_array() && !condition.empty() &&
          condition[0].is_string() &&
          ((condition.size() == 2 && condition[1].is_boolean()) ||
           (condition.size() == 3 && condition[1].is_string() &&
            condition[2].is_number()));
      if (!valid) {
        throw std::invalid_argument("Invalid decoration transition condition");
      }
      result.usesCollision |= condition.size() == 2 &&
                              condition[0] == "Collision" &&
                              condition[1] == true;
    }
    result.self = value.value("self", true);
    if (const auto b = value.find("blend"); b != value.end()) {
      result.blend = std::max(0.0, b->at(0).get<double>());
      result.blendInCycles = b->at(1) == "cycles";
    }
  } else {
    result.targets = choices(value);
  }
  return result;
}

std::vector<Transition> transitions(const Json &data) {
  std::vector<Transition> result;
  if (const auto list = data.find("transitions"); list != data.end()) {
    for (const auto &item : *list) {
      result.push_back(transition(item));
    }
  }
  return result;
}

Frames readFrames(const Json &frames, const ResourceId &directory) {
  Frames result;
  double end = 0;
  for (const auto &frame : frames) {
    const double seconds = frame.at(1).get<double>();
    if (seconds > 0 && std::isfinite(seconds)) {
      end += seconds;
      result.push_back(
          {decorationImage(directory, frame.at(0).get<std::string>()), end});
    }
  }
  return result;
}

Frames clipFrames(const Json &clip, const ResourceId &directory) {
  if (const auto frames = clip.find("frames"); frames != clip.end()) {
    return readFrames(*frames, directory);
  }
  Frames result;
  const double sampleRate = clip.value("sampleRate", 0.0);
  if (sampleRate > 0) {
    for (const auto &image : clip.at("images")) {
      result.push_back({decorationImage(directory, image.get<std::string>()),
                        (result.size() + 1) / sampleRate});
    }
  }
  return result;
}

Action readAction(const Json &data, const ResourceId &directory,
                  const std::unordered_map<std::string, Frames> &clips) {
  Action action;
  if (const auto frames = data.find("frames"); frames != data.end()) {
    action.frames = readFrames(*frames, directory);
  } else if (const auto clip = clips.find(data.value("clip", std::string{}));
             clip != clips.end()) {
    action.frames = clip->second;
  }
  action.loop = data.value("loop", false);
  const double speed = data.value("speed", 1.0);
  action.speed = std::isfinite(speed) ? speed : 1.0;
  action.transitions = transitions(data);
  constexpr std::array events{"edge", "move", "stop"};
  for (std::size_t i = 0; i < events.size(); ++i) {
    action.events[i] = transition(data.value(events[i], Json{}));
  }
  action.next = transition(data.value("next", Json{}));
  if (const auto after = data.find("after"); after != data.end()) {
    action.cycles = after->value("cycles", std::vector<int>{});
    action.after = transition(*after);
    action.trigger = after->value("trigger", std::string{});
  }
  if (const auto random = data.find("random"); random != data.end()) {
    for (const auto &[key, range] : random->items()) {
      action.random.emplace(key, range.get<std::array<int, 2>>());
    }
  }
  return action;
}

struct Layer {
  std::unordered_map<std::string, Action> actions;
  std::vector<Transition> transitions;
  std::unordered_map<std::string, int> parameters;
  std::string active;
  std::string trigger;
  double elapsed = 0;
  int afterCycles = 0;
  int pendingEvent = -1;
  float weight = 1;
  bool additive = false;
  const ResourceId *fadingImage = nullptr;
  double fadeRemaining = 0;
  double fadeDuration = 0;

  const ResourceId *image() const {
    if (active.empty()) {
      return nullptr;
    }
    const auto &action = actions.at(active);
    if (action.frames.empty()) {
      return nullptr;
    }
    const double duration = action.duration();
    const double time = action.loop ? std::fmod(elapsed, duration) : elapsed;
    const auto frame =
        action.speed < 0
            ? std::ranges::lower_bound(action.frames, duration - time, {},
                                       &Frame::end)
            : std::ranges::upper_bound(action.frames, time, {}, &Frame::end);
    return &(frame == action.frames.end() ? action.frames.back() : *frame)
                .image;
  }

  void enter(const std::string &id, std::mt19937 &rng) {
    active = id;
    elapsed = 0;
    pendingEvent = -1;
    trigger.clear();
    const auto &action = actions.at(active);
    afterCycles =
        action.cycles.empty()
            ? 0
            : action.cycles[std::uniform_int_distribution<std::size_t>(
                  0, action.cycles.size() - 1)(rng)];
    for (const auto &[key, range] : action.random) {
      const auto [lo, hi] = std::minmax(range[0], range[1]);
      parameters[key] = std::uniform_int_distribution(lo, hi)(rng);
    }
  }

  bool take(const Transition &rule, std::mt19937 &rng) {
    if (rule.targets.empty()) {
      return false;
    }
    const auto &target =
        rule.targets[std::uniform_int_distribution<std::size_t>(
            0, rule.targets.size() - 1)(rng)];
    if (!actions.contains(target) || (!rule.self && active == target)) {
      return false;
    }
    const auto &action = actions.at(active);
    const auto *outgoing = image();
    const double speed = std::abs(action.speed);
    const double blend =
        rule.blendInCycles
            ? (speed > 0 ? rule.blend * action.duration() / speed : 0)
            : rule.blend;
    // Keep the previous visible pose through instantaneous selector states.
    if (outgoing) {
      fadingImage = blend > 0 ? outgoing : nullptr;
      fadeRemaining = fadeDuration = blend;
    }
    enter(target, rng);
    return true;
  }

  bool matches(const Json &conditions, bool moving, bool collision) const {
    return std::ranges::all_of(conditions, [&](const auto &condition) {
      const auto &name =
          condition.at(0).template get_ref<const std::string &>();
      if (condition.size() == 2 && condition.at(1).is_boolean()) {
        const bool value = name == "Moving"      ? moving
                           : name == "Collision" ? collision
                                                 : name == trigger;
        return value == condition.at(1).template get<bool>();
      }
      if (condition.size() != 3) {
        return false;
      }
      const auto found = parameters.find(name);
      const double value = found == parameters.end() ? 0 : found->second;
      const auto &op = condition.at(1);
      const double expected = condition.at(2).template get<double>();
      return (op == "==" && value == expected) ||
             (op == ">" && value > expected) ||
             (op == "<" && value < expected) ||
             (op == "!=" && value != expected);
    });
  }

  bool update(double dt, bool moving, bool edge, bool collision,
              int motionEvent, std::mt19937 &rng) {
    fadeRemaining = std::max(0.0, fadeRemaining - dt);
    if (active.empty()) {
      return false;
    }
    const int event =
        edge && !actions.at(active).events[0].targets.empty() ? 0 : motionEvent;
    if (event >= 0 && !actions.at(active).events[event].targets.empty()) {
      pendingEvent = event;
    }
    bool collisionConsumed = false;
    for (int hops = 0; hops < 8; ++hops) {
      const auto &action = actions.at(active);
      const double previous = elapsed;
      elapsed += dt * std::abs(action.speed);
      dt = 0;
      const double duration = action.duration();
      const auto ready = [&](double at) {
        if (duration == 0 || at <= 0) {
          return true;
        }
        if (!action.loop || at > 1) {
          return elapsed >= at * duration;
        }
        const double boundary = at * duration;
        return elapsed >= boundary &&
               (previous < boundary ||
                std::floor((elapsed - boundary) / duration) >
                    std::floor((previous - boundary) / duration));
      };
      const auto atExit = [&](const Transition &rule) {
        if (!rule.at || duration == 0) {
          return true;
        }
        const double exit = *rule.at;
        if (action.loop && exit <= 1) {
          return ready(exit == 0 ? 1 : exit);
        }
        if (exit == 0) {
          return previous == 0 && elapsed > 0;
        }
        return previous < exit * duration && ready(exit);
      };
      if (pendingEvent >= 0) {
        const auto &rule = action.events[pendingEvent];
        if (ready(rule.at.value_or(0)) && take(rule, rng)) {
          collision = false;
          continue;
        }
      }
      if (afterCycles > 0 && elapsed >= duration * afterCycles) {
        afterCycles = 0;
        if (take(action.after, rng)) {
          continue;
        }
        trigger = action.trigger;
      }
      const auto check = [&](const std::vector<Transition> &rules) {
        return std::ranges::any_of(rules, [&](const auto &rule) {
          if (!atExit(rule) || !matches(rule.conditions, moving, collision) ||
              !take(rule, rng)) {
            return false;
          }
          collisionConsumed |= rule.usesCollision;
          return true;
        });
      };
      if (!check(transitions) && !check(action.transitions) &&
          !(ready(action.next.at.value_or(1)) && take(action.next, rng))) {
        break;
      }
      collision = false;
    }
    return collisionConsumed;
  }
};

Layer readLayer(const Json &data, const ResourceId &directory,
                const std::unordered_map<std::string, Frames> &clips,
                const Frames &fallback, bool fallbackLoop, std::mt19937 &rng) {
  Layer layer;
  layer.weight = std::clamp(data.value("weight", 1.f), 0.f, 1.f);
  layer.additive = data.value("additive", false);
  layer.transitions = transitions(data);
  if (const auto actions = data.find("actions"); actions != data.end()) {
    for (const auto &[id, definition] : actions->items()) {
      layer.actions.emplace(id, readAction(definition, directory, clips));
    }
  }
  if (layer.actions.empty()) {
    Action idle;
    if (const auto image = data.find("image"); image != data.end()) {
      idle.frames.push_back(
          {decorationImage(directory, image->get<std::string>()), 1});
    } else {
      idle.frames = fallback;
      idle.loop = fallbackLoop;
    }
    layer.actions.emplace("idle", std::move(idle));
  }
  auto starts = choices(data.value("start", Json("idle")));
  std::erase_if(starts,
                [&](const auto &id) { return !layer.actions.contains(id); });
  if (starts.empty()) {
    starts.push_back(
        std::ranges::min_element(layer.actions, {}, [](const auto &pair) {
          return pair.first;
        })->first);
  }
  layer.enter(starts[std::uniform_int_distribution<std::size_t>(
                  0, starts.size() - 1)(rng)],
              rng);
  return layer;
}
} // namespace

struct DecorationAnimation::Data {
  std::mt19937 rng{std::random_device{}()};
  std::vector<Layer> layers;
  std::vector<DecorationSprite> sprites;
  std::unordered_map<std::string, DecorationQuad> quads;
  ResourceId fallback;
  bool moving = false;
  bool collision = false;
  DecorationAnchors anchors;
};

DecorationAnimation::DecorationAnimation() = default;
DecorationAnimation::~DecorationAnimation() = default;

void DecorationAnimation::load(const DecorationEntry &entry) {
  const auto definition = readJson(entry.descriptor);
  const auto directory = entry.descriptor.parent();
  auto data = std::make_unique<Data>();
  data->fallback = entry.thumbnail;
  const auto loadAnchor = [&](const char *key, std::array<float, 3> &axes) {
    if (const auto value = definition.find(key); value != definition.end()) {
      for (std::size_t i = 0; i < std::min(value->size(), axes.size()); ++i) {
        axes[i] = value->at(i).get<float>();
      }
    }
  };
  loadAnchor("titlePosition", data->anchors.title);
  loadAnchor("backgroundPosition", data->anchors.background);
  if (const auto transforms = definition.find("spriteTransforms");
      transforms != definition.end()) {
    for (const auto &[file, transform] : transforms->items()) {
      const auto image = decorationImage(directory, file);
      data->quads.emplace(image.path(), transform.get<DecorationQuad>());
    }
  }
  std::unordered_map<std::string, Frames> clips;
  Frames fallback;
  bool fallbackLoop = false;
  if (const auto values = definition.find("clips");
      values != definition.end()) {
    for (const auto &clip : *values) {
      auto frames = clipFrames(clip, directory);
      if (fallback.empty()) {
        fallback = frames;
        fallbackLoop = clip.value("loop", true);
      }
      clips.emplace(clip.at("name").get<std::string>(), std::move(frames));
    }
  }
  if (const auto list = definition.find("images");
      list != definition.end() && !list->empty()) {
    auto image = decorationImage(directory, list->front().get<std::string>());
    data->fallback = image;
    if (fallback.empty()) {
      fallback.push_back({std::move(image), 1});
    }
  }
  if (const auto layers = definition.find("layers");
      layers != definition.end() && !layers->empty()) {
    for (const auto &layer : *layers) {
      data->layers.push_back(
          readLayer(layer, directory, clips, {}, false, data->rng));
    }
  } else {
    data->layers.push_back(readLayer(definition, directory, clips, fallback,
                                     fallbackLoop, data->rng));
  }
  data_ = std::move(data);
  update(0);
}

void DecorationAnimation::update(double seconds, bool moving, bool edge) {
  if (!data_) {
    return;
  }
  auto &data = *data_;
  const int motionEvent = moving != data.moving ? (moving ? 1 : 2) : -1;
  data.moving = moving;
  data.collision |= edge;
  bool collisionConsumed = false;
  data.sprites.clear();
  for (auto &layer : data.layers) {
    if (layer.weight == 0) {
      continue;
    }
    collisionConsumed |= layer.update(seconds, moving, edge, data.collision,
                                      motionEvent, data.rng);
    double offset = 0;
    if (layer.fadingImage && layer.fadeRemaining > 0) {
      offset = layer.fadeRemaining / layer.fadeDuration;
      data.sprites.push_back({layer.fadingImage,
                              layer.weight * static_cast<float>(offset),
                              layer.additive});
    }
    if (const auto *image = layer.image(); image) {
      data.sprites.push_back({image,
                              layer.weight * static_cast<float>(1 - offset),
                              layer.additive});
    }
  }
  if (collisionConsumed) {
    data.collision = false;
  }
  if (data.sprites.empty() && !data.fallback.empty()) {
    data.sprites.push_back({&data.fallback, 1.f, false});
  }
}

std::span<const DecorationSprite> DecorationAnimation::sprites() const {
  return data_ ? std::span<const DecorationSprite>(data_->sprites)
               : std::span<const DecorationSprite>{};
}
DecorationAnchors DecorationAnimation::anchors() const {
  return data_ ? data_->anchors : DecorationAnchors{};
}
const DecorationQuad *DecorationAnimation::quad(const ResourceId &image) const {
  if (!data_) {
    return nullptr;
  }
  const auto it = data_->quads.find(image.path());
  return it == data_->quads.end() ? nullptr : &it->second;
}
} // namespace dnx
