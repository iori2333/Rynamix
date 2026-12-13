#include "dnx/ui/screens/startup.h"
#include "dnx/ui/image.h"
#include "dnx/ui/typography.h"
#include <cmath>

namespace dnx::ui {
void StartupPage::setContent(render::TextureView logo, std::string loading,
                             std::string prompt) {
  logo_ = logo;
  loading_ = std::move(loading);
  prompt_ = std::move(prompt);
  invalidatePaint();
}

void StartupPage::update(bool loaded, bool activated, float seconds) {
  elapsed_ += seconds;
  if (loaded_ != loaded || activated_ != activated || (loaded && !activated))
    invalidatePaint();
  loaded_ = loaded;
  activated_ = activated;
}

void StartupPage::onDraw(render::Canvas &canvas, const Style &style) const {
  const auto b = bounds();
  const float center = b.x + b.w / 2;
  const float width = std::min(840.f, b.w);
  Image{logo_}.draw(canvas, {center - width / 2, b.y, width, 960},
                    Image::Fit::Width);
  if (dialog_.open() || (loaded_ && activated_))
    return;
  const float pulse = loaded_ ? .7f + .2f * std::sin(elapsed_ * 2.5f) : .65f;
  drawLine(canvas, {center, b.y + 802.5f}, loaded_ ? prompt_ : loading_,
           style.font(TextSize::Body), opacity(style.onLight, pulse),
           Align::Center);
}
} // namespace dnx::ui
