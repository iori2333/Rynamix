#include "dnx/scene_presentation.h"
#include <algorithm>
#include <stdexcept>

namespace dnx {
void ScenePresentation::prepareBga(Renderer &renderer, const ResourceId &bga) {
  if (bga != bgaPath_) {
    if (bga.empty()) {
      bga_.clear();
    } else {
      bga_.load(renderer, bga);
    }
    bgaPath_ = bga;
  }
}
void ScenePresentation::background(Renderer &r, const ResourceId &cover,
                                   float shade, const ResourceId &bga,
                                   double bars, double seconds,
                                   float bgaOpacity, double audioBars,
                                   std::span<const JudgmentEvent> events,
                                   float coverOpacity) {
  if (cover != coverPath_) {
    cover_ = cover.empty() ? Texture{} : r.loadImage(cover);
    coverPath_ = cover;
  }
  if (cover_.valid()) {
    const float scale = std::max(1280.f / cover_.w, 720.f / cover_.h);
    r.drawTexture(cover_, (1280 - cover_.w * scale) / 2,
                  (720 - cover_.h * scale) / 2, cover_.w * scale,
                  cover_.h * scale,
                  Color::white().withAlpha(
                      static_cast<std::uint8_t>(255 * coverOpacity)));
  }
  prepareBga(r, bga);
  if (!bga.empty()) {
    beginForeground(r);
    r.fillRect(0, 0, 1280, 720, Color::rgb(0, 0, 0));
    bga_.draw(r, bars, seconds, audioBars, events);
    composeForeground(r, bgaOpacity);
  }
  r.fillRect(0, 0, 1280, 720, {0, 0, 0, static_cast<Uint8>(shade)});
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
  foreground_ = {};
  cover_ = {};
  coverPath_.clear();
  bga_.clear();
  bgaPath_.clear();
}
} // namespace dnx
