#pragma once
#include "dnx/layout.h"
#include "dnx/render.h"
#include "dnx/settings.h"
#include "dnx/side_cue.h"
#include <array>

namespace dnx {
struct GameplayTheme;
enum class SliderLayer { Glow, Body };
class FieldRenderer {
public:
  void loadAnimations();
  void load(Renderer &renderer, const GameplayTheme &theme);
  void update(const Chart &chart, double now, double dt,
              const ViewerSettings &settings = {},
              std::array<bool, 2> automaticMixers = {true, true});
  void seek(const Chart &chart, double now, const ViewerSettings &settings = {},
            std::array<bool, 2> automaticMixers = {true, true});
  void setSliderY(NoteSide side, float worldY);
  float sliderY(NoteSide side) const {
    return sliderY_[side == NoteSide::Left ? 0 : 1];
  }
  void draw(Renderer &renderer, const Layout &layout, const Chart &chart,
            double now, Judgment judgment, bool apFcIndicator = true) const;
  void drawSliders(Renderer &renderer, const Layout &layout, const Chart &chart,
                   SliderLayer layer) const;

private:
  std::array<float, 2> sliderY_{};
  std::array<std::array<float, 3>, 3> colors_{};
  std::array<float, 3> opacity_{};
  float midpoint_ = 0, pulseMinimum_ = 0;
  SideCueAnimation cueAnimation_;
  std::array<SideCue, 2> cues_;
  std::array<Texture, 3> pianoLine_, sideLine_;
  Texture mixerSlider_;
};
} // namespace dnx
