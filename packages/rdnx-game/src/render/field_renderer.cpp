#include "dnx/game/field_renderer.h"
#include "strip.h"
#include <algorithm>

namespace dnx::game {
namespace {
render::Rect bounds(const FieldRect &rect) {
  return {rect.center.x - rect.size.x / 2, rect.center.y - rect.size.y / 2,
          rect.size.x, rect.size.y};
}
void drawLine(render::Canvas &renderer, const render::TextureView &image,
              const FieldRect &rect, NoteSide side, float brightness = 1) {
  const float half =
      (side == NoteSide::Center ? rect.size.x : rect.size.y) * .5f;
  const float radius = image.h * .5f;
  Point origin = rect.center;
  if (side == NoteSide::Left)
    origin.x = canvas::mirrorX(origin.x);
  drawStripPart(renderer, image, side, origin, {-half, -radius}, {half, radius},
                {brightness, brightness, brightness, 1});
}
} // namespace

void FieldRenderer::update(const Chart &chart, double now, double dt,
                           float scrollSpeed) {
  const double lead = scrollTiming(scrollSpeed, chart.barPerMin).travelBars();
  if (chart.leftRegion != RegionType::None) {
    cues_[0].update(chart.notesLeft, now, dt, lead);
  }
  if (chart.rightRegion != RegionType::None) {
    cues_[1].update(chart.notesRight, now, dt, lead);
  }
}
void FieldRenderer::seek(const Chart &chart, double now, float scrollSpeed) {
  const double lead = scrollTiming(scrollSpeed, chart.barPerMin).travelBars();
  const double start = std::min(now, static_cast<double>(chart.timeOffset));
  cues_[0].reset(chart.notesLeft, start, lead);
  cues_[1].reset(chart.notesRight, start, lead);
  const double seconds = audioSeconds(now, chart);
  constexpr double tick = 1.0 / 60;
  for (double elapsed = 0; elapsed < seconds; elapsed += tick) {
    update(chart, chartBars(elapsed, chart), std::min(tick, seconds - elapsed),
           scrollSpeed);
  }
}
void FieldRenderer::draw(render::Canvas &renderer, const FieldVisuals &field,
                         const FieldAnimations &animations,
                         const FieldLayout &layout, const Chart &chart,
                         double now, Judgment judgment,
                         bool apFcIndicator) const {
  if (!apFcIndicator) {
    judgment = Judgment::Perfect;
  }
  const auto pulse = animations.beat.sample("pulse", now);
  const auto &rgb = animations.colors[static_cast<std::size_t>(judgment)];
  const auto color = [&](float alpha) {
    return render::Color{rgb[0], rgb[1], rgb[2], alpha * pulse};
  };
  auto glow = bounds(layout.beatGlow);
  const float split = glow.h * animations.midpoint;
  const auto middle = color(animations.opacity[1]);
  renderer.gradient({glow.x, glow.y, glow.w, split},
                    color(animations.opacity[0]), middle);
  renderer.gradient({glow.x, glow.y + split, glow.w, glow.h - split}, middle,
                    color(animations.opacity[2]));
  const render::Color shade{0, 0, 0, layout.shadeOpacity};
  renderer.fillRect(bounds(layout.bottomShade), shade);
  const float pianoCoreTop = field.edges.pianoTop;
  for (bool left : {true, false}) {
    const auto region = left ? chart.leftRegion : chart.rightRegion;
    if (region == RegionType::None) {
      continue;
    }
    const auto cue = cues_[left ? 0 : 1].frame(animations.cue);
    if (cue.black) {
      auto rect = bounds(layout.sideShade);
      if (left)
        rect.x = canvas::mirrorX(rect.x + rect.w);
      rect.h -= layout.sideShade.bottomInset(pianoCoreTop);
      renderer.fillRect(rect, shade);
    }
    drawLine(renderer, field.sideLine, field.sideRect,
             left ? NoteSide::Left : NoteSide::Right, cue.line);
  }
  drawLine(renderer, field.pianoLine, layout.pianoLine, NoteSide::Center);
}
void FieldRenderer::drawSliders(render::Canvas &renderer,
                                const FieldVisuals &field,
                                const FieldLayout &layout, const Chart &chart,
                                SliderLayer layer,
                                std::array<float, 2> positions) const {
  for (const bool left : {true, false}) {
    const auto region = left ? chart.leftRegion : chart.rightRegion;
    if (region == RegionType::Mixer) {
      const float x = layout.sideLine.center.x;
      const Point origin{left ? canvas::mirrorX(x) : x,
                         positions[left ? 0 : 1]};
      const Point size{layout.mixerSliderSize.x * (left ? -1 : 1),
                       layout.mixerSliderSize.y};
      const auto &image =
          layer == SliderLayer::Body ? field.sliderBody : field.sliderFrame;
      renderer.sprite(image, {.origin = {origin.x, origin.y},
                              .size = {size.x, size.y},
                              .tint = {}});
    }
  }
}

} // namespace dnx::game
