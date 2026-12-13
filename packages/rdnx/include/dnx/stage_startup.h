#pragma once

#include "dnx/chart.h"
#include "dnx/render.h"
#include "dnx/ui/screens/startup.h"
#include <filesystem>
#include <future>

namespace dnx {

struct StartupContent {
  Library library;
};

StartupContent loadStartupContent(const ResourceId &index,
                                  const std::filesystem::path &packages);

class StartupStage {
public:
  void begin(Texture logo, Texts tr, const ResourceId &index,
             const std::filesystem::path &packages);
  bool ready() const;
  StartupContent takeContent();
  void activate() { activated_ = true; }
  bool activated() const { return activated_; }
  ui::StartupPage &page() { return page_; }
  void update(bool loaded, float dt) { page_.update(loaded, activated_, dt); }

private:
  std::future<StartupContent> loading_;
  Texture logo_;
  bool activated_ = false;
  ui::StartupPage page_;
};

} // namespace dnx
