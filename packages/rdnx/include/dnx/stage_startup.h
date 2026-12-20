#pragma once

#include <filesystem>

#include <dnx/animation_scene.h>
#include <dnx/chart.h>
#include <dnx/render.h>
#include <dnx/task.h>
#include <dnx/ui/screens/startup.h>

namespace dnx {

struct StartupContent {
  Library library;
  std::vector<PackageError> errors;
};

StartupContent loadStartupContent(const ResourceId &index,
                                  const std::filesystem::path &packages);

class StartupStage {
public:
  void begin(Texture logo, std::optional<AnimationScene> scene,
             Color background, Texts tr, const ResourceId &index,
             const std::filesystem::path &packages);
  std::optional<StartupContent> poll();
  bool dialogOpen() { return page_.dialog().open(); }
  void activate() { activated_ = true; }
  bool activated() const { return activated_; }
  ui::StartupPage &page() { return page_; }
  void update(bool loaded, float dt) { page_.update(loaded, activated_, dt); }

private:
  void load();
  ResourceId index_;
  std::filesystem::path packages_;
  Texts tr_{defaultLanguage};
  Task<StartupContent> loading_;
  std::optional<StartupContent> pending_;
  Texture logo_;
  std::optional<AnimationScene> scene_;
  bool activated_ = false;
  ui::StartupPage page_;
};

} // namespace dnx
