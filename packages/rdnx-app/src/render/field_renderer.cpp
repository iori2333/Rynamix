#include "dnx/field_renderer.h"
#include "dnx/gameplay_theme.h"
#include "dnx/hud_strips.h"
#include "dnx/json.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace dnx {
namespace {
enum class Axis { X, Y };

struct ColorStop {
  float position;
  SDL_FColor color;
};

template <std::size_t Count>
void drawStrip(Renderer &renderer, const FieldRect &rect, Axis axis,
               const std::array<ColorStop, Count> &stops, bool mirror = false,
               float brightness = 1, float bottomInset = 0) {
  const float direction = mirror ? -1.f : 1.f;
  const float scale = renderer.logicalH() / 1080.f;
  auto position = [&](float x, float y) {
    const float worldX = rect.center.x + (x - .5f) * rect.size.x;
    const float worldY = rect.center.y + (y - .5f) * rect.size.y +
                         (1 - y) * bottomInset;
    return SDL_FPoint{(960.f + direction * worldX) * scale,
                      (540.f - worldY) * scale};
  };
  std::array<SDL_Vertex, 2 * Count> vertices;
  std::array<int, 6 * (Count - 1)> indices;
  for (std::size_t i = 0; i < Count; ++i) {
    const auto &[at, tint] = stops[i];
    const SDL_FColor color{tint.r * brightness, tint.g * brightness,
                           tint.b * brightness, tint.a};
    const auto first = axis == Axis::X ? position(at, 0) : position(0, at);
    const auto second = axis == Axis::X ? position(at, 1) : position(1, at);
    vertices[2 * i] = {first, color, {}};
    vertices[2 * i + 1] = {second, color, {}};
  }
  for (std::size_t i = 0; i + 1 < Count; ++i) {
    const int first = static_cast<int>(2 * i);
    const std::array quad{first,     first + 1, first + 2,
                          first + 1, first + 3, first + 2};
    std::ranges::copy(quad, indices.begin() + 6 * i);
  }
  SDL_RenderGeometry(renderer.handle(), nullptr, vertices.data(),
                     vertices.size(), indices.data(), indices.size());
}

float bottomInsetTo(const FieldRect &rect, float worldY) {
  const float bottom = rect.center.y - rect.size.y / 2;
  return std::clamp(worldY - bottom, 0.f, rect.size.y);
}

void drawLine(Renderer &renderer, const Texture &image, const FieldRect &rect,
              NoteSide side, float brightness = 1) {
  const float half =
      (side == NoteSide::Center ? rect.size.x : rect.size.y) * .5f;
  const float radius = image.h * .5f;
  renderer.drawStripPart(image, side, rect.center, {-half, radius},
                         {half, -radius},
                         {brightness, brightness, brightness, 1});
}
} // namespace

