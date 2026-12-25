#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <unordered_map>

#include <dnx/animation_reader.h>
#include <dnx/decoration_assets.h>
#include <dnx/json.h>
#include "assets/animation_values.h"

namespace dnx {
namespace {
using Json = nlohmann::json;

using namespace ui::decoration;

struct Images {
  ResourceId directory;
  std::vector<ResourceId> files;
  std::unordered_map<std::string, std::size_t> indices;

  std::size_t index(const ResourceId &image) {
    const auto [it, inserted] = indices.try_emplace(image.path(), files.size());
    if (inserted) {
      files.push_back(image);
    }
    return it->second;
  }

  std::size_t resolve(const std::string &path) {
    return index(decorationImage(directory, path));
  }
};

SpriteClip still(std::size_t image) {
  return {{image},
          render::AnimationClip(
              1, false, {{"frame", render::AnimationTrack::constant(0)}}),
          render::AnimationTrack::constant(1)};
}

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

    const auto conditions = value.value("when", Json::array());

    if (!conditions.is_array()) {
      throw std::invalid_argument("Expected a list of decoration conditions");
    }

    for (const auto &condition : conditions) {
      const bool valid =
          condition.is_array() && !condition.empty() &&
          condition[0].is_string() &&
          ((condition.size() == 2 && condition[1].is_boolean()) ||
           (condition.size() == 3 && condition[1].is_string() &&
            condition[2].is_number()));

      if (!valid) {
        throw std::invalid_argument("Invalid decoration transition condition");
      }

      using Comparison = Condition::Comparison;
      const auto name = condition[0].get<std::string>();

      if (condition.size() == 2) {
        const bool flag = condition[1].get<bool>();
        result.usesCollision |= name == "Collision" && flag;
        result.conditions.push_back({name, Comparison::Flag, flag ? 1.0 : 0.0});
      } else {
        const auto &op = condition[1];
        Comparison comparison;

        if (op == "==") {
          comparison = Comparison::Equal;
        } else if (op == ">") {
          comparison = Comparison::Greater;
        } else if (op == "<") {
          comparison = Comparison::Less;
        } else if (op == "!=") {
          comparison = Comparison::Different;
        } else {
          throw std::invalid_argument("Unknown decoration comparison");
        }

        result.conditions.push_back(
            {name, comparison, condition[2].get<double>()});
      }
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

Json normalizeFrameTrack(const Json &raw) {
  if (!raw.is_object() || !raw.contains("interpolation")) {
    return raw;
  }
  Json copy = raw;
  if (!copy.contains("ease")) {
    copy["ease"] = copy["interpolation"];
  }
  copy.erase("interpolation");
  return copy;
}

SpriteClip readSprites(const Json &data, Images &images) {
  SpriteClip result;
  const auto &frames =
      data.contains("frames") ? data.at("frames") : data.at("images");
  if (!frames.is_array() || frames.empty()) {
    throw std::invalid_argument("decoration clip requires non-empty frames");
  }
  for (const auto &image : frames) {
    result.images.push_back(images.resolve(image.get<std::string>()));
  }

  double duration = 0;
  render::AnimationTrack frameTrack = render::AnimationTrack::constant(0);

  if (data.contains("fps")) {
    const double fps = animation::number(data.at("fps"), 1e-3f, 240.f);
    duration = data.contains("duration")
                   ? animation::number(data.at("duration"), 1e-4f)
                   : static_cast<double>(result.images.size()) / fps;
    render::AnimationTrack::Curve curve;
    curve.mode = render::Interpolation::Step;
    for (std::size_t i = 0; i < result.images.size(); ++i) {
      const double t = static_cast<double>(i) / fps;
      if (t <= duration + 1e-6) {
        curve.keys.push_back({t, static_cast<float>(i), 0, 0, std::nullopt});
      }
    }
    frameTrack = render::AnimationTrack(std::move(curve));
  } else {
    duration = data.contains("duration")
                   ? animation::number(data.at("duration"), 1e-4f)
                   : 1.0;
    if (data.contains("frame")) {
      frameTrack =
          readAnimationTrack(normalizeFrameTrack(data.at("frame")), duration);
    } else if (data.contains("tracks") && data.at("tracks").contains("frame")) {
      frameTrack = readAnimationTrack(
          normalizeFrameTrack(data.at("tracks").at("frame")), duration);
    }
  }
  frameTrack.validateFrames(result.images.size());

  result.timeline = render::AnimationClip(duration, data.value("loop", false),
                                          {{"frame", std::move(frameTrack)}});
  if (data.contains("opacity")) {
    result.opacity = readAnimationTrack(data.at("opacity"), duration);
  }
  return result;
}

Action readAction(const Json &data, Images &images,
                  const std::unordered_map<std::string, SpriteClip> &clips) {
  Action action;

  if (data.contains("frames") || data.contains("images") ||
      data.contains("tracks")) {
    action.sprites = readSprites(data, images);
  } else if (const auto clip = clips.find(data.value("clip", std::string{}));
             clip != clips.end()) {
    action.sprites = clip->second;
    if (data.contains("loop")) {
      action.sprites.timeline.setLoop(data.at("loop"));
    }
  }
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

Layer readLayer(const Json &data, Images &images,
                const std::unordered_map<std::string, SpriteClip> &clips,
                const SpriteClip &fallback) {
  Layer layer;
  layer.weight = std::clamp(data.value("weight", 1.f), 0.f, 1.f);
  layer.blend = data.contains("blend") ? animation::blend(data)
                                       : (data.value("additive", false)
                                              ? render::BlendMode::Add
                                              : render::BlendMode::Alpha);
  layer.transitions = transitions(data);

  if (const auto actions = data.find("actions"); actions != data.end()) {
    for (const auto &[id, definition] : actions->items()) {
      layer.actions.emplace(id, readAction(definition, images, clips));
    }
  }

  if (layer.actions.empty()) {
    Action idle;
    if (const auto image = data.find("image"); image != data.end()) {
      idle.sprites = still(images.resolve(image->get<std::string>()));
    } else {
      idle.sprites = fallback;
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

  layer.starts = std::move(starts);
  return layer;
}
} // namespace

DecorationClip readDecoration(const DecorationEntry &entry) {
  const auto definition = readJson(entry.descriptor);
  Images images{entry.descriptor.parent(), {}, {}};
  DecorationClip data;
  std::optional<std::size_t> fallbackId;

  if (!entry.thumbnail.empty()) {
    fallbackId = images.index(entry.thumbnail);
  }

  std::vector<Layer> definitions;
  const auto loadAnchor = [&](const char *key, std::array<float, 3> &axes) {
    if (const auto value = definition.find(key); value != definition.end()) {
      for (std::size_t i = 0; i < std::min(value->size(), axes.size()); ++i) {
        axes[i] = value->at(i).get<float>();
      }
    }
  };
  loadAnchor("titlePosition", data.anchors.title);
  loadAnchor("backgroundPosition", data.anchors.background);

  if (const auto transforms = definition.find("spriteTransforms");
      transforms != definition.end()) {
    for (const auto &[file, transform] : transforms->items()) {
      const auto image = images.resolve(file);
      data.quads.emplace(image, transform.get<ui::DecorationQuad>());
    }
  }
  std::unordered_map<std::string, SpriteClip> clips;
  SpriteClip fallback;

  if (const auto values = definition.find("clips");
      values != definition.end()) {
    const auto addClip = [&](const std::string &name, const Json &clip) {
      auto frames = readSprites(clip, images);
      if (fallback.images.empty()) {
        fallback = frames;
        fallback.timeline.setLoop(clip.value("loop", true));
      }
      clips.emplace(name, std::move(frames));
    };
    if (values->is_object()) {
      for (const auto &[name, clip] : values->items()) {
        addClip(name, clip);
      }
    } else if (values->is_array()) {
      for (const auto &clip : *values) {
        addClip(clip.at("name").get<std::string>(), clip);
      }
    } else {
      throw std::invalid_argument(
          "decoration clips must be an object or array");
    }
  }

  if (const auto list = definition.find("images");
      list != definition.end() && !list->empty()) {
    auto image = images.resolve(list->front().get<std::string>());
    fallbackId = image;
    if (fallback.images.empty()) {
      fallback = still(image);
    }
  }

  if (const auto layers = definition.find("layers");
      layers != definition.end() && !layers->empty()) {
    for (const auto &layer : *layers) {
      definitions.push_back(readLayer(layer, images, clips, {}));
    }
  } else {
    definitions.push_back(readLayer(definition, images, clips, fallback));
  }
  data.images = std::move(images.files);
  data.animation =
      std::make_unique<Animation>(std::move(definitions), fallbackId);
  return data;
}
} // namespace dnx
