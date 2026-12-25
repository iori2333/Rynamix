#pragma once

#include <string>

#include <dnx/render/composition.h>
#include <dnx/ui/dialog.h>

namespace dnx::ui {
class StartupPage final : public Component {
public:
  StartupPage() { attach(dialog_); }
  Dialog &dialog() { return dialog_; }
  void setContent(render::TextureView logo, std::string loading,
                  std::string prompt, std::string version = {},
                  const render::AnimationComposition *scene = nullptr,
                  render::Color background = {1, 1, 1, 1});
  void update(bool loaded, bool activated, float seconds);

private:
  bool lightBackground() const {
    return .2126f * background_.r + .7152f * background_.g +
               .0722f * background_.b >
           .5f;
  }

  SizeHint onMeasure(const Layout &layout, Extent available) override {
    return dialog_.measure(layout, available);
  }

  void onArrange(const Layout &layout, Rect area) override {
    dialog_.arrange(layout, area);
  }

  void onDrawUnderlay(render::Canvas &, float) const override;
  void onDraw(render::Canvas &, const Style &) const override;
  void onDrawOverlay(render::Canvas &, float) const override;
  mutable std::size_t warmup_ = 0;
  mutable render::CompositionRenderer renderer_;
  Dialog dialog_;
  render::TextureView logo_;
  const render::AnimationComposition *scene_ = nullptr;
  render::Color background_{1, 1, 1, 1};
  std::string loading_, prompt_, version_;
  bool loaded_ = false, activated_ = false;
  float elapsed_ = 0;
};
} // namespace dnx::ui
