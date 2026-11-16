#pragma once

#include "dnx/calibration.h"
#include "dnx/chart.h"
#include "dnx/layout.h"
#include "dnx/render.h"
#include <filesystem>
#include <future>

namespace dnx {

struct StartupContent {
  Library library;
  Layout layout;
  Calibration calibration;
};

StartupContent loadStartupContent(const ResourceId &index,
                                  const std::filesystem::path &packages);

class StartupStage {
public:
  void begin(Renderer &renderer, const ResourceId &index,
             const std::filesystem::path &packages);
  bool ready() const;
  StartupContent takeContent();
  void activate() { activated_ = true; }
  bool activated() const { return activated_; }
  void update(double dt) { elapsed_ += dt; }
  void draw(Renderer &renderer, bool loaded, float opacity) const;

private:
  std::future<StartupContent> loading_;
  Texture logo_;
  bool activated_ = false;
  double elapsed_ = 0;
};

} // namespace dnx
