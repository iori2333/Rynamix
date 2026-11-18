#pragma once
#include "dnx/render.h"
#include <memory>
#include <nlohmann/json.hpp>

namespace dnx {
class BgaMeshScene {
public:
  BgaMeshScene(Renderer &renderer, const ResourceId &file,
               const nlohmann::json &data);
  ~BgaMeshScene();
  void draw(Renderer &renderer, double seconds) const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace dnx
