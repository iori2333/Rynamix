#pragma once

#include <string>

#include <dnx/ui/dialog.h>

namespace dnx::ui {
class StartupPage final : public Component {
public:
  StartupPage() { attach(dialog_); }
  Dialog &dialog() { return dialog_; }
  void setContent(render::TextureView logo, std::string loading,
                  std::string prompt, std::string version = {});
  void update(bool loaded, bool activated, float seconds);

private:
  SizeHint onMeasure(const Layout &layout, Extent available) override {
    return dialog_.measure(layout, available);
  }

  void onArrange(const Layout &layout, Rect area) override {
    dialog_.arrange(layout, area);
  }

  void onDraw(render::Canvas &, const Style &) const override;
  void onDrawOverlay(render::Canvas &, float) const override;
  mutable std::size_t warmup_ = 0;
  Dialog dialog_;
  render::TextureView logo_;
  std::string loading_, prompt_, version_;
  bool loaded_ = false, activated_ = false;
  float elapsed_ = 0;
};
} // namespace dnx::ui
