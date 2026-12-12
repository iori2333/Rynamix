#pragma once
#include "dnx/layout.h"
#include "dnx/render.h"
#include "dnx/settings.h"
#include "dnx/side_cue.h"
#include <array>

namespace dnx {
struct GameplayTheme;
enum class SliderLayer { Frame, Body };
class FieldRenderer {
public:
  void loadAnimations();
  void load(Renderer &renderer, const GameplayTheme &theme,
            const Layout &layout);
  LineEdges lineEdges() const { return edges_; }
  void update(const Chart &chart, double now, double dt,
              const ViewerSettings &settings = {},
              std::array<bool, 2> automaticMixers = {true, true});
  void seek(const Chart &chart, double now, const ViewerSettings &settings = {},
            std::array<bool, 2> automaticMixers = {true, true});
  void setSliderY(NoteSide side, float y);
  float sliderY(NoteSide side) const {
    return sliderY_[side == NoteSide::Left ? 0 : 1];
  }
  void draw(Renderer &renderer, const Layout &layout, const Chart &chart,
            double now, Judgment judgment, bool apFcIndicator = true) const;
  void drawSliders(Renderer &renderer, const Layout &layout, const Chart &chart,
                   SliderLayer layer) const;

private:
  std::array<float, 2> sliderY_{canvas::centerY, canvas::centerY};
  std::array<std::array<float, 3>, 3> colors_{};
  std::array<float, 3> opacity_{};
  float midpoint_ = 0;
  AnimationClip cueAnimation_, beatAnimation_;
  std::array<SideCue, 2> cues_;
  Texture pianoLine_, sideLine_;
  FieldRect sideRect_{};
  Texture sliderBody_, sliderFrame_;
  LineEdges edges_{};
};
} // namespace dnx
