#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>
#include <utility>

#include <dnx/ui/decoration_animation.h>

namespace dnx::ui::decoration {
namespace {
struct Player : Layer {
  Player(Layer layer, std::mt19937 &rng) : Layer(std::move(layer)) {
    if (starts.empty()) {
      throw std::invalid_argument("Decoration layer without an initial action");
    }
    enter(starts[std::uniform_int_distribution<std::size_t>(0, starts.size() -
                                                                   1)(rng)],
          rng);
  }

  std::unordered_map<std::string, int> parameters;
  std::string active;
  std::string trigger;
  render::AnimationPlayer player;
  int afterCycles = 0;
  int pendingEvent = -1;
  std::optional<std::size_t> fadingImage;
  double fadeRemaining = 0;
  double fadeDuration = 0;

  std::optional<std::size_t> image() const {
    if (active.empty()) {
      return {};
    }
    const auto &action = actions.at(active);
    if (action.sprites.images.empty()) {
      return {};
    }
    const auto frame =
        action.sprites.timeline.frame(player.elapsed(), action.speed < 0);
    return action.sprites.images.at(frame);
  }

  float opacity() const {
    if (active.empty()) {
      return 0;
    }
    const auto &action = actions.at(active);
    const double t = action.sprites.timeline.localTime(player.elapsed());
    return std::clamp(action.sprites.opacity.sample(t), 0.f, 1.f);
  }

  void enter(const std::string &id, std::mt19937 &rng) {
    active = id;
    player.seek();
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
    const auto outgoing = image();
    const double speed = std::abs(action.speed);
    const double blend =
        rule.blendInCycles
            ? (speed > 0 ? rule.blend * action.duration() / speed : 0)
            : rule.blend;
    // Keep the previous visible pose through instantaneous selector states.
    if (outgoing) {
      fadingImage = blend > 0 ? outgoing : std::nullopt;
      fadeRemaining = fadeDuration = blend;
    }
    enter(target, rng);
    return true;
  }

  bool matches(std::span<const Condition> conditions, bool moving,
               bool collision) const {
    return std::ranges::all_of(conditions, [&](const Condition &condition) {
      using Comparison = Condition::Comparison;
      const auto &name = condition.parameter;

      if (condition.op == Comparison::Flag) {
        const bool value = name == "Moving"      ? moving
                           : name == "Collision" ? collision
                                                 : name == trigger;
        return value == (condition.expected != 0);
      }

      const auto found = parameters.find(name);
      const double value = found == parameters.end() ? 0 : found->second;

      switch (condition.op) {
      case Comparison::Equal:
        return value == condition.expected;
      case Comparison::Greater:
        return value > condition.expected;
      case Comparison::Less:
        return value < condition.expected;
      case Comparison::Different:
        return value != condition.expected;
      default:
        return false;
      }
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
      const double previous = player.elapsed();
      player.advance(dt, std::abs(action.speed));
      const double elapsed = player.elapsed();
      dt = 0;
      const double duration = action.duration();
      const auto ready = [&](double at) {
        if (duration == 0 || at <= 0) {
          return true;
        }
        if (!action.sprites.timeline.loops() || at > 1) {
          return elapsed >= at * duration;
        }
        return player.crossed(at * duration, duration);
      };
      const auto atExit = [&](const Transition &rule) {
        if (!rule.at || duration == 0) {
          return true;
        }
        const double exit = *rule.at;
        if (action.sprites.timeline.loops() && exit <= 1) {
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

} // namespace
struct Animation::Data {
  std::mt19937 rng{std::random_device{}()};
  std::vector<Player> layers;
  std::vector<Sprite> sprites;
  std::optional<std::size_t> fallback;
  bool moving = false;
  bool collision = false;
};

Animation::Animation(std::vector<Layer> layers,
                     std::optional<std::size_t> fallback)
    : data_(std::make_unique<Data>()) {
  data_->fallback = fallback;
  data_->layers.reserve(layers.size());
  for (auto &layer : layers) {
    data_->layers.emplace_back(std::move(layer), data_->rng);
  }
  update(0);
}

Animation::~Animation() = default;
std::span<const Sprite> Animation::sprites() const { return data_->sprites; }

void Animation::update(double seconds, bool moving, bool edge) {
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
      data.sprites.push_back({*layer.fadingImage,
                              layer.weight * static_cast<float>(offset),
                              layer.blend});
    }

    if (const auto image = layer.image(); image) {
      data.sprites.push_back(
          {*image,
           layer.weight * layer.opacity() * static_cast<float>(1 - offset),
           layer.blend});
    }
  }

  if (collisionConsumed) {
    data.collision = false;
  }

  if (data.sprites.empty() && data.fallback) {
    data.sprites.push_back({*data.fallback, 1.f, render::BlendMode::Alpha});
  }
}

} // namespace dnx::ui::decoration
