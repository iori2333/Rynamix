#include <dnx/render/device.h>
#include <dnx/ui/screens/gameplay.h>

namespace dnx::ui {
ProgressStrip
ProgressStrip::compose(render::Device &device,
                       const std::array<render::Image, 4> &images) {
  const auto &[body, head, glowBody, glowHead] = images;

  if (!glowBody) {
    return {device.upload(body), device.upload(head)};
  }

  const int height = std::max(body.height(), glowBody.height());
  const int bodyWidth = std::max(body.width(), glowBody.width());
  const int headWidth = std::max(head.width(), glowHead.width());
  const auto stretch = [&](const render::Image &strip) {
    auto surface = render::Image::blank({bodyWidth, height});
    surface.blit(strip, 0, 0, bodyWidth);
    return surface;
  };
  const auto tip = [&](const render::Image &strip, const render::Image &cap) {
    auto surface = render::Image::blank({headWidth, height});
    // Keep the two heads centered. The shorter head starts later,
    // so carry its body's last column up to that join.
    const int left = (headWidth - cap.width()) / 2;
    surface.blit(strip, 0, 0, left, strip.width() - 1, 1);
    surface.blit(cap, left, 0, cap.width());
    return surface;
  };
  return ProgressStrip{
      device.uploadOverlay(stretch(glowBody), stretch(body)),
      device.uploadOverlay(tip(glowBody, glowHead), tip(body, head))};
}
} // namespace dnx::ui
