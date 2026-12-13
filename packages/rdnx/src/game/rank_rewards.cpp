#include <algorithm>

#include <dnx/chart.h>

namespace dnx {
bool applyRankRewards(DecorationCatalog &catalog, const RankEntry &rank,
                      std::optional<Grade> grade,
                      std::vector<std::string> &unlocked) {
  bool changed = false;
  for (const auto &reward : rank.rewards) {
    for (std::size_t slot = 0; slot < catalog.size(); ++slot) {
      for (const auto &decoration : reward.decorations[slot]) {
        const auto path = decoration.descriptor.path();
        const bool owned = std::ranges::find(unlocked, path) != unlocked.end();
        if (!owned && !(grade && (!reward.grade ||
                                  gradeAtLeast(*grade, *reward.grade)))) {
          continue;
        }
        if (!owned) {
          unlocked.push_back(path);
          changed = true;
        }
        if (!selectedDecoration(catalog[slot], path)) {
          catalog[slot].push_back(decoration);
        }
      }
    }
  }
  return changed;
}
} // namespace dnx
