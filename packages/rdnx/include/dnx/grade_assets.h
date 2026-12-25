#pragma once

#include <map>
#include <string>

#include <dnx/animation_asset.h>
#include <dnx/game/model.h>
#include <dnx/ui/grade_badge.h>

namespace dnx {
class ThemeLoader;

class GradeAssets {
public:
  const ui::GradeBadge &badge(ThemeLoader &loader, Grade grade);

private:
  struct Entry {
    AnimationAsset asset;
    ui::GradeBadge badge;
  };

  std::string themeId_;
  std::map<Grade, Entry> badges_;
};
} // namespace dnx
