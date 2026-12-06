#include "dnx/hit_effects.h"
#include "render.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <numeric>
#include <print>
#include <stdexcept>

namespace {
using test::pixels;
} // namespace

int testMain(int, char **) {
  using namespace dnx;
  test::RenderFixture fixture(640, 360);
  auto &renderer = fixture.renderer;
  {
    HitEffects effects;
    effects.load(renderer);
    Layout layout;
    layout.load(ResourceId("data/hud/layout.json"));
    const std::array holdNotes{
        Note{dnx::NoteId{0}, NoteType::Hold, 1, 2, 1, dnx::NoteId{1}},
        Note{dnx::NoteId{1}, NoteType::Sub, 4, 2, 1}};
    const std::array brokenHold{NoteJudgment{Judgment::Perfect, 1},
                                NoteJudgment{Judgment::Miss, 2}};
    const std::array missedHead{NoteJudgment{Judgment::Miss, 1.15},
                                NoteJudgment{Judgment::Miss, 4.15}};
    const std::array<NoteJudgment, 2> noJudgments{};
    const auto holdFlash = [&](const auto &states, double now, NoteSide side) {
      renderer.beginFrame(Color::rgb(7, 13, 19));
      effects.draw(renderer, holdNotes, side, RegionType::Pad, layout, now, 1,
                   1, states, HitEffectLayer::Flash);
      auto result = pixels(renderer);
      renderer.endFrame();
      return result;
    };
    for (const auto side :
         {NoteSide::Center, NoteSide::Left, NoteSide::Right}) {
      const auto blank = holdFlash(noJudgments, 2.1, side);
      expect(holdFlash(brokenHold, 2.1, side) != blank,
             "a Hold broken midway flashes at the break");
      expect(holdFlash(brokenHold, 4.2, side) == blank,
             "a Hold broken midway has no new result flash at the tail");
      expect(holdFlash(missedHead, 1.2, side) != blank,
             "a missed Hold head still flashes");
      expect(holdFlash(missedHead, 4.2, side) == blank,
             "the expired tail of a missed Hold has no new result flash");
    }
  }
  std::println("hold break/head flashes and suppression of duplicate tail "
               "flashes passed");
  return 0;
}
