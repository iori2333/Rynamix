#include <algorithm>
#include <stdexcept>
#include <utility>

#include <dnx/animation_reader.h>
#include <dnx/particles.h>
#include <dnx/playfield_assets.h>
#include <dnx/theme.h>
#include "assets/animation_values.h"

namespace dnx {

render::TextureView PlayfieldAssets::keep(render::Texture image) {
  textures_.push_back(std::move(image));
  return textures_.back().view();
}

void PlayfieldAssets::loadField(ThemeLoader &loader) {
  auto &field = visuals_.field;
  const auto &colors = loader.theme().hudColors;

  field.apGlow = tint(colors.apGlow);
  field.fcGlow = tint(colors.fcGlow);
  field.missGlow = tint(colors.missGlow);

  auto piano = loader.buildGroup<6>("layout.piano",
                                    {"core.left", "core.body", "core.right",
                                     "glow.left", "glow.body", "glow.right"},
                                    [&](const auto &images) {
                                      return game::JudgmentLine::compose(
                                          loader.device(), images,
                                          canvas::width, game::field::pianoY);
                                    });
  auto side = loader.buildGroup<6>("layout.side",
                                   {"core.bottom", "core.body", "core.top",
                                    "glow.bottom", "glow.body", "glow.top"},
                                   [&](const auto &images) {
                                     return game::JudgmentLine::compose(
                                         loader.device(), images, piano.edge,
                                         game::field::sideX);
                                   });

  field.edges = {.pianoTop = piano.edge, .sideInnerX = side.edge};
  field.pianoLine = keep(std::move(piano.image));
  field.sideLine = keep(std::move(side.image));

  auto [body, frame] = loader.group<2>("layout.slider", {"body", "frame"});
  field.sliderBody = keep(std::move(body));
  field.sliderFrame = keep(std::move(frame));
}

void PlayfieldAssets::loadNotes(ThemeLoader &loader, bool chordCue) {
  auto &notes = visuals_.notes;
  notes.style = loader.theme().notes;
  const auto strip = [&](std::string_view key) {
    auto [left, body, right] = loader.group<3>(key, {"left", "body", "right"});
    return game::NoteStrip{keep(std::move(left)), keep(std::move(body)),
                           keep(std::move(right))};
  };
  const auto rails = [&](std::string_view key) {
    auto [left, right] = loader.group<2>(key, {"left", "right"});
    return std::array{keep(std::move(left)), keep(std::move(right))};
  };

  if (!notes.holdPattern.valid()) {
    auto [normal, holding] =
        loader.group<2>("notes.hold.pattern", {"normal", "holding"});
    notes.holdPattern = keep(std::move(normal));
    notes.holdingPattern = keep(std::move(holding));
    notes.tap = strip("notes.tap.normal");
    notes.chain = strip("notes.chain.normal");
    notes.chainEmblem = keep(loader.image("notes.chain.emblem"));
    notes.holdHead = strip("notes.hold.head");
    notes.holdTail = strip("notes.hold.tail");
    notes.holdRails = rails("notes.hold.rails");
  }

  if (chordCue && !notes.holdChordFill.valid()) {
    notes.tapChord = strip("notes.tap.chord");
    notes.holdChordHead = strip("notes.hold.headChord");
    notes.holdChordRails = rails("notes.hold.railsChord");
    notes.holdChordFill = keep(loader.image("notes.hold.chordFill"));
  }
}

void PlayfieldAssets::loadHits(ThemeLoader &loader) {
  auto &hits = visuals_.hits;

  const auto particles = [&](const AnimationAssets &assets, ParticleMode mode,
                             bool withPad) {
    auto primary = readParticles(assets, mode);
    game::HitParticles piano{
        keep(std::move(primary.texture)), std::move(primary.profile), {}};
    game::HitParticles pad;
    if (withPad) {
      pad = piano;
      readParticleVariant(pad.profile, assets.definition.at("pad"), mode);
    }

    const auto &data = assets.definition;
    if (const auto emitters = data.find("emitters"); emitters != data.end()) {
      if (!emitters->is_object() || emitters->size() > 16) {
        throw std::invalid_argument("invalid hit particle emitters");
      }
      for (const auto &[name, item] : emitters->items()) {
        if (name.empty() || !item.is_object()) {
          throw std::invalid_argument("invalid hit particle emitter");
        }
        const auto textureKey = item.at("texture").get<std::string>();
        if (textureKey.empty()) {
          throw std::invalid_argument("missing hit particle emitter texture");
        }
        const auto texture = keep(*assets.textures.at(textureKey));
        auto profile = readParticleProfile(item, mode, &piano.profile);
        if (mode == ParticleMode::Continuous &&
            !item.contains("releaseDuration")) {
          profile.releaseDuration = piano.profile.releaseDuration;
        }
        if (mode == ParticleMode::Burst && !item.contains("referenceWidth")) {
          profile.referenceWidth = piano.profile.referenceWidth;
        }
        const int order = item.value("order", 0);
        piano.extraLayers.push_back({texture, profile, order});
        if (withPad) {
          auto padProfile = profile;
          if (item.contains("pad")) {
            readParticleVariant(padProfile, item.at("pad"), mode);
          } else {
            readParticleVariant(padProfile, data.at("pad"), mode);
          }
          pad.extraLayers.push_back({texture, std::move(padProfile), order});
        }
      }
      std::ranges::stable_sort(piano.extraLayers, {},
                               &game::HitParticles::Layer::order);
      if (withPad) {
        std::ranges::stable_sort(pad.extraLayers, {},
                                 &game::HitParticles::Layer::order);
      }
    }

    return std::array{std::move(piano), std::move(pad)};
  };

  const auto readFlash = [&](const ResourceId &file, bool mixer) {
    const auto assets = loader.animation(file);
    game::Flash flash;
    flash.clip = readAnimationClip(assets.definition);
    if (flash.clip.loops() || flash.clip.duration() > 5) {
      throw std::invalid_argument("invalid hit flash duration");
    }
    flash.clip.track("scaleX");
    flash.clip.track("opacity");
    const auto &data = assets.definition;
    flash.pivot = animation::point(data.at("pivot"), 0, 1);
    if (mixer) {
      flash.sprites.fill({keep(*assets.textures.at("mixer")),
                          animation::point(data.at("size"), 1)});
    } else {
      flash.referenceWidth = animation::number(data.at("referenceWidth"), 1);
      flash.padYOffset = animation::number(data.at("padYOffset"));
      const auto &variants = data.at("judgments");
      const auto sprite = [&](const char *name) {
        const auto &variant = variants.at(name);
        return game::FlashSprite{keep(*assets.textures.at(name)),
                                 animation::point(variant.at("size"), 1),
                                 animation::number(variant.at("pianoYOffset")),
                                 animation::number(variant.at("padXOffset"))};
      };
      flash.sprites = {sprite("perfect"), sprite("good"), sprite("miss")};
    }
    return flash;
  };

  hits.flash = loader.theme().load(
      "animations.flash.normal",
      [&](const ResourceId &file) { return readFlash(file, false); });
  hits.mixerFlash = loader.theme().load(
      "animations.flash.mixer",
      [&](const ResourceId &file) { return readFlash(file, true); });

  const auto loadPair = [&](std::string_view key, ParticleMode mode) {
    return loader.theme().load(key, [&](const ResourceId &file) {
      return particles(loader.animation(file), mode, true);
    });
  };

  hits.perfect = loadPair("animations.hit.perfect", ParticleMode::Burst);
  hits.good = loadPair("animations.hit.good", ParticleMode::Burst);
  hits.hold = loadPair("animations.hit.hold", ParticleMode::Continuous);
  hits.mixer =
      loader.theme().load("animations.hit.mixer", [&](const ResourceId &file) {
        return particles(loader.animation(file), ParticleMode::Burst, false)[0];
      });
}

} // namespace dnx
