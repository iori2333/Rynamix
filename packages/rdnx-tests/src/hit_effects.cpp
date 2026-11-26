#include "dnx/hit_effects.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <numeric>
#include <print>
#include <stdexcept>

namespace {
void expect(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}
std::vector<Uint8> pixels(dnx::Renderer &renderer) {
  std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
      SDL_RenderReadPixels(renderer.handle(), nullptr), SDL_DestroySurface);
  expect(surface != nullptr, "frame reads back");
  std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> rgba(
      SDL_ConvertSurface(surface.get(), SDL_PIXELFORMAT_RGBA32),
      SDL_DestroySurface);
  expect(rgba != nullptr, "frame converts to RGBA");
  std::vector<Uint8> result(static_cast<std::size_t>(rgba->w) * rgba->h * 4);
  for (int y = 0; y < rgba->h; ++y) {
    std::memcpy(result.data() + static_cast<std::size_t>(y) * rgba->w * 4,
                static_cast<const Uint8 *>(rgba->pixels) + y * rgba->pitch,
                static_cast<std::size_t>(rgba->w) * 4);
  }
  return result;
}
} // namespace

int main() try {
  using namespace dnx;
  expect(SDL_Init(SDL_INIT_VIDEO), "video initializes");
  Renderer renderer;
  expect(renderer.init(
             SDL_CreateWindow("hit effects", 640, 360, SDL_WINDOW_HIDDEN), 1280,
             720),
         "renderer initializes");
  {
    HitEffects effects;
    effects.load(renderer);
    Layout layout;
    layout.load(ResourceId("data/hud/layout.json"));
    const std::array holdNotes{Note{dnx::NoteId{0}, NoteType::Hold, 1, 2, 1, dnx::NoteId{1}},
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
    for (const auto side : {NoteSide::Center, NoteSide::Left, NoteSide::Right}) {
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
    std::vector<Note> notes;
    std::vector<NoteJudgment> judgments;
    for (int i = 0; i < 36; ++i) {
      notes.push_back({dnx::NoteId{i * 7}, i % 2 ? NoteType::Tap : NoteType::Chain, 1,
                       .5f + (i % 5) * .8f, 1.2f});
      judgments.push_back(
          {static_cast<Judgment>(i % 3), .8 + ((i * 7) % 5) * .025});
    }
    for (const auto side :
         {NoteSide::Center, NoteSide::Left, NoteSide::Right}) {
      for (const auto region : {RegionType::Pad, RegionType::Mixer}) {
        for (const double now : {.79, .9, 1., 1.2, 1.3, 1.5, .9}) {
          // Reference the visible-event rule using a full stable sort, then
          // remove all judgments except the latest 10/6 eligible events.
          std::vector<std::size_t> eligible;
          for (std::size_t i = 0; i < notes.size(); ++i) {
            const auto &state = judgments[i];
            const bool mixer =
                side != NoteSide::Center && region == RegionType::Mixer;
            if (mixer && state.result == Judgment::Miss) {
              continue;
            }
            const double lifetime = mixer ? .5 : .4;
            const double age = (now - state.time) * 2;
            if (age >= 0 && age < lifetime) {
              eligible.push_back(i);
            }
          }
          std::ranges::stable_sort(
              eligible, {}, [&](std::size_t i) { return judgments[i].time; });
          const std::size_t capacity = side == NoteSide::Center ? 10 : 6;
          std::vector<NoteJudgment> visible(notes.size());
          for (std::size_t i =
                   eligible.size() > capacity ? eligible.size() - capacity : 0;
               i < eligible.size(); ++i) {
            visible[eligible[i]] = judgments[eligible[i]];
          }
          for (const auto layer :
               {HitEffectLayer::Flash, HitEffectLayer::Particles}) {
            const auto draw = [&](const auto &states) {
              renderer.beginFrame(Color::rgb(7, 13, 19));
              effects.draw(renderer, notes, side, region, layout, now, 2, 1,
                           states, layer);
              auto result = pixels(renderer);
              renderer.endFrame();
              return result;
            };
            expect(draw(judgments) == draw(visible),
                   "dense hit effects preserve capacity, time boundaries, "
                   "stable ties, Miss lifetimes and backward seeking");
          }
        }
      }
    }
  }
  renderer.shutdown();
  SDL_Quit();
  std::println(
      "dense hit-effect ordering, capacity and boundary checks passed");
  return 0;
} catch (const std::exception &error) {
  std::println(stderr, "hit effects: {}", error.what());
  return 1;
}
