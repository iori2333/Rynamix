#include "dnx/particles.h"
#include "dnx/bga.h"
#include "dnx/json.h"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <limits>
#include <print>
#include <stdexcept>

namespace {
void expect(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}
std::vector<Uint8> pixels(dnx::Renderer &renderer) {
  std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> source(
      SDL_RenderReadPixels(renderer.handle(), nullptr), SDL_DestroySurface);
  expect(source != nullptr, "rendered frame can be read");
  std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> rgba(
      SDL_ConvertSurface(source.get(), SDL_PIXELFORMAT_RGBA32),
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
             SDL_CreateWindow("particle cache", 640, 360, SDL_WINDOW_HIDDEN),
             1280, 720),
         "renderer initializes");
  {
    auto texture = renderer.loadImage(
        ResourceId("images/hud/_mp_note_effect_particle.png"));
    SDL_SetTextureBlendMode(texture.tex, SDL_BLENDMODE_ADD);
    const auto profiles = readJson(ResourceId("data/hud/effects.json"));
    for (const auto name : {"piano", "pad", "mixer", "pianoHold", "padHold",
                            "pianoGood", "padGood"}) {
      auto hot = ParticleProfile::read(profiles.at(name));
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
          auto cold = ParticleProfile::read(profiles.at(name));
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
      auto cold = ParticleProfile::read(profiles.at(name));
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
  resources().useSource(std::filesystem::path(DNX_VFS_FIXTURES) / "loose");
  {
    Bga hot, cold;
    const ResourceId animation("bga/stars.json");
    hot.load(renderer, animation);
    const auto frame = [&](Bga &bga, double seconds) {
      renderer.beginFrame(Color::rgb(7, 13, 19));
      bga.draw(renderer, 0, seconds);
      auto result = pixels(renderer);
      renderer.endFrame();
      return result;
    };
    for (const double time : {0., .05, .1, 1., 9., 9., 9.05, 1200., .1, 0.}) {
      cold.load(renderer, animation);
      expect(frame(hot, time) == frame(cold, time),
             "Stardust births, pause, eviction, long seek and retry match a "
             "fresh scene at the same audio time");
    }
    hot.clear();
    hot.load(renderer, animation);
    expect(frame(hot, .1) == frame(cold, .1),
           "reloading a background resets the particle cache");
  }
  renderer.shutdown();
  SDL_Quit();
  std::println("particle cache, eviction, seeking and profile updates passed");
  return 0;
} catch (const std::exception &error) {
  std::println(stderr, "particles: {}", error.what());
  return 1;
}
