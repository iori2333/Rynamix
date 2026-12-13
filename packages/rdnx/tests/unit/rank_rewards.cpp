#include <array>

#include <dnx/chart.h>
#include <dnx/tests/test.h>

int testMain() {
  using namespace dnx;
  RankEntry rank{};
  const std::array thresholds{Grade::B, Grade::A, Grade::S, Grade::X};
  const auto title = slotIndex(DecorationSlot::Title);

  for (std::size_t i = 0; i < thresholds.size(); ++i) {
    DecorationCatalog items;
    items[title].push_back(
        {ResourceId("ranks/test/title-" + std::to_string(i)), {}, "Title", {}});
    rank.rewards.push_back({thresholds[i], std::move(items)});
  }

  for (std::size_t i = 0; i < thresholds.size(); ++i) {
    DecorationCatalog catalog;
    std::vector<std::string> unlocked;
    expect(applyRankRewards(catalog, rank, thresholds[i], unlocked),
           "reaching a reward threshold grants its title");
    expect(unlocked.size() == i + 1 && catalog[title].size() == i + 1,
           "higher grades grant every lower-tier title");
    expect(!applyRankRewards(catalog, rank, thresholds[i], unlocked) &&
               unlocked.size() == i + 1 && catalog[title].size() == i + 1,
           "repeated clears do not duplicate rewards or catalog entries");
    expect(!applyRankRewards(catalog, rank, Grade::F, unlocked) &&
               unlocked.size() == i + 1,
           "lower subsequent scores preserve previously earned titles");
    DecorationCatalog restored;
    expect(!applyRankRewards(restored, rank, std::nullopt, unlocked) &&
               restored[title].size() == i + 1,
           "saved ownership restores the catalog without a replay record");
  }

  for (const auto grade : {Grade::Y, Grade::O}) {
    DecorationCatalog catalog;
    std::vector<std::string> unlocked;
    applyRankRewards(catalog, rank, grade, unlocked);
    expect(unlocked.size() == 4, "grades above X unlock all four rewards");
  }

  rank.rewards.front().grade.reset();
  DecorationCatalog catalog;
  std::vector<std::string> unlocked;
  expect(!applyRankRewards(catalog, rank, std::nullopt, unlocked) &&
             catalog[title].empty(),
         "unplayed ranks do not expose locked titles");
  expect(applyRankRewards(catalog, rank, Grade::F, unlocked) &&
             unlocked.size() == 1,
         "a completed run with any grade earns the unconditional reward");
  return 0;
}
