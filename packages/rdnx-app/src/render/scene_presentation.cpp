#include "dnx/scene_presentation.h"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace dnx {
namespace {
void drawBackground(Renderer &renderer, const Texture &texture, float opacity) {
  if (!texture.valid() || opacity <= 0) {
    return;
  }
  const float width = static_cast<float>(renderer.logicalW());
  const float height = static_cast<float>(renderer.logicalH());
  const float scale = std::max(width / texture.w, height / texture.h);
  const float sourceWidth = width / scale, sourceHeight = height / scale;
  const SDL_FRect source{(texture.w - sourceWidth) / 2,
                         (texture.h - sourceHeight) / 2, sourceWidth,
                         sourceHeight};
  const SDL_FRect canvas{0, 0, width, height};
  SDL_SetTextureColorMod(texture.tex, 255, 255, 255);
  SDL_SetTextureAlphaMod(texture.tex, static_cast<Uint8>(255 * opacity));
  SDL_RenderTexture(renderer.handle(), texture.tex, &source, &canvas);
}
} // namespace

void ScenePresentation::captureBackground() {
  previousBackground_ = video_.takeFrame();
  if (!previousBackground_.valid()) {
    previousBackground_ = std::move(cover_);
    coverPath_.clear();
  }
  video_.setSource({});
}

void ScenePresentation::resetBackgroundTransition() {
  previousBackground_ = {};
  video_.setSource({});
}

bool ScenePresentation::background(Renderer &renderer, const ResourceId &cover,
                                   const ResourceId &bga,
                                   std::optional<double> seconds, float blend,
                                   float shade) {
  if (cover != coverPath_) {
    cover_ = cover.empty() ? Texture{} : renderer.loadImage(cover);
    coverPath_ = cover;
  }
  video_.setSource(bga, renderer.handle());
  const auto &frame = video_.frame(renderer, seconds);
  if (!seconds) {
    video_.freeze();
  }
  const auto &target = frame.valid() ? frame : cover_;
  if (blend >= 1) {
    previousBackground_ = {};
  }
  drawBackground(renderer, previousBackground_, target.valid() ? 1 : 1 - blend);
  drawBackground(renderer, target, blend);
  renderer.fillRect(0, 0, renderer.logicalW(), renderer.logicalH(),
                    {0, 0, 0, static_cast<Uint8>(shade)});
  return !video_.awaitingFirstFrame();
}

void ScenePresentation::beginForeground(Renderer &r) {
  int width, height;
  SDL_GetRenderOutputSize(r.handle(), &width, &height);
  if (width != foreground_.w || height != foreground_.h) {
    foreground_ = {};
    foreground_.tex =
        SDL_CreateTexture(r.handle(), SDL_PIXELFORMAT_RGBA8888,
                          SDL_TEXTUREACCESS_TARGET, width, height);
    if (!foreground_.tex) {
      throw std::runtime_error(SDL_GetError());
    }
    foreground_.w = width;
    foreground_.h = height;
    SDL_SetTextureBlendMode(foreground_.tex, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
  }
  SDL_SetRenderTarget(r.handle(), foreground_.tex);
  SDL_SetRenderLogicalPresentation(r.handle(), r.logicalW(), r.logicalH(),
                                   SDL_LOGICAL_PRESENTATION_LETTERBOX);
  SDL_SetRenderDrawColor(r.handle(), 0, 0, 0, 0);
  SDL_RenderClear(r.handle());
}
void ScenePresentation::composeForeground(Renderer &r, float opacity) {
  SDL_SetRenderTarget(r.handle(), nullptr);
  SDL_SetRenderLogicalPresentation(r.handle(), 0, 0,
                                   SDL_LOGICAL_PRESENTATION_DISABLED);
  // Render-target RGB is premultiplied: scale both RGB and alpha once.
  SDL_SetTextureColorModFloat(foreground_.tex, opacity, opacity, opacity);
  SDL_SetTextureAlphaModFloat(foreground_.tex, opacity);
  SDL_RenderTexture(r.handle(), foreground_.tex, nullptr, nullptr);
  SDL_SetRenderLogicalPresentation(r.handle(), r.logicalW(), r.logicalH(),
                                   SDL_LOGICAL_PRESENTATION_LETTERBOX);
}
void ScenePresentation::clear() {
  previousBackground_ = {};
  foreground_ = {};
  cover_ = {};
  coverPath_.clear();
  video_.clear();
}
} // namespace dnx
