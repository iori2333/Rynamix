#pragma once

#include "dnx/render.h"
#include <memory>
#include <optional>

namespace dnx {
class BgaVideo {
public:
  BgaVideo();
  ~BgaVideo();
  void setSource(const ResourceId &path, SDL_Renderer *renderer = nullptr);
  void freeze();
  Texture takeFrame();
  void clear();
  const Texture &frame(Renderer &renderer, std::optional<double> seconds);
  bool awaitingFirstFrame() const;

private:
  struct Worker;
  std::unique_ptr<Worker> worker_;
  ResourceId source_;
  Texture texture_;
  SDL_PixelFormat format_ = SDL_PIXELFORMAT_UNKNOWN;
};
} // namespace dnx
