#include <string>
#include <utility>

#include <dnx/grade_assets.h>
#include <dnx/theme.h>

namespace dnx {
const ui::GradeBadge &GradeAssets::badge(ThemeLoader &loader, Grade grade) {
  const auto &theme = loader.theme();

  if (themeId_ != theme.id) {
    badges_.clear();
    themeId_ = theme.id;
  }

  if (const auto it = badges_.find(grade); it != badges_.end()) {
    return it->second.badge;
  }

  const auto symbol = std::string(1, std::to_underlying(grade));
  auto asset = loader.loadAnimation("animations.grade." + symbol);
  ui::GradeBadge badge;
  badge.composition = asset.take();
  return badges_.emplace(grade, Entry{std::move(asset), std::move(badge)})
      .first->second.badge;
}
} // namespace dnx
