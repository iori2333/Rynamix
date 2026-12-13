#include <algorithm>
#include <utility>

#include <dnx/ui/background.h>

namespace dnx::ui {
namespace {
void drawCover(render::Canvas &renderer, const render::TextureView &texture,
               float opacity) {
  if (!texture.valid() || opacity <= 0) {
    return;
  }
  const float width = static_cast<float>(renderer.viewport().logical.width);
  const float height = static_cast<float>(renderer.viewport().logical.height);
  const float scale = std::max(width / texture.w, height / texture.h);
  const float sourceWidth = width / scale, sourceHeight = height / scale;
  const render::Rect source{(texture.w - sourceWidth) / 2,
                            (texture.h - sourceHeight) / 2, sourceWidth,
                            sourceHeight};
  const render::Rect target{0, 0, width, height};
  renderer.image(texture, source, target, {1, 1, 1, std::min(opacity, 1.f)});
}

void drawBackground(render::Canvas &canvas, render::TextureView previous,
                    render::TextureView current, float blend, float shade) {
  blend = std::clamp(blend, 0.f, 1.f);
  if (blend < 1 && previous.valid()) {
    drawCover(canvas, previous, 1);
    // The previous image may itself be a premultiplied snapshot. Darken
    // the composite when fading to black, not the texture's alpha alone.
    if (!current.valid()) {
      shade += (1 - shade) * blend;
    }
  }
  drawCover(canvas, current, blend);
  if (shade > 0) {
    const auto size = canvas.viewport().logical;
    canvas.fillRect({0, 0, float(size.width), float(size.height)},
                    {0, 0, 0, std::min(shade, 1.f)});
  }
}

} // namespace

void Background::resetTransition() {
  previous_ = {};
  fade_.reset();
  initialized_ = false;
}

void Background::capture(render::Texture video) {
  resetTransition();
  previous_ = video.valid() ? std::move(video) : cover_;
}

void Background::captureMix(render::Device &device) {
  if (!fade_) {
    previous_ = cover_;
  } else if (!fade_->fade.hidden()) {
    // Only an interrupted mix needs a snapshot. Keep the shade separate
    // and bound memory independently of the number of rapid selections.
    const auto view = device.canvas().viewport().bounds;
    auto mix = device.createTarget(
        {std::max(1, int(view.w)), std::max(1, int(view.h))});
    {
      render::Device::Target target(device, mix);
      device.canvas().clear({0, 0, 0, 1});
      drawBackground(device.canvas(), previous_.view(), cover_.view(),
                     fade_->fade.opacity(), 0);
    }
    previous_ = std::move(mix);
  }
  fade_.emplace();
}

void Background::setCover(render::Device &device, render::Texture cover,
                          bool animate) {
  if (initialized_ && animate) {
    captureMix(device);
  } else if (!animate) {
    fade_.reset();
  }
  cover_ = std::move(cover);
}

void Background::draw(render::Canvas &canvas, render::TextureView video,
                      bool sameSource, float blend, float shade,
                      float seconds) {
  initialized_ = true;

  if (fade_) {
    // Exclude time spent on the old selection and the first upload.
    using Phase = CoverFade::Phase;

    switch (fade_->phase) {
    case Phase::Changed:
      fade_->phase = Phase::Uploaded;
      break;
    case Phase::Uploaded:
      fade_->phase = Phase::Visible;
      break;
    case Phase::Visible:
      fade_->fade.advance(true, seconds, Fade::selection);
      break;
    }

    blend = fade_->fade.opacity();

    if (fade_->fade.visible()) {
      fade_.reset();
    }
  } else if (sameSource) {
    blend = 1;
  }

  if (blend >= 1) {
    previous_ = {};
  }

  drawBackground(canvas, previous_.view(),
                 video.valid() ? video : cover_.view(), blend, shade);
}
} // namespace dnx::ui
