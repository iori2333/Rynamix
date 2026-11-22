#include "dnx/field_renderer.h"
#include "dnx/judgment_line.h"
#include "dnx/resources.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace dnx {
namespace {
enum class Axis { X, Y };

using judgment_line::ColorStop;

template <std::size_t Count>
void drawStrip(Renderer &renderer, const LayoutNode &node, Axis axis,
               const std::array<ColorStop, Count> &stops, bool mirror = false,
               float brightness = 1, float bottomInset = 0) {
  const auto &style = node.sprite.value();
  const float direction = mirror ? -1.f : 1.f;
  const float angle = direction * node.rot * std::numbers::pi_v<float> / 180.f;
  const float cosine = std::cos(angle), sine = std::sin(angle);
  const float scale = renderer.logicalH() / 1080.f;
  auto position = [&](float x, float y) {
    x = (x - style.pivot.x) * style.size.x * node.scaleX * direction;
    y = (y - style.pivot.y) * style.size.y * node.scaleY +
        (1 - y) * bottomInset;
    return SDL_FPoint{
        (960.f + direction * node.worldX + x * cosine - y * sine) * scale,
        (540.f - node.worldY - x * sine - y * cosine) * scale};
  };
  std::array<SDL_Vertex, 2 * Count> vertices;
  std::array<int, 6 * (Count - 1)> indices;
  for (std::size_t i = 0; i < Count; ++i) {
    const auto &[at, tint] = stops[i];
    const SDL_FColor color{style.color[0] * tint.r * brightness,
                           style.color[1] * tint.g * brightness,
                           style.color[2] * tint.b * brightness,
                           style.color[3] * tint.a};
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

constexpr std::array solid{ColorStop{0, judgment_line::white},
                           ColorStop{1, judgment_line::white}};

float bottomInsetTo(const LayoutNode &node, float worldY) {
  const auto &style = node.sprite.value();
  const float height = style.size.y * node.scaleY;
  const float bottom = node.worldY - height * style.pivot.y;
  return std::clamp(worldY - bottom, 0.f, height);
}

} // namespace

void FieldRenderer::load(Renderer &renderer) {
  cueAnimation_.load(gameAssets / "data/hud" / "side_cue.json");
  mixerSlider_ = renderer.loadImage(gameAssets / "images/hud" / "_mp_ui_1.png");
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
void FieldRenderer::setSliderY(bool left, float worldY) {
  sliderY_[left ? 0 : 1] = clampMixerSliderY(worldY);
}
void FieldRenderer::draw(Renderer &renderer, const Layout &layout,
                         const Chart &chart, double now, Judgment judgment,
                         bool apFcIndicator) const {
  if (!apFcIndicator) {
    judgment = Judgment::Perfect;
  }
  // Flick's pivot is its BOTTOM edge: the gradient rises ABOVE the piano line.
  // CMapPlayer.playUpdate @ 0x1455A78 pulses alpha on the fractional bar.
  const auto beat = now - std::floor(now);
  const auto pulse = static_cast<float>(std::abs(beat - .5) + .5);
  const float green = judgment == Judgment::Miss ? 0.f : 1.f;
  const float blue = judgment == Judgment::Perfect ? 1.f : 0.f;
  const auto color = [&](float alpha) {
    return SDL_FColor{0, green, blue, alpha * pulse};
  };
  drawStrip(renderer, layout.node("MapPlayer/Center/PianoUnder/Flick"), Axis::Y,
            std::array{ColorStop{0, color(.30f)}, ColorStop{.45f, color(.15f)},
                       ColorStop{1, color(0)}});
  drawStrip(renderer, layout.node("MapPlayer/Center/PianoUnder/white1px"),
            Axis::Y, solid);
  const auto &pianoLine =
      layout.node("MapPlayer/Center/Region_Piano/_mp_region_line");
  const auto &pianoStyle = pianoLine.sprite.value();
  const float pianoCoreTop =
      pianoLine.worldY +
      (.5f + judgment_line::pianoHalfWidth - pianoStyle.pivot.y) *
          pianoStyle.size.y * pianoLine.scaleY;
  drawStrip(renderer, pianoLine, Axis::Y, judgment_line::piano);
  for (bool left : {true, false}) {
    const auto region = left ? chart.leftRegion : chart.rightRegion;
    if (region == RegionType::None) {
      continue;
    }
    const auto root =
        region == RegionType::Mixer ? "Region_Mixer/" : "Region_Pad/";
    const auto cue = cues_[left ? 0 : 1].frame(cueAnimation_);
    if (cue.black) {
      const auto &shade = layout.node(std::string(root) + "Black");
      drawStrip(renderer, shade, Axis::X, solid, left, 1,
                bottomInsetTo(shade, pianoCoreTop));
    }
    const auto &sideLine = layout.node(std::string(root) + "_mp_region_line");
    drawStrip(renderer, sideLine, Axis::X, judgment_line::side, left, cue.line,
              bottomInsetTo(sideLine, pianoCoreTop));
  }
}
void FieldRenderer::drawSliders(Renderer &renderer, const Layout &layout,
                                const Chart &chart, SliderLayer layer) const {
  for (const bool left : {true, false}) {
    const auto region = left ? chart.leftRegion : chart.rightRegion;
    if (region == RegionType::Mixer) {
      const auto &slider = layout.node("Region_Mixer/_mp_mixer_slider");
      const auto &style = slider.sprite.value();
      const Point origin{left ? -slider.worldX : slider.worldX,
                         sliderY_[left ? 0 : 1]};
      const Point size{style.size.x * (left ? -1 : 1), style.size.y};
      // The opaque frame occupies [17,17)..[70,225) in the 87x242 source
      // sprite.
      constexpr float u0 = 17.f / 87, u1 = 70.f / 87, v0 = 17.f / 242,
                      v1 = 225.f / 242;
      auto section = [&](SDL_FRect uv) {
        const Point center{
            origin.x + (uv.x + uv.w / 2 - style.pivot.x) * size.x,
            origin.y + (1 - uv.y - uv.h / 2 - style.pivot.y) * size.y};
        renderer.drawWorldTexture(mixerSlider_, center,
                                  {size.x * uv.w, size.y * uv.h}, {.5f, .5f}, 0,
                                  {1, 1, 1, 1}, uv);
      };
      if (layer == SliderLayer::Body) {
        section({u0, v0, u1 - u0, v1 - v0});
      } else {
        section({0, 0, 1, v0});
        section({0, v1, 1, 1 - v1});
        section({0, v0, u0, v1 - v0});
        section({u1, v0, 1 - u1, v1 - v0});
      }
    }
  }
}

} // namespace dnx
