#pragma once
#include "dnx/game/model.h"
#include "dnx/render.h"
#include "dnx/ui/grade_badge.h"
namespace dnx {
struct Theme;
class GradeAssets {
public:
  void load(Renderer &renderer, const Theme &theme, Grade grade);
  const ui::GradeBadge &badge() const { return badge_; }

private:
  std::string themeId_;
  Grade grade_{};
  ui::GradeBadge badge_;
};
} // namespace dnx
