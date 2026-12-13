#include <cmath>

#include <dnx/ui/icon.h>
#include <dnx/ui/image.h>
#include <dnx/ui/screens/startup.h>
#include <dnx/ui/typography.h>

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
  if (loaded_ != loaded || activated_ != activated || (loaded && !activated)) {
    invalidatePaint();
  }
  loaded_ = loaded;
  activated_ = activated;
}

void StartupPage::onDrawOverlay(render::Canvas &canvas, float) const {
  // Use the library scan to warm native font atlases in small batches.
  // The SDL text engine and device textures belong to the render thread.
  if (loaded_ || dialog_.open()) {
    return;
  }
  const auto &style = context()->style();
  constexpr std::array roles{TextSize::Caption, TextSize::Body, TextSize::Small,
                             TextSize::Display, TextSize::Title};
  constexpr std::array<std::string_view, 3> batches{
      "0123456789:./-() ", "ABCDEFGHIJKLMNOPQRSTUVWXYZ",
      "abcdefghijklmnopqrstuvwxyz"};
  constexpr auto glyphSteps = roles.size() * batches.size();
  if (warmup_ < glyphSteps) {
    const auto step = warmup_++;
    auto face = style.font(roles[step / batches.size()]);
    if (face.valid()) {
      canvas.prepareText({batches[step % batches.size()], face});
    }
  } else if (auto icons = style.icons.lock()) {
    icons->warm(canvas.viewport(), style.iconSize);
  }
}

void StartupPage::onDraw(render::Canvas &canvas, const Style &style) const {
  const auto b = bounds();
  const float center = b.x + b.w / 2;
  const float width = std::min(840.f, b.w);
  Image{logo_}.draw(canvas, {center - width / 2, b.y, width, 960},
                    Image::Fit::Width);
  if (dialog_.open() || (loaded_ && activated_)) {
    return;
  }
  const float pulse = loaded_ ? .7f + .2f * std::sin(elapsed_ * 2.5f) : .65f;
  drawLine(canvas, {center, b.y + 802.5f}, loaded_ ? prompt_ : loading_,
           style.font(TextSize::Body), opacity(style.onLight, pulse),
           Align::Center);
}
} // namespace dnx::ui
