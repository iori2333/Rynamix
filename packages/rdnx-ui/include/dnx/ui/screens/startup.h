#pragma once
#include "dnx/ui/component.h"
#include <string>

namespace dnx::ui {
class StartupPage final : public Component {
public:
  void setContent(render::TextureView logo, std::string loading,
                  std::string prompt);
  void update(bool loaded, bool activated, float seconds);

private:
  SizeHint onMeasure(const Layout &, Extent available) override {
    return {available, {}};
  }
  void onDraw(render::Canvas &, const Style &) const override;
  render::TextureView logo_;
  std::string loading_, prompt_;
  bool loaded_ = false, activated_ = false;
  float elapsed_ = 0;
};
} // namespace dnx::ui
