#include "dnx/playfield_assets.h"
#include "assets/animation_values.h"
#include "dnx/animation_reader.h"
#include "dnx/gameplay_theme.h"
#include "dnx/hud_strips.h"
#include "dnx/json.h"
#include "dnx/particles.h"
#include <utility>

namespace dnx {
namespace {
enum class NoteTiming { Progress, Seconds, LoopableSeconds };

render::AnimationClip loadNoteClip(const GameplayTheme &theme,
                                   std::string_view key,
                                   NoteTiming timing = NoteTiming::Progress) {
  return theme.load(key, [&](const ResourceId &file) {
    const auto data = readAnimationJson(file);
    for (const auto &[name, value] : data.items()) {
      if (name != "duration" && name != "loop" && name != "tracks")
        throw std::invalid_argument("unsupported note animation field: " +
                                    name);
    }
    auto clip = readAnimationClip(data);
    if ((timing == NoteTiming::Progress && clip.duration() != 1) ||
        (timing != NoteTiming::LoopableSeconds && clip.loops()))
      throw std::invalid_argument("invalid note animation timing");
    for (const auto &[name, track] : clip.tracks()) {
      if (name == "opacity")
        track.validateValues(0, 1);
      else if (name == "color.r" || name == "color.g" || name == "color.b")
        track.validateValues(0, 16);
      else
        throw std::invalid_argument("unsupported note animation track: " +
                                    name);
    }
    return clip;
  });
}

} // namespace

render::TextureView PlayfieldAssets::keep(render::Texture image) {
  textures_.push_back(std::move(image));
  return textures_.back().view();
}

game::FieldAnimations loadFieldAnimations() {
  game::FieldAnimations animations;
  animations.cue = readAnimationClip(
      readAnimationJson(gameAssets / "data/hud/side_cue.json"));
  animations.cue.track("line");
  animations.cue.track("black");
  const auto data = readAnimationJson(gameAssets / "data/hud/background.json");
  data.at("colors").get_to(animations.colors);
  data.at("opacity").get_to(animations.opacity);
  animations.midpoint = data.at("midpoint");
  animations.beat = readAnimationClip(data);
  animations.beat.track("pulse");
  if (!(animations.midpoint > 0 && animations.midpoint < 1))
    throw std::invalid_argument("invalid background animation");
  return animations;
}
void PlayfieldAssets::loadField(Renderer &renderer, const GameplayTheme &theme,
                                const game::FieldLayout &layout) {
  auto &field = visuals_.field;
  auto piano =
      loadJudgmentLine(renderer, theme, false, layout.pianoLine.size.x);
  field.edges.pianoTop = layout.pianoLine.center.y - piano.halfThickness;
  field.sideRect = layout.sideLine;
  const float inset = field.sideRect.bottomInset(field.edges.pianoTop);
  field.sideRect.center.y -= inset / 2;
  field.sideRect.size.y -= inset;
  auto side = loadJudgmentLine(renderer, theme, true, field.sideRect.size.y);
  field.edges.sideInnerX = field.sideRect.center.x - side.halfThickness;
  field.pianoLine = keep(std::move(piano.image));
  field.sideLine = keep(std::move(side.image));
  auto [body, frame] =
      theme.group<2>(renderer, "layout.slider", {"body", "frame"});
  field.sliderBody = keep(std::move(body));
  field.sliderFrame = keep(std::move(frame));
}
void PlayfieldAssets::loadNotes(Renderer &renderer, const GameplayTheme &theme,
                                bool chordCue) {
  auto &notes = visuals_.notes;
  notes.style = theme.notes;
  const auto strip = [&](std::string_view key) {
    auto [left, body, right] =
        theme.group<3>(renderer, key, {"left", "body", "right"});
    return game::NoteStrip{keep(std::move(left)), keep(std::move(body)),
                           keep(std::move(right))};
  };
  const auto rails = [&](std::string_view key) {
    auto [left, right] = theme.group<2>(renderer, key, {"left", "right"});
    return std::array{keep(std::move(left)), keep(std::move(right))};
  };
  if (!notes.holdPattern.valid()) {
    notes.piano = loadNoteClip(theme, "animations.notes.approach.piano");
    notes.sideTap = loadNoteClip(theme, "animations.notes.approach.sideTap");
    notes.sideChain =
        loadNoteClip(theme, "animations.notes.approach.sideChain");
    notes.sideHold = loadNoteClip(theme, "animations.notes.approach.sideHold");
    notes.exit = loadNoteClip(theme, "animations.notes.exit");
    notes.holding = loadNoteClip(theme, "animations.notes.holding",
                                 NoteTiming::LoopableSeconds);
    notes.holdMiss =
        loadNoteClip(theme, "animations.notes.holdMiss", NoteTiming::Seconds);
    notes.holdPattern = keep(theme.image(renderer, "notes.hold.pattern"));
    notes.tap = strip("notes.tap.normal");
    notes.chain = strip("notes.chain.normal");
    notes.chainEmblem = keep(theme.image(renderer, "notes.chain.emblem"));
    notes.holdHead = strip("notes.hold.head");
    notes.holdTail = strip("notes.hold.tail");
    notes.holdRails = rails("notes.hold.rails");
  }
  if (chordCue && !notes.holdChordFill.valid()) {
    notes.tapChord = strip("notes.tap.chord");
    notes.holdChordHead = strip("notes.hold.headChord");
    notes.holdChordRails = rails("notes.hold.railsChord");
    notes.holdChordFill = keep(theme.image(renderer, "notes.hold.chordFill"));
  }
}
void PlayfieldAssets::loadHits(Renderer &renderer, const GameplayTheme &theme) {
  auto &hits = visuals_.hits;
  const auto particles = [&](ParticleAsset asset) {
    return game::HitParticles{keep(std::move(asset.texture)),
                              std::move(asset.profile)};
  };
  AnimationLoader loader(renderer);
  const auto readFlash = [&](const ResourceId &file, bool mixer) {
    const auto assets = loader.load(file);
    game::Flash flash;
    flash.clip = readAnimationClip(assets.definition);
    if (flash.clip.loops() || flash.clip.duration() > 5)
      throw std::invalid_argument("invalid hit flash duration");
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
  hits.flash =
      theme.load("animations.flash.normal", [&](const ResourceId &file) {
        return readFlash(file, false);
      });
  hits.mixerFlash =
      theme.load("animations.flash.mixer",
                 [&](const ResourceId &file) { return readFlash(file, true); });
  const auto loadPair = [&](std::string_view key, ParticleMode mode) {
    return theme.load(key, [&](const ResourceId &file) {
      const auto assets = loader.load(file);
      auto piano = particles(readParticles(assets, mode));
      auto pad = piano;
      const auto &side = assets.definition.at("pad");
      readParticleVariant(pad.profile, side, mode);
      return std::array{std::move(piano), std::move(pad)};
    });
  };
  hits.perfect = loadPair("animations.hit.perfect", ParticleMode::Burst);
  hits.good = loadPair("animations.hit.good", ParticleMode::Burst);
  hits.hold = loadPair("animations.hit.hold", ParticleMode::Continuous);
  hits.mixer = theme.load("animations.hit.mixer", [&](const ResourceId &file) {
    return particles(readParticles(loader.load(file), ParticleMode::Burst));
  });
}

} // namespace dnx
