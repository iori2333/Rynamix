#pragma once

#include <optional>

#include <dnx/render/device.h>
#include <dnx/ui/fade.h>

namespace dnx::ui {
// Keeps one outgoing image. The caller owns media selection and video timing.
class Background {
public:
  void capture(render::Texture video);
  void resetTransition();
  void setCover(render::Device &, render::Texture cover, bool animate);
  void draw(render::Canvas &, render::TextureView video, bool sameSource,
            float blend, float shade, float seconds);

private:
  void captureMix(render::Device &);
  render::Texture cover_, previous_;

  struct CoverFade {
    Fade fade;
    enum class Phase { Changed, Uploaded, Visible } phase = Phase::Changed;
  };

  std::optional<CoverFade> fade_;
  bool initialized_ = false;
};
} // namespace dnx::ui
