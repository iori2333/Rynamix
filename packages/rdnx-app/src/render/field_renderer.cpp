#include "dnx/field_renderer.h"
#include "dnx/resources.h"
#include <cmath>

namespace dnx {
void FieldRenderer::load(Renderer &renderer) {
  cueAnimation_.load(gameAssets / "data/hud" / "side_cue.json");
  for (const auto name :
       {"down", "side", "white1px_0", "_mp_background_1", "_mp_ui_1"}) {
    textures_.insert_or_assign(
        name, renderer.loadImage(gameAssets / "images/hud" /
                                 (std::string(name) + ".png")));
  }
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
void FieldRenderer::node(Renderer &renderer, const Layout &layout,
                         std::string_view path, bool mirror, float alpha,
                         SDL_FColor tint) const {
  const auto &n = layout.node(path);
  const auto &s = n.sprite.value();
  renderer.drawWorldTexture(
      textures_.at(s.name), {mirror ? -n.worldX : n.worldX, n.worldY},
      {s.size.x * n.scaleX * (mirror ? -1 : 1), s.size.y * n.scaleY}, s.pivot,
      mirror ? -n.rot : n.rot,
      {s.color[0] * tint.r, s.color[1] * tint.g, s.color[2] * tint.b,
       s.color[3] * alpha * tint.a});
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
  if (judgment != Judgment::Miss) {
    node(renderer, layout, "MapPlayer/Center/PianoUnder/Flick", false, pulse,
         judgment == Judgment::Good ? SDL_FColor{0, 1, 0, 1}
                                    : SDL_FColor{1, 1, 1, 1});
  }
  node(renderer, layout, "MapPlayer/Center/PianoUnder/white1px");
  node(renderer, layout, "MapPlayer/Center/Region_Piano/_mp_region_line");
  for (bool left : {true, false}) {
    const auto region = left ? chart.leftRegion : chart.rightRegion;
    if (region == RegionType::None) {
      continue;
    }
    const auto root =
        region == RegionType::Mixer ? "Region_Mixer/" : "Region_Pad/";
    const auto cue = cues_[left ? 0 : 1].frame(cueAnimation_);
    if (cue.black) {
      node(renderer, layout, std::string(root) + "Black", left);
    }
    node(renderer, layout, std::string(root) + "_mp_region_line", left, 1,
         {cue.line, cue.line, cue.line, 1});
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
        renderer.drawWorldTexture(textures_.at(style.name), center,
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
