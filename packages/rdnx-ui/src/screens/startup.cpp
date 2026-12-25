#include <algorithm>
#include <array>
#include <cmath>

#include <dnx/ui/icon.h>
#include <dnx/ui/image.h>
#include <dnx/ui/layout.h>
#include <dnx/ui/screens/startup.h>
#include <dnx/ui/typography.h>

namespace dnx::ui {
void StartupPage::setContent(render::TextureView logo, std::string loading,
                             std::string prompt, std::string version,
                             const render::AnimationComposition *scene,
                             render::Color background) {
  logo_ = logo;
  scene_ = scene;
  background_ = background;
  loading_ = std::move(loading);
  prompt_ = std::move(prompt);
  version_ = std::move(version);
  invalidatePaint();
}

void StartupPage::update(bool loaded, bool activated, float seconds) {
  elapsed_ += seconds;
  const bool pulsesInForeground = loaded && !activated && !overlayEnabled();
  if (loaded_ != loaded || activated_ != activated || pulsesInForeground) {
    invalidatePaint();
  }
  loaded_ = loaded;
  activated_ = activated;
}

void StartupPage::onDrawUnderlay(render::Canvas &canvas, float fade) const {
  if (scene_) {
    renderer_.draw(canvas, *scene_, elapsed_, fade);
  }
}

void StartupPage::onDrawOverlay(render::Canvas &canvas, float fade) const {
  const auto &style = context()->style();
  // Use the library scan to warm native font atlases in small batches.
  // The SDL text engine and device textures belong to the render thread.
  if (!loaded_ && !dialog_.open()) {
    constexpr std::array roles{TextSize::Caption, TextSize::Body,
                               TextSize::Small, TextSize::Display,
                               TextSize::Title};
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

  if (loaded_ && !activated_ && !dialog_.open() && overlayEnabled()) {
    const auto b = bounds();
    const bool light = lightBackground();
    const float pulse =
        (light ? .7f : .72f) + (light ? .2f : .24f) * std::sin(elapsed_ * 2.5f);
    const auto fg = light ? style.onLight : style.primary;
    drawLine(canvas, {b.x + b.w / 2, b.y + 802.5f}, prompt_,
             style.font(TextSize::Body), opacity(opacity(fg, pulse), fade),
             Align::Center);
  }
}

void StartupPage::onDraw(render::Canvas &canvas, const Style &style) const {
  if (scene_ && !overlayEnabled()) {
    renderer_.draw(canvas, *scene_, elapsed_);
  }
  const auto b = bounds();
  const bool light = lightBackground();
  const float center = b.x + b.w / 2;
  const float width = std::min(840.f, b.w);
  Image{logo_}.draw(canvas, {center - width / 2, b.y, width, 960},
                    Image::Fit::Width);
  if (!version_.empty()) {
    const auto inset = Page::inset(b, style);
    drawLine(canvas, {inset.x, inset.y + Style::size(TextSize::Caption) / 2},
             version_, style.font(TextSize::Caption),
             light ? opacity(style.onLight, .55f) : opacity(style.muted, .75f),
             Align::Start);
  }
  if (dialog_.open() || (loaded_ && activated_)) {
    return;
  }
  const float pulse = loaded_
                          ? (light ? .7f : .72f) +
                                (light ? .2f : .24f) * std::sin(elapsed_ * 2.5f)
                          : (light ? .65f : .8f);

  if (loaded_ && overlayEnabled()) {
    return;
  }
  const auto fg =
      light ? style.onLight : (loaded_ ? style.primary : style.muted);
  drawLine(canvas, {center, b.y + 802.5f}, loaded_ ? prompt_ : loading_,
           style.font(TextSize::Body), opacity(fg, pulse), Align::Center);
}
} // namespace dnx::ui
