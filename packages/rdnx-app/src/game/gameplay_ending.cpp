#include "dnx/gameplay_ending.h"
#include "dnx/gameplay_theme.h"
#include <algorithm>
#include <string>

namespace dnx {
namespace {
float smooth(double value) {
  const double t = std::clamp(value, 0.0, 1.0);
  return static_cast<float>(t * t * (3 - 2 * t));
}
} // namespace

void GameplayEnding::load(Renderer &r, const GameplayTheme &theme) {
  releaseVideo();
  const auto loadClip = [&](const std::string &key) {
    return Clip{theme.file(key + ".video"), theme.image(r, key + ".image")};
  };
  allPerfect_ = loadClip("ending.ap");
  fullCombo_ = loadClip("ending.fc");
  failure_ = loadClip("ending.failed");
}
const GameplayEnding::Clip *GameplayEnding::clip(EndingKind kind) const {
  switch (kind) {
  case EndingKind::AllPerfect:
    return &allPerfect_;
  case EndingKind::FullCombo:
    return &fullCombo_;
  case EndingKind::Failed:
    return &failure_;
  default:
    return nullptr;
  }
}
double GameplayEnding::duration() const {
  if (kind_ == EndingKind::Failed) {
    return failedDuration;
  }
  return clip(kind_) ? successDuration : 0;
}
void GameplayEnding::preload(Renderer &r, EndingKind kind) {
  if (const auto *selected = clip(kind)) {
    video_.setSource(selected->source, r.handle());
  }
}
void GameplayEnding::releaseVideo() { video_.setSource({}); }
void GameplayEnding::reset() { begin(EndingKind::None); }
void GameplayEnding::begin(EndingKind kind) {
  kind_ = kind;
  elapsed_ = 0;
  fallbackSince_.reset();
  if (!clip(kind)) {
    releaseVideo();
  }
}
bool GameplayEnding::update(double dt, bool musicFinished) {
  elapsed_ += dt;
  if (elapsed_ >= duration()) {
    releaseVideo();
    return failed() || musicFinished;
  }
  return false;
}
void GameplayEnding::draw(Renderer &r) {
  const auto *selected = clip(kind_);
  const double finish = duration();
  if (!selected || elapsed_ >= finish) {
    return;
  }

  const float fadeOut = smooth((finish - elapsed_) / (failed() ? .55 : .45));
  if (!fallbackSince_) {
    preload(r, kind_);
    const auto &frame = video_.frame(r, elapsed_);
    if (frame.valid() &&
        SDL_SetTextureBlendMode(frame.tex, SDL_BLENDMODE_ADD)) {
      const float shade =
          (failed() ? .76f : .89f) * smooth(elapsed_ / .32) * fadeOut;
      r.fillRect(0, 0, r.logicalW(), r.logicalH(),
                 {0, 0, 0, static_cast<Uint8>(255 * shade)});
      SDL_RenderTexture(r.handle(), frame.tex, nullptr, nullptr);
      return;
    }
    if (!frame.valid() && elapsed_ < .18 && video_.awaitingFirstFrame()) {
      return;
    }
    fallbackSince_ = elapsed_;
    releaseVideo();
  }
  if (selected->fallback.valid()) {
    const float fadeIn = smooth((elapsed_ - *fallbackSince_) / .32);
    SDL_SetTextureBlendMode(selected->fallback.tex, SDL_BLENDMODE_BLEND);
    SDL_SetTextureAlphaModFloat(selected->fallback.tex, fadeIn * fadeOut);
    SDL_RenderTexture(r.handle(), selected->fallback.tex, nullptr, nullptr);
  }
}
} // namespace dnx