void FieldRenderer::loadAnimations() {
  cueAnimation_ =
      AnimationClip::read(readAnimationJson(gameAssets / "data/hud/side_cue.json"));
  cueAnimation_.track("line");
  cueAnimation_.track("black");
  const auto data = readAnimationJson(gameAssets / "data/hud/background.json");
  data.at("colors").get_to(colors_);
  data.at("opacity").get_to(opacity_);
  midpoint_ = data.at("midpoint");
  beatAnimation_ = AnimationClip::read(data);
  beatAnimation_.track("pulse");
  if (!(midpoint_ > 0 && midpoint_ < 1))
    throw std::invalid_argument("invalid background animation");
}
void FieldRenderer::load(Renderer &renderer, const GameplayTheme &theme,
                         const Layout &layout) {
  auto piano =
      loadJudgmentLine(renderer, theme, false, layout.pianoLine.size.x);
  edges_.pianoTop = layout.pianoLine.center.y + piano.halfThickness;
  sideRect_ = layout.sideLine;
  const float inset = bottomInsetTo(sideRect_, edges_.pianoTop);
  sideRect_.center.y += inset / 2;
  sideRect_.size.y -= inset;
  auto side = loadJudgmentLine(renderer, theme, true, sideRect_.size.y);
  edges_.sideInnerX = sideRect_.center.x - side.halfThickness;
  pianoLine_ = std::move(piano.image);
  sideLine_ = std::move(side.image);
  auto [body, frame] =
      theme.group<2>(renderer, "layout.slider", {"body", "frame"});
  sliderBody_ = std::move(body);
  sliderFrame_ = std::move(frame);
}
void FieldRenderer::update(const Chart &chart, double now, double dt,
                           const ViewerSettings &settings,
                           std::array<bool, 2> automaticMixers) {
  const double lead =
      .5 / normalizedDropSpeed(settings.scrollSpeed, chart.barPerMin);
  if (chart.leftRegion != RegionType::None) {
    cues_[0].update(chart.notesLeft, now, dt, lead);
  }
  if (chart.rightRegion != RegionType::None) {
    cues_[1].update(chart.notesRight, now, dt, lead);
  }
  if (automaticMixers[0] && chart.leftRegion == RegionType::Mixer) {
    sliderY_[0] = clampMixerSliderY(
        mixerSliderStep(sliderY_[0], chart.notesLeft, now, dt));
  }
  if (automaticMixers[1] && chart.rightRegion == RegionType::Mixer) {
    sliderY_[1] = clampMixerSliderY(
        mixerSliderStep(sliderY_[1], chart.notesRight, now, dt));
  }
}
void FieldRenderer::seek(const Chart &chart, double now,
                         const ViewerSettings &settings,
                         std::array<bool, 2> automaticMixers) {
  const double lead =
      .5 / normalizedDropSpeed(settings.scrollSpeed, chart.barPerMin);
  const double start = std::min(now, static_cast<double>(chart.timeOffset));
  cues_[0].reset(chart.notesLeft, start, lead);
  cues_[1].reset(chart.notesRight, start, lead);
  sliderY_ = {};
  const double seconds = audioSeconds(now, chart);
  constexpr double tick = 1.0 / 60;
  for (double elapsed = 0; elapsed < seconds; elapsed += tick) {
    update(chart, chartBars(elapsed, chart), std::min(tick, seconds - elapsed),
           settings, automaticMixers);
  }
}
void FieldRenderer::setSliderY(NoteSide side, float worldY) {
  sliderY_[side == NoteSide::Left ? 0 : 1] = clampMixerSliderY(worldY);
}
void FieldRenderer::draw(Renderer &renderer, const Layout &layout,
                         const Chart &chart, double now, Judgment judgment,
                         bool apFcIndicator) const {
  if (!apFcIndicator) {
    judgment = Judgment::Perfect;
  }
  const auto pulse = beatAnimation_.sample("pulse", now);
  const auto &rgb = colors_[static_cast<std::size_t>(judgment)];
  const auto color = [&](float alpha) {
    return SDL_FColor{rgb[0], rgb[1], rgb[2], alpha * pulse};
  };
  drawStrip(renderer, layout.beatGlow, Axis::Y,
            std::array{ColorStop{0, color(opacity_[0])},
                       ColorStop{midpoint_, color(opacity_[1])},
                       ColorStop{1, color(opacity_[2])}});
  const SDL_FColor shade{0, 0, 0, layout.shadeOpacity};
  const std::array solidShade{ColorStop{0, shade}, ColorStop{1, shade}};
  drawStrip(renderer, layout.bottomShade, Axis::Y, solidShade);
  const float pianoCoreTop = edges_.pianoTop;
  for (bool left : {true, false}) {
    const auto region = left ? chart.leftRegion : chart.rightRegion;
    if (region == RegionType::None) {
      continue;
    }
    const auto cue = cues_[left ? 0 : 1].frame(cueAnimation_);
    if (cue.black) {
      drawStrip(renderer, layout.sideShade, Axis::X, solidShade, left, 1,
                bottomInsetTo(layout.sideShade, pianoCoreTop));
    }
    drawLine(renderer, sideLine_, sideRect_,
             left ? NoteSide::Left : NoteSide::Right, cue.line);
  }
  drawLine(renderer, pianoLine_, layout.pianoLine, NoteSide::Center);
}
void FieldRenderer::drawSliders(Renderer &renderer, const Layout &layout,
                                const Chart &chart, SliderLayer layer) const {
  for (const bool left : {true, false}) {
    const auto region = left ? chart.leftRegion : chart.rightRegion;
    if (region == RegionType::Mixer) {
      const float x = layout.sideLine.center.x;
      const Point origin{left ? -x : x,
                         sliderY_[left ? 0 : 1]};
      const Point size{layout.mixerSliderSize.x * (left ? -1 : 1),
                       layout.mixerSliderSize.y};
      const auto &image =
          layer == SliderLayer::Body ? sliderBody_ : sliderFrame_;
      renderer.drawWorldTexture(image, origin, size);
    }
  }
}

} // namespace dnx
