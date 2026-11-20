#include "dnx/bga.h"
#include "bga_particles.h"
#include "dnx/bga_mesh_scene.h"
#include "dnx/json.h"
#include <algorithm>
#include <cmath>
#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string_view>
#include <unordered_map>

namespace dnx {
namespace {
BgaCurve readCurve(const nlohmann::json &data) {
  BgaCurve curve;
  if (data.is_object()) {
    curve.rate = data.at("rate");
    curve.samples = data.at("values").get<std::vector<float>>();
    return curve;
  }
  for (const auto &key : data) {
    BgaKey value{key.at(0), key.at(1)};
    if (key.size() >= 3 && key.at(2).is_string()) {
      value.interpolation = BgaInterpolation::Step;
      value.incoming = key.size() == 4 ? key.at(3).get<float>() : 0;
    } else if (key.size() == 4) {
      value.incoming = key.at(2);
      value.outgoing = key.at(3);
      value.interpolation = BgaInterpolation::Hermite;
    }
    curve.keys.push_back(value);
  }
  return curve;
}
} // namespace

float BgaCurve::sample(double time) const {
  if (!samples.empty()) {
    const double frame =
        std::clamp(time * rate, 0.0, static_cast<double>(samples.size() - 1));
    const auto left = static_cast<std::size_t>(frame);
    return std::lerp(samples[left],
                     samples[std::min(left + 1, samples.size() - 1)],
                     static_cast<float>(frame - left));
  }
  const auto right = std::ranges::upper_bound(keys, time, {}, &BgaKey::time);
  if (right == keys.begin()) {
    return right->value;
  }
  const auto &left = *std::prev(right);
  if (right == keys.end() || left.interpolation == BgaInterpolation::Step) {
    return left.value;
  }
  const float duration = static_cast<float>(right->time - left.time);
  const float t = static_cast<float>((time - left.time) / duration);
  if (left.interpolation == BgaInterpolation::Linear) {
    return std::lerp(left.value, right->value, t);
  }
  const float t2 = t * t, t3 = t2 * t;
  return (2 * t3 - 3 * t2 + 1) * left.value +
         (t3 - 2 * t2 + t) * duration * left.outgoing +
         (-2 * t3 + 3 * t2) * right->value +
         (t3 - t2) * duration * right->incoming;
}

void Bga::load(Renderer &renderer, const ResourceId &file) {
  clear();
  const auto data = readJson(file);
  if (data.at("version") != 1) {
    throw std::invalid_argument("Unsupported BGA version");
  }
  if (data.contains("camera")) {
    meshScene_ = std::make_shared<BgaMeshScene>(renderer, file, data);
    return;
  }
  bars_ = data.at("clock") == "bars";
  barRate_ = data.value("barRate", 1.0);
  constexpr std::array<std::string_view, PropertyCount> names{
      "x",           "y",           "z",           "scaleX",     "scaleY",
      "rotation",    "red",         "green",       "blue",       "alpha",
      "visible",     "scaleZ",      "rotationX",   "rotationY",  "rotationZ",
      "quaternionX", "quaternionY", "quaternionZ", "quaternionW"};
  std::vector<std::shared_ptr<const BgaCurve>> signals;
  for (const auto &signal : data.value("signals", nlohmann::json::array())) {
    signals.push_back(std::make_shared<BgaCurve>(readCurve(signal)));
  }
  const auto readTracks = [&](const nlohmann::json &entry) {
    std::vector<Track> tracks;
    for (const auto &[property, keys] : entry.items()) {
      const auto found = std::ranges::find(names, property);
      if (found == names.end()) {
        throw std::invalid_argument("Unknown BGA property: " + property);
      }
      const auto target = static_cast<Property>(found - names.begin());
      if (keys.is_object() && keys.contains("signal")) {
        Track track{};
        track.property = target;
        track.curve = signals.at(keys.at("signal").get<std::size_t>());
        track.scale = keys.value("scale", 1.f);
        track.offset = keys.value("offset", 0.f);
        tracks.push_back(std::move(track));
      } else {
        const bool timed = keys.is_object() && keys.contains("keys");
        Track track{};
        track.property = target;
        track.curve = std::make_shared<BgaCurve>(
            readCurve(timed ? keys.at("keys") : keys));
        if (timed) {
          const auto clock = keys.at("clock").get<std::string>();
          if (clock == "bars") {
            track.clock = Track::Clock::Bars;
          } else if (clock == "seconds") {
            track.clock = Track::Clock::Seconds;
          } else if (clock == "audioBars") {
            track.clock = Track::Clock::AudioBars;
          } else {
            throw std::invalid_argument("Unknown BGA track clock: " + clock);
          }
          track.speed = keys.value("speed", 1.0);
          track.loop = keys.value("loop", 0.0);
          if (keys.contains("start")) {
            track.start = keys.at("start").get<double>();
          }
        }
        tracks.push_back(std::move(track));
      }
    }
    return tracks;
  };
  for (const auto &entry : data.value("nodes", nlohmann::json::array())) {
    Node node{};
    const auto position = entry.at("position").get<std::array<float, 3>>();
    const auto scale = entry.at("scale").get<std::array<float, 3>>();
    const auto quaternion = entry.at("quaternion").get<std::array<float, 4>>();
    node.pose[X] = position[0];
    node.pose[Y] = position[1];
    node.pose[Z] = position[2];
    node.pose[ScaleX] = scale[0];
    node.pose[ScaleY] = scale[1];
    node.pose[ScaleZ] = scale[2];
    node.pose[QuaternionX] = quaternion[0];
    node.pose[QuaternionY] = quaternion[1];
    node.pose[QuaternionZ] = quaternion[2];
    node.pose[QuaternionW] = quaternion[3];
    node.pose[Visible] = entry.at("visible").get<bool>() ? 1.f : 0.f;
    node.euler = entry.contains("euler");
    if (node.euler) {
      const auto euler = entry.at("euler").get<std::array<float, 3>>();
      node.pose[RotationX] = euler[0];
      node.pose[RotationY] = euler[1];
      node.pose[RotationZ] = euler[2];
    }
    node.parent = entry.at("parent");
    node.audioBars = entry.value("clock", "bars") == "audioBars";
    node.loop = entry.value("loop", 0.0);
    node.tracks = readTracks(entry.at("tracks"));
    nodes_.push_back(std::move(node));
  }
  for (const auto &entry : data.value("reactions", nlohmann::json::array())) {
    ReactionState state{entry.at("duration"),
                        entry.value("exit", 1.0),
                        entry.value("transition", 0.0),
                        {}};
    for (const auto &channel : entry.at("channels")) {
      const auto property =
          std::ranges::find(names, channel.at("property").get<std::string>());
      if (property == names.end()) {
        throw std::invalid_argument("Unknown BGA reaction property");
      }
      state.channels.push_back({channel.at("node"),
                                static_cast<Property>(property - names.begin()),
                                readCurve(channel.at("keys"))});
    }
    reactions_.push_back(std::move(state));
  }
  if (!reactions_.empty() && reactions_.size() != 3) {
    throw std::invalid_argument(
        "BGA reactions require normal, combo and miss states");
  }
  std::unordered_map<std::string, std::shared_ptr<Texture>> images;
  for (const auto &entry : data.at("layers")) {
    Layer layer;
    const auto path = file.parent() / entry.at("image").get<std::string>();
    const auto [image, inserted] = images.try_emplace(path.uri());
    if (inserted) {
      image->second = std::make_shared<Texture>(renderer.createImage(path));
    }
    layer.image = image->second;
    layer.size = {entry.at("size").at(0), entry.at("size").at(1)};
    layer.pivot = {entry.at("pivot").at(0), entry.at("pivot").at(1)};
    const auto position = entry.at("position").get<std::array<float, 3>>();
    const auto scale = entry.at("scale").get<std::array<float, 2>>();
    const auto color = entry.at("color").get<std::array<float, 4>>();
    layer.pose = {position[0],
                  position[1],
                  position[2],
                  scale[0],
                  scale[1],
                  entry.at("rotation"),
                  color[0],
                  color[1],
                  color[2],
                  color[3],
                  entry.at("visible").get<bool>() ? 1.f : 0.f};
    layer.order = entry.at("order");
    layer.loop = entry.value("loop", 0.0);
    layer.additive = entry.value("blend", "alpha") == "add";
    layer.multiply = entry.value("blend", "alpha") == "multiply";
    layer.colorMultiplier = entry.value("colorMultiplier", 1.f);
    layer.audioBars = entry.value("clock", "bars") == "audioBars";
    layer.tracks = readTracks(entry.at("tracks"));
    layer.node = entry.value("node", -1);
    if (entry.contains("particles")) {
      layer.particles = std::make_shared<BgaParticles>(entry.at("particles"));
    }
    if (entry.contains("vertices")) {
      layer.vertices = entry.at("vertices").get<decltype(layer.vertices)>();
      for (const auto &uv : entry.at("uv")) {
        layer.uv.push_back({uv.at(0), uv.at(1)});
      }
      layer.indices = entry.at("triangles").get<std::vector<int>>();
    } else {
      layer.vertices = {
          {{-layer.pivot.x * layer.size.x, (1 - layer.pivot.y) * layer.size.y,
            0}},
          {{(1 - layer.pivot.x) * layer.size.x,
            (1 - layer.pivot.y) * layer.size.y, 0}},
          {{(1 - layer.pivot.x) * layer.size.x, -layer.pivot.y * layer.size.y,
            0}},
          {{-layer.pivot.x * layer.size.x, -layer.pivot.y * layer.size.y, 0}}};
      layer.uv = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
      layer.indices = {0, 1, 2, 0, 2, 3};
    }
    if (entry.contains("stars")) {
      const auto &stars = entry.at("stars");
      layer.stars = Stars{stars.at("rate"),
                          stars.at("lifetime"),
                          stars.at("speed"),
                          stars.at("radius"),
                          stars.at("coneAngle"),
                          stars.at("length"),
                          stars.at("prewarm"),
                          stars.at("size").get<std::array<float, 2>>(),
                          stars.at("spin").get<std::array<float, 2>>(),
                          readCurve(stars.at("sizeMin")),
                          readCurve(stars.at("sizeMax")),
                          stars.at("seed"),
                          {}};
      layer.stars->particles.resize(
          static_cast<std::size_t>(
              std::ceil(layer.stars->rate * layer.stars->lifetime)) +
          1);
    }
    layers_.push_back(std::move(layer));
  }
}

void Bga::drawStars(Renderer &renderer, const Layer &layer,
                    const std::array<float, PropertyCount> &pose,
                    double seconds) {
  const auto &stars = *layer.stars;
  const double time = std::max(0.0, seconds) + stars.prewarm;
  const auto last = static_cast<std::int64_t>(std::floor(time * stars.rate));
  const auto first =
      std::max<std::int64_t>(0, static_cast<std::int64_t>(std::ceil(
                                    (time - stars.lifetime) * stars.rate)));
  for (auto index = first; index <= last; ++index) {
    const float age = static_cast<float>(time - index / stars.rate);
    const float life = age / stars.lifetime;
    auto &particle = stars.particles[static_cast<std::size_t>(index) %
                                     stars.particles.size()];
    if (particle.index != index) {
      std::mt19937 random(stars.seed + static_cast<std::uint32_t>(index));
      auto unit = [&] { return std::generate_canonical<float, 24>(random); };
      const float angle = unit() * 2 * std::numbers::pi_v<float>;
      const float cosine =
          std::lerp(std::cos(stars.coneAngle * std::numbers::pi_v<float> / 180),
                    1.f, unit());
      particle.direction = {std::cos(angle), std::sin(angle)};
      particle.radial = std::sqrt(1 - cosine * cosine);
      particle.radius = std::sqrt(unit()) * stars.radius;
      particle.length = unit() * stars.length;
      particle.size = std::lerp(stars.size[0], stars.size[1], unit());
      particle.sizeMix = unit();
      particle.spin = std::lerp(stars.spin[0], stars.spin[1], unit());
      particle.index = index;
    }
    const float distance =
        particle.radius +
        particle.radial * (particle.length + age * stars.speed);
    const float size =
        particle.size * std::lerp(stars.sizeMin.sample(life),
                                  stars.sizeMax.sample(life), particle.sizeMix);
    const float rotation = age * particle.spin;
    renderer.drawWorldTexture(
        *layer.image,
        {pose[X] + particle.direction.x * distance,
         pose[Y] + particle.direction.y * distance},
        {size, size}, {.5f, .5f}, rotation,
        {pose[Red], pose[Green], pose[Blue], pose[Alpha]});
  }
}

void Bga::draw(Renderer &renderer, double bars, double seconds,
               double audioBars, std::span<const JudgmentEvent> events) const {
  if (meshScene_) {
    meshScene_->draw(renderer, seconds);
    return;
  }
  const auto evaluate = [&](auto pose, const auto &tracks, double loop,
                            bool music, double delta = 0.0) {
    const double sampleBars = bars + delta * barRate_;
    const double sampleSeconds = seconds + delta;
    const double sampleAudioBars = audioBars + delta * barRate_;
    const double current = std::max(0.0, music   ? sampleAudioBars
                                         : bars_ ? sampleBars
                                                 : sampleSeconds);
    const double time = loop > 0 ? std::fmod(current, loop) : current;
    for (const auto &track : tracks) {
      double sampleTime = time;
      if (track.clock != Track::Clock::Inherit) {
        const double source = std::max(
            0.0, track.clock == Track::Clock::Bars      ? sampleBars
                 : track.clock == Track::Clock::Seconds ? sampleSeconds
                                                        : sampleAudioBars);
        if (track.start && source < *track.start) {
          continue;
        }
        sampleTime = source * track.speed;
        if (track.loop > 0) {
          sampleTime = std::fmod(sampleTime, track.loop);
        }
      }
      pose[track.property] =
          track.curve->sample(sampleTime) * track.scale + track.offset;
    }
    return pose;
  };
  struct WorldNode {
    glm::mat4 matrix;
    bool visible;
  };
  std::vector<std::array<float, PropertyCount>> reactionPoses;
  if (!reactions_.empty()) {
    int gesture = -1, combo = 0;
    double started = 0, normalStarted = 0;
    const auto finish = [&](double time) {
      if (gesture >= 0 &&
          time >= started +
                      reactions_[gesture].duration * reactions_[gesture].exit +
                      reactions_[gesture].transition) {
        normalStarted =
            started + reactions_[gesture].duration * reactions_[gesture].exit;
        gesture = -1;
      }
    };
    for (const auto &event : events) {
      if (event.time > bars) {
        break;
      }
      const double time = event.time - (bars - audioBars);
      finish(time);
      const bool miss = event.result == Judgment::Miss;
      combo = miss ? 0 : combo + 1;
      const int target = miss ? 2 : combo > 0 && combo % 20 == 0 ? 1 : -1;
      if (target >= 0 && target != gesture) {
        gesture = target;
        started = time;
      }
    }
    finish(audioBars);
    for (const auto &node : nodes_) {
      reactionPoses.push_back(node.pose);
    }
    const auto apply = [&](const ReactionState &state, double time,
                           auto &poses) {
      for (const auto &channel : state.channels) {
        poses.at(channel.node)[channel.property] = channel.curve.sample(time);
      }
    };
    if (gesture < 0) {
      apply(reactions_[0], std::max(0.0, audioBars - normalStarted),
            reactionPoses);
    } else {
      const auto &state = reactions_[gesture];
      const double age = audioBars - started;
      apply(state, age, reactionPoses);
      if (age > state.duration * state.exit && state.transition > 0) {
        auto normal = std::vector<std::array<float, PropertyCount>>{};
        for (const auto &node : nodes_) {
          normal.push_back(node.pose);
        }
        const double elapsed = age - state.duration * state.exit;
        apply(reactions_[0], elapsed, normal);
        const float weight = static_cast<float>(
            std::clamp(elapsed / state.transition, 0.0, 1.0));
        for (std::size_t i = 0; i < normal.size(); ++i) {
          for (std::size_t j = 0; j < PropertyCount; ++j) {
            reactionPoses[i][j] =
                std::lerp(reactionPoses[i][j], normal[i][j], weight);
          }
        }
      }
    }
  }
  std::vector<WorldNode> world;
  world.reserve(nodes_.size());
  const auto nodeMatrix = [&](const auto &node, const auto &pose) {
    auto matrix =
        glm::translate(glm::mat4(1), glm::vec3(pose[X], pose[Y], pose[Z]));
    glm::quat rotation(pose[QuaternionW], pose[QuaternionX], pose[QuaternionY],
                       pose[QuaternionZ]);
    if (node.euler) {
      rotation =
          glm::angleAxis(glm::radians(pose[RotationY]), glm::vec3(0, 1, 0)) *
          glm::angleAxis(glm::radians(pose[RotationX]), glm::vec3(1, 0, 0)) *
          glm::angleAxis(glm::radians(pose[RotationZ]), glm::vec3(0, 0, 1));
    }
    matrix *= glm::mat4_cast(glm::normalize(rotation));
    matrix =
        glm::scale(matrix, glm::vec3(pose[ScaleX], pose[ScaleY], pose[ScaleZ]));
    return matrix;
  };
  for (const auto &node : nodes_) {
    auto pose = evaluate(node.pose, node.tracks, node.loop, node.audioBars);
    if (!reactionPoses.empty()) {
      pose = reactionPoses[&node - nodes_.data()];
    }
    auto matrix = nodeMatrix(node, pose);
    bool visible = pose[Visible] > .5f;
    if (node.parent >= 0) {
      const auto &parent = world.at(node.parent);
      matrix = parent.matrix * matrix;
      visible = visible && parent.visible;
    }
    world.push_back({matrix, visible});
  }
  struct Item {
    const Layer *layer;
    std::array<float, PropertyCount> pose;
    glm::mat4 matrix;
    float depth;
  };
  std::vector<Item> items;
  items.reserve(layers_.size());
  for (const auto &layer : layers_) {
    auto pose = evaluate(layer.pose, layer.tracks, layer.loop, layer.audioBars);
    auto matrix =
        glm::translate(glm::mat4(1), glm::vec3(pose[X], pose[Y], pose[Z]));
    matrix =
        glm::rotate(matrix, glm::radians(pose[Rotation]), glm::vec3(0, 0, 1));
    matrix = glm::scale(matrix, glm::vec3(pose[ScaleX], pose[ScaleY], 1));
    if (layer.node >= 0) {
      const auto &parent = world.at(layer.node);
      if (!parent.visible) {
        continue;
      }
      matrix = parent.matrix * matrix;
    }
    if (pose[Visible] > .5f) {
      const auto center =
          matrix * glm::vec4((.5f - layer.pivot.x) * layer.size.x,
                             (.5f - layer.pivot.y) * layer.size.y, 0, 1);
      items.push_back({&layer, pose, matrix, center.z});
    }
  }
  std::ranges::stable_sort(items, [](const auto &a, const auto &b) {
    return a.layer->order != b.layer->order ? a.layer->order < b.layer->order
                                            : a.depth > b.depth;
  });
  for (const auto &[layer, pose, matrix, depth] : items) {
    SDL_SetTextureBlendMode(layer->image->tex,
                            layer->additive   ? SDL_BLENDMODE_ADD
                            : layer->multiply ? SDL_BLENDMODE_MUL
                                              : SDL_BLENDMODE_BLEND);
    if (layer->particles) {
      const double particleTime =
          layer->particles->chartClock() ? bars / barRate_ : seconds;
      layer->particles->draw(
          renderer, *layer->image,
          {pose[Red] * layer->colorMultiplier,
           pose[Green] * layer->colorMultiplier,
           pose[Blue] * layer->colorMultiplier,
           std::min(1.f, pose[Alpha] * layer->colorMultiplier)},
          particleTime, matrix, [&, nodeIndex = layer->node](double birth) {
            glm::mat4 result(1);
            for (int index = nodeIndex; index >= 0;
                 index = nodes_[index].parent) {
              const auto &node = nodes_[index];
              const auto sampled =
                  evaluate(node.pose, node.tracks, node.loop, node.audioBars,
                           birth - particleTime);
              result = nodeMatrix(node, sampled) * result;
            }
            return result;
          });
    } else if (layer->stars) {
      drawStars(renderer, *layer, pose, seconds);
    } else {
      std::vector<Point> positions;
      positions.reserve(layer->vertices.size());
      for (const auto &vertex : layer->vertices) {
        const auto point =
            matrix * glm::vec4(vertex[0], vertex[1], vertex[2], 1);
        positions.push_back({point.x, point.y});
      }
      renderer.drawWorldGeometry(
          *layer->image, positions, layer->uv, layer->indices,
          {pose[Red] * layer->colorMultiplier,
           pose[Green] * layer->colorMultiplier,
           pose[Blue] * layer->colorMultiplier,
           std::min(1.f, pose[Alpha] * layer->colorMultiplier)});
    }
  }
}
void Bga::clear() {
  meshScene_.reset();
  layers_.clear();
  nodes_.clear();
  reactions_.clear();
}
} // namespace dnx
