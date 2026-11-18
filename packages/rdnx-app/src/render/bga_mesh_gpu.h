#pragma once
#include "dnx/render.h"
#include <memory>
#include <nlohmann/json.hpp>

namespace dnx {
// Private backend; the public scene retains its software-renderer fallback.
class BgaMeshGpu {
public:
  BgaMeshGpu(Renderer &renderer, const ResourceId &file,
             const nlohmann::json &data);
  ~BgaMeshGpu();
  void draw(Renderer &renderer, double seconds);

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace dnx
