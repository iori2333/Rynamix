#pragma once

#include <array>
#include <string>

#include <dnx/ui/controls.h>
#include <dnx/ui/typography.h>

namespace dnx::ui {
struct HudLabel {
  std::string text;
  render::Color color;
  bool operator==(const HudLabel &) const = default;
};

struct ModeSummary {
  HudLabel status;
  std::array<HudLabel, 4> options;
  bool operator==(const ModeSummary &) const = default;
};

class ModeLabels final : public TextComponent {
public:
  ModeLabels(Align align, Typeface face, float size)
      : align_(align), face_(face), size_(size) {}

  void setModes(ModeSummary modes);
  // The HUD composites these labels before its pause shade.
  void drawAt(render::Canvas &, const Style &, Rect) const;

private:
  SizeHint onMeasure(const Layout &, Extent) override;

  void onDraw(render::Canvas &canvas, const Style &style) const override {
    drawAt(canvas, style, bounds());
  }

  Align align_;
  Typeface face_;
  float size_;
  ModeSummary modes_;
  render::FontView font_;
  float statusWidth_ = 0, optionsWidth_ = 0, separatorWidth_ = 0;
  float statusY_ = 0, separatorY_ = 0;
  std::array<float, 4> widths_{}, origins_{};
};
} // namespace dnx::ui
