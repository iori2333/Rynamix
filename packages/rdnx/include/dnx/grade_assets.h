#pragma once

#include <map>
#include <string>

#include <dnx/game/model.h>
#include <dnx/ui/grade_badge.h>

namespace dnx {
class ThemeLoader;

class GradeAssets {
public:
  const ui::GradeBadge &badge(ThemeLoader &loader, Grade grade);

private:
  std::string themeId_;
  std::map<Grade, ui::GradeBadge> badges_;
};
} // namespace dnx
