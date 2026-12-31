#include <array>
#include <stdexcept>
#include <string_view>
#include <utility>

#include <dnx/playfield_assets.h>
#include <dnx/theme.h>

namespace dnx {

render::TextureView PlayfieldAssets::keep(render::Texture image) {
  textures_.push_back(std::move(image));
  return textures_.back().view();
}

render::AnimationComposition PlayfieldAssets::keep(AnimationAsset asset) {
  auto comp = asset.take();
  animations_.push_back(std::move(asset));
  return comp;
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
  const auto strip = [&](std::string_view key,
                         render::Image::VerticalMargins *bodyMargins =
                             nullptr) {
    return loader.buildGroup<3>(
        key, {"left", "body", "right"}, [&](const auto &images) {
          if (bodyMargins) {
            *bodyMargins = images[1].translucentVerticalMargins();
          }
          return game::NoteStrip{keep(loader.device().upload(images[0])),
                                 keep(loader.device().upload(images[1])),
                                 keep(loader.device().upload(images[2]))};
        });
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
    render::Image::VerticalMargins headMargins{};
    render::Image::VerticalMargins tailMargins{};
    notes.holdHead = strip("notes.hold.head", &headMargins);
    notes.holdTail = strip("notes.hold.tail", &tailMargins);
    notes.holdHeadFillInset = static_cast<float>(headMargins.top);
    notes.holdTailFillInset = static_cast<float>(tailMargins.bottom);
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

  const auto validateFlash = [](const render::AnimationComposition &comp) {
    if (comp.loop || !(comp.duration > 0 && comp.duration <= 5)) {
      throw std::invalid_argument("invalid hit flash duration");
    }
  };

  hits.flash = loader.theme().load(
      "animations.flash.normal", [&](const ResourceId &file) {
        const auto assets = loader.animation(file);
        std::array<std::array<render::AnimationComposition, 3>, 2> result;
        constexpr std::array<std::string_view, 3> names{"perfect", "good",
                                                        "miss"};
        for (std::size_t i = 0; i < 3; ++i) {
          auto piano = loader.readAnimation(assets, {names[i]});
          validateFlash(piano.composition());
          result[0][i] = keep(std::move(piano));

          const std::string padSpecific = "pad." + std::string(names[i]);
          auto pad =
              loader.readAnimation(assets, {names[i], "pad", padSpecific});
          validateFlash(pad.composition());
          result[1][i] = keep(std::move(pad));
        }
        return result;
      });

  hits.mixerFlash = loader.theme().load(
      "animations.flash.mixer", [&](const ResourceId &file) {
        auto asset = loader.loadAnimation(file);
        validateFlash(asset.composition());
        return keep(std::move(asset));
      });

  const auto loadPair = [&](std::string_view key) {
    return loader.theme().load(key, [&](const ResourceId &file) {
      const auto assets = loader.animation(file);
      return std::array{keep(loader.readAnimation(assets)),
                        keep(loader.readAnimation(assets, {"pad"}))};
    });
  };

  hits.perfect = loadPair("animations.hit.perfect");
  hits.good = loadPair("animations.hit.good");
  hits.hold = loadPair("animations.hit.hold");
  hits.mixer = keep(loader.loadAnimation("animations.hit.mixer"));
}

} // namespace dnx
