#include "dnx/ui/screens/startup.h"
#include "screen_text.h"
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
  if (logo_.valid()) {
    const float width = std::min(840.f, b.w);
    const float height = width * logo_.h / logo_.w;
    screen::image(canvas, logo_,
                  {center - width / 2, b.y + 480 - height / 2, width, height});
  }
  if (loaded_ && activated_)
    return;
  const float pulse = loaded_ ? .7f + .2f * std::sin(elapsed_ * 2.5f) : .65f;
  screen::line(canvas, {center, b.y + 802.5f}, loaded_ ? prompt_ : loading_,
               style.font(TextSize::Body),
               screen::opacity(style.onLight, pulse), Align::Center);
}
} // namespace dnx::ui
