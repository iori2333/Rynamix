#include "dnx/particles.h"
#include "dnx/json.h"
#include "render.h"
#include <algorithm>
#include <cstring>
#include <limits>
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
    auto texture = renderer.loadImage(
        ResourceId("images/hud/notes/_mp_note_effect_particle.png"));
    SDL_SetTextureBlendMode(texture.tex, SDL_BLENDMODE_ADD);
    const ResourceId root("data/hud/hit");
    std::vector<ParticleProfile> profiles;
    for (const auto file :
         {"perfect.json", "good.json", "hold.json", "mixer.json"}) {
      const auto data = readJson(root / file);
      const auto base = ParticleProfile::read(data);
      profiles.push_back(base);
      if (const auto pad = data.find("pad"); pad != data.end()) {
        profiles.push_back(base);
        profiles.back().readTransform(*pad);
      }
    }
    for (const auto &base : profiles) {
      auto hot = base;
      const auto frame = [&](ParticleProfile &profile, float age,
                             unsigned baseSeed) {
        renderer.beginFrame(Color::rgb(7, 13, 19));
        for (unsigned i = 0; i < 12; ++i) {
          profile.draw(renderer, texture, age, baseSeed + i * 7919u, {0, 0},
                       {-1.2f, .8f});
        }
        auto result = pixels(renderer);
        renderer.endFrame();
        return result;
      };
      for (const unsigned seed :
           {0u, 104729u, std::numeric_limits<unsigned>::max() - 7}) {
        for (const float progress : {.6f, .15f, .6f, 0.f}) {
          auto cold = base;
          expect(frame(hot, hot.maxLife * progress, seed) ==
                     frame(cold, cold.maxLife * progress, seed),
                 "cached particles match fresh profiles when paused, seeking "
                 "backwards, mirroring and wrapping seed arithmetic");
        }
      }
      // More seeds than the active effect population: eviction must never
      // reuse another particle's random values after a large seek.
      renderer.beginFrame(Color::rgb(0, 0, 0));
      for (unsigned seed = 0; seed < 4096; ++seed) {
        hot.draw(renderer, texture, hot.maxLife + 1, seed, {0, 0}, {1, 1});
      }
      renderer.endFrame();
      auto cold = base;
      expect(frame(hot, hot.maxLife * .35f, 17) ==
                 frame(cold, cold.maxLife * .35f, 17),
             "particles regenerate exactly after cache eviction");
      hot.position = cold.position = {70, -30, -150};
      hot.randomStartColor = cold.randomStartColor = true;
      hot.startColorMinimum = cold.startColorMinimum = {.2f, .3f, .4f, .5f};
      hot.speed.scalar = cold.speed.scalar = 123;
      expect(frame(hot, hot.maxLife * .35f, 17) ==
                 frame(cold, cold.maxLife * .35f, 17),
             "cached random parameters do not freeze mutable profile settings");
    }
  }
  std::println("particle cache, eviction, seeking and profile updates passed");
  return 0;
}
