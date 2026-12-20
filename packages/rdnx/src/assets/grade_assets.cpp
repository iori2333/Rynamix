#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <utility>

#include <dnx/grade_assets.h>
#include <dnx/particles.h>
#include <dnx/theme.h>
#include "assets/animation_values.h"

namespace dnx {
const ui::GradeBadge &GradeAssets::badge(ThemeLoader &loader, Grade grade) {
  const auto &theme = loader.theme();

  if (themeId_ != theme.id) {
    badges_.clear();
    themeId_ = theme.id;
  }

  if (const auto it = badges_.find(grade); it != badges_.end()) {
    return it->second;
  }

  const auto symbol = std::string(1, std::to_underlying(grade));
  auto loaded =
      theme.load("animations.grade." + symbol, [&](const ResourceId &file) {
        const auto assets = loader.animation(file);
        const auto &data = assets.definition;
        ui::GradeBadge badge;
        auto particles = readParticles(assets);
        badge.glow = std::move(particles.texture);
        badge.profile = std::move(particles.profile);
        badge.image = *assets.textures.at("badge");
        badge.referenceSize = animation::number(data.at("referenceSize"), 1);
        const auto offset = animation::point(data.at("glowOffset"));
        badge.glowOffset = {offset.x, offset.y};
        badge.glowScale = animation::number(data.at("glowScale"), 0);
        badge.prewarm = data.at("prewarm").get<bool>();
        badge.blend = animation::blend(data);
        badge.textWhiteMix = animation::number(data.at("textWhiteMix"), 0, 1);

        if (const auto emitters = data.find("emitters");
            emitters != data.end()) {
          if (!emitters->is_object() || emitters->size() > 16) {
            throw std::invalid_argument("invalid grade badge emitters");
          }
          for (const auto &[name, item] : emitters->items()) {
            if (name.empty() || !item.is_object()) {
              throw std::invalid_argument("invalid grade badge emitter");
            }
            const auto textureKey = item.at("texture").get<std::string>();
            if (textureKey.empty()) {
              throw std::invalid_argument(
                  "missing grade badge emitter texture");
            }
            ui::GradeBadge::Layer layer;
            layer.texture = *assets.textures.at(textureKey);
            layer.profile = readParticleProfile(item, ParticleMode::Continuous,
                                                &badge.profile);
            layer.order = item.value("order", 0);
            if (item.contains("glowOffset")) {
              const auto layerOffset = animation::point(item.at("glowOffset"));
              layer.glowOffset = {layerOffset.x, layerOffset.y};
            } else {
              layer.glowOffset = badge.glowOffset;
            }
            layer.glowScale = item.contains("glowScale")
                                  ? animation::number(item.at("glowScale"), 0)
                                  : badge.glowScale;
            layer.prewarm = item.contains("prewarm")
                                ? item.at("prewarm").get<bool>()
                                : badge.prewarm;
            layer.blend =
                item.contains("blend") ? animation::blend(item) : badge.blend;
            badge.extraLayers.push_back(std::move(layer));
          }
          std::ranges::stable_sort(badge.extraLayers, {},
                                   &ui::GradeBadge::Layer::order);
        }

        return badge;
      });
  return badges_.emplace(grade, std::move(loaded)).first->second;
}
} // namespace dnx
