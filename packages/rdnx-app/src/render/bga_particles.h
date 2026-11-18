#pragma once

#include "dnx/particles.h"
#include <functional>
#include <glm/mat4x4.hpp>
#include <memory>

namespace dnx {
class BgaParticles {
public:
  explicit BgaParticles(const nlohmann::json &data);
  ~BgaParticles();
  bool chartClock() const;
  void draw(Renderer &renderer, const Texture &texture, SDL_FColor tint,
            double seconds, const glm::mat4 &current,
            const std::function<glm::mat4(double)> &atBirth) const;

private:
  struct Data;
  std::unique_ptr<Data> data_;
};
} // namespace dnx
