#include "dnx/bga.h"
#include "bga_mesh_gpu.h"
#include "dnx/json.h"
#include "dnx/music_package.h"
#include "dnx/platform.h"
#include "dnx/scene_presentation.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <print>
#include <stdexcept>

namespace {
void expect(bool value, const char *message) {
  if (!value) {
    throw std::runtime_error(message);
  }
}
SDL_Color pixel(dnx::Renderer &renderer, int x, int y) {
  const SDL_Rect area{x, y, 1, 1};
  std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
      SDL_RenderReadPixels(renderer.handle(), &area), SDL_DestroySurface);
  SDL_Color value;
  SDL_ReadSurfacePixel(surface.get(), 0, 0, &value.r, &value.g, &value.b,
                       &value.a);
  return value;
}
} // namespace

int main(int argc, char **argv) try {
  using namespace dnx;
  BgaCurve step;
  step.keys = {{0, 1, 0, 0, BgaInterpolation::Step}, {1, 0}};
  expect(step.sample(.999) == 1 && step.sample(1) == 0,
         "stepped visibility changes exactly on its authored boundary");
  BgaCurve hermite;
  hermite.keys = {{0, 0, 0, 0, BgaInterpolation::Hermite}, {2, 10, 0, 0}};
  expect(std::abs(hermite.sample(.5) - 1.5625f) < .0001f &&
             hermite.sample(-1) == 0 && hermite.sample(3) == 10,
         "Hermite tangents and endpoint clamping preserve authored curves");
  BgaCurve mixed;
  mixed.keys = {{0, 0, 0, 2, BgaInterpolation::Hermite},
                {1, 1, 4, 0, BgaInterpolation::Step},
                {2, 3}};
  expect(std::abs(mixed.sample(.5) - .25f) < .0001f && mixed.sample(1.5) == 1,
         "a stepped outgoing segment retains the incoming tangent of the "
         "preceding segment");
  BgaCurve signal;
  signal.rate = 2;
  signal.samples = {0, 10, 20};
  expect(signal.sample(.25) == 5 && signal.sample(.75) == 15 &&
             signal.sample(5) == 20,
         "sampled spectrum follows audio time with linear interpolation");
  expect(SDL_Init(SDL_INIT_VIDEO), "video initializes");
  Renderer renderer;
  expect(renderer.init(SDL_CreateWindow("BGA", 1280, 720, SDL_WINDOW_HIDDEN),
                       1280, 720),
         "renderer initializes");
  if (argc == 5) {
    auto library = loadLibrary();
    loadMusicPackages(library, platform::discoverMusicPackages(
                                   platform::musicPackagesDirectory()));
    const auto song =
        std::ranges::find(library.songs, std::string(argv[1]), &SongEntry::id);
    expect(song != library.songs.end(), "preview song exists");
    Bga scene;
    scene.load(renderer,
               library.resolve(*song, song->charts.front().media.bga));
    renderer.beginFrame(Color::rgb(0, 0, 0));
    const auto chart =
        loadChart(library.resolve(*song, song->charts.front().file));
    scene.draw(renderer, std::stod(argv[2]), std::stod(argv[3]),
               std::stod(argv[3]) * chart.barPerMin / 60);
    expect(renderer.saveScreenshot(argv[4]), "BGA preview is captured");
    scene.clear();
    renderer.shutdown();
    SDL_Quit();
    return 0;
  }
  resources().useSource(std::filesystem::path(DNX_VFS_FIXTURES) / "loose");
  Bga bga;
  bga.load(renderer, ResourceId("bga/animation.json"));
  for (double time : {0., 1., 2., 0.}) {
    renderer.beginFrame(Color::rgb(0, 0, 0));
    bga.draw(renderer, time, time);
    const auto left = pixel(renderer, 640, 360);
    const auto right = pixel(renderer, 840, 360);
    expect((time == 0 ? left.r == 255 : left.r == 0) &&
               (time == 1 ? right.r == 255 : right.r == 0),
           "drawing follows movement and visibility, and seeking restores the "
           "same frame");
    renderer.endFrame();
  }
  bga.load(renderer, ResourceId("bga/music.json"));
  renderer.beginFrame(Color::rgb(0, 0, 0));
  bga.draw(renderer, 100, 100, 2.5);
  expect(pixel(renderer, 840, 360).r == 255 && pixel(renderer, 640, 360).r == 0,
         "Animator loops follow audio bars independently of note calibration");
  renderer.endFrame();
  bga.load(renderer, ResourceId("bga/independent.json"));
  struct ClockFrame {
    double bars, seconds, audioBars;
    int x, y, red;
  };
  for (const auto &frame : {ClockFrame{1, .5, 1, 690, 560, 255},
                            ClockFrame{2, .5, 1, 690, 360, 255},
                            ClockFrame{2.5, 2.5, 3, 690, 310, 255},
                            ClockFrame{2.5, 2.5, 2, 690, 310, 64},
                            ClockFrame{3.5, 4.5, 3, 690, 310, 255},
                            ClockFrame{1, .5, 1, 690, 560, 255},
                            ClockFrame{-1, -1, -1, 640, 560, 64}}) {
    renderer.beginFrame(Color::rgb(0, 0, 0));
    bga.draw(renderer, frame.bars, frame.seconds, frame.audioBars);
    expect(std::abs(pixel(renderer, frame.x, frame.y).r - frame.red) <= 1 &&
               pixel(renderer, 640, 360).r == 0,
           "independent track clocks preserve state speed, activation, looping "
           "and backward seeking without changing the serialized pose");
    renderer.endFrame();
  }
  bga.clear();
  bga.load(renderer, ResourceId("bga/particles-world.json"));
  for (const auto &frame : {ClockFrame{.5, .5, .5, 660, 360, 255},
                            ClockFrame{1.5, 1.5, 1.5, 727, 360, 255},
                            ClockFrame{4.5, 4.5, 4.5, 927, 360, 255},
                            ClockFrame{.5, .5, .5, 660, 360, 255}}) {
    renderer.beginFrame(Color::rgb(0, 0, 0));
    bga.draw(renderer, frame.bars, frame.seconds, frame.audioBars);
    expect(pixel(renderer, frame.x, frame.y).r == frame.red &&
               pixel(renderer, 640, 360).r == 0,
           "world particles retain the emitter transform at birth and restore "
           "their trajectories after cache eviction and backward seeking");
    renderer.endFrame();
  }
  renderer.beginFrame(Color::rgb(0, 0, 0));
  bga.draw(renderer, 5, 5, 5);
  expect(pixel(renderer, 940, 360).r == 0,
         "disabling an emitter clears its remaining particles at the boundary");
  renderer.endFrame();
  bga.load(renderer, ResourceId("bga/particles-local.json"));
  renderer.beginFrame(Color::rgb(0, 0, 0));
  bga.draw(renderer, .5, .5, .5);
  expect(pixel(renderer, 693, 360).r == 255 && pixel(renderer, 660, 360).r == 0,
         "local particles follow the current emitter transform");
  renderer.endFrame();
  bga.load(renderer, ResourceId("bga/particles-shape-scale.json"));
  renderer.beginFrame(Color::rgb(0, 0, 0));
  bga.draw(renderer, .5, .5, .5);
  expect(pixel(renderer, 693, 360).r == 255 && pixel(renderer, 710, 360).r == 0,
         "shape scaling preserves particle speed and billboard diameter");
  renderer.endFrame();
  bga.load(renderer, ResourceId("bga/particles-cone.json"));
  renderer.beginFrame(Color::rgb(0, 0, 0));
  bga.draw(renderer, .5, .5, .5);
  expect(pixel(renderer, 640, 360).r == 255,
         "Cone emits from its base disk independently of ConeVolume length");
  renderer.endFrame();
  bga.load(renderer, ResourceId("bga/particles-multiply.json"));
  renderer.beginFrame(Color::rgb(80, 100, 160));
  bga.draw(renderer, .5, .5, .5);
  const auto multiplied = pixel(renderer, 660, 360);
  expect(std::abs(multiplied.r - 80) <= 1 && std::abs(multiplied.g - 50) <= 1 &&
             std::abs(multiplied.b - 80) <= 1,
         "Multiply particles fade towards the underlying background with their "
         "alpha");
  renderer.endFrame();
  bga.clear();
  ScenePresentation presentation;
  bga.load(renderer, ResourceId("bga/reactions.json"));
  std::vector<JudgmentEvent> reactionEvents(
      20, {0, 0, Judgment::Perfect, 1, NoteType::Tap});
  renderer.beginFrame(Color::rgb(0, 0, 0));
  bga.draw(renderer, 1.1, 1.1, 1.1,
           std::span<const JudgmentEvent>(reactionEvents).first(19));
  expect(pixel(renderer, 662, 360).r == 255,
         "nineteen hits retain the normal BGA animation");
  renderer.endFrame();
  renderer.beginFrame(Color::rgb(0, 0, 0));
  bga.draw(renderer, 1.1, 1.1, 1.1, reactionEvents);
  expect(pixel(renderer, 662, 360).r == 0 && pixel(renderer, 640, 360).r == 0,
         "the twentieth hit enters the authored combo state");
  renderer.endFrame();
  reactionEvents.push_back({0, 0, Judgment::Miss, 3, NoteType::Tap});
  for (const double time : {3.5, 1.1, 3.5}) {
    renderer.beginFrame(Color::rgb(0, 0, 0));
    bga.draw(renderer, time, time, time, reactionEvents);
    expect(pixel(renderer, 640, 460).r == (time == 3.5 ? 255 : 0),
           "MISS reactions restore deterministically when seeking in either "
           "direction");
    renderer.endFrame();
  }
  bga.clear();
  const ResourceId cover("bga/white.png"), animation("bga/animation.json");
  for (float shade : {0.f, 64.f, 160.f}) {
    renderer.beginFrame(Color::rgb(0, 0, 0));
    presentation.background(renderer, cover, shade);
    const auto staticPixel = pixel(renderer, 640, 360);
    renderer.beginFrame(Color::rgb(0, 0, 0));
    presentation.background(renderer, cover, shade, animation);
    expect(std::abs(pixel(renderer, 640, 360).r - staticPixel.r) <= 1,
           "the same shade attenuates cover and BGA brightness equally");
  }
  for (float opacity : {1.f, .5f, 0.f}) {
    renderer.beginFrame(Color::rgb(0, 0, 0));
    presentation.background(renderer, cover, 0, animation, 0, 0, opacity);
    const auto value = pixel(renderer, 640, 360);
    expect(value.r == 255 && std::abs(value.g - 255 * (1 - opacity)) <= 1,
           "the outgoing BGA blends progressively into the static cover");
  }
  renderer.beginFrame(Color::rgb(0, 0, 0));
  presentation.background(renderer, cover, 0);
  const auto result = pixel(renderer, 640, 360);
  expect(result.r == 255 && result.g == 255 && result.b == 255,
         "the result background retains only the static cover");
  presentation.clear();
  bga.load(renderer, ResourceId("bga/mesh.json"));
  for (double seconds : {0., 2., 4., 0.}) {
    renderer.beginFrame(Color::rgb(0, 0, 0));
    bga.draw(renderer, 100, seconds);
    expect(pixel(renderer, 640, 360).g == (seconds == 2 ? 0 : 255),
           "perspective geometry follows the audio camera, loops and seeks");
  }
  bga.clear();
  for (const auto name :
       {"bga/mesh-screen.json", "bga/mesh-screen-legacy.json"}) {
    bga.load(renderer, ResourceId(name));
    for (double seconds : {0., 2., 0.}) {
      renderer.beginFrame(Color::rgb(0, 0, 0));
      bga.draw(renderer, 0, seconds);
      const auto left = pixel(renderer, 400, 360);
      const auto right = pixel(renderer, 880, 360);
      const bool legacy =
          std::string_view(name).find("legacy") != std::string_view::npos;
      expect(
          std::abs(left.r - 64) <= 2 &&
              std::abs(left.g - (legacy ? 96 : 176)) <= 2 &&
              std::abs(left.b - (legacy ? 128 : 192)) <= 2 &&
              std::abs(right.r - 128) <= 2 &&
              std::abs(right.g - (legacy ? 64 : 160)) <= 2 &&
              std::abs(right.b - (legacy ? 32 : 144)) <= 2,
          "disabled legacy circles never draw, while static Screen materials "
          "preserve the wall texture");
      renderer.endFrame();
    }
    bga.clear();
  }
  // Exercise the actual backend directly when run with a GPU renderer. This
  // prevents a silent fallback from making the hardware checks pass.
  if (SDL_GetGPURendererDevice(renderer.handle())) {
    {
      const ResourceId file("bga/mesh-depth.json");
      BgaMeshGpu gpu(renderer, file, readJson(file));
      for (double seconds : {0., 3., 0.}) {
        renderer.beginFrame(Color::rgb(0, 0, 0));
        gpu.draw(renderer, seconds);
        const auto value = pixel(renderer, 640, 360);
        expect(value.r == 0 && value.g == 255 && std::abs(value.b - 129) <= 1,
               "GPU depth rejects hidden glow and near/far-plane geometry, "
               "and visible glow adds over the nearest solid");
        renderer.endFrame();
      }
      auto *window = SDL_GetRenderWindow(renderer.handle());
      expect(SDL_SetWindowSize(window, 960, 540), "window resizes");
      SDL_PumpEvents();
      renderer.beginFrame(Color::rgb(0, 0, 0));
      gpu.draw(renderer, 0);
      expect(pixel(renderer, 480, 270).g == 255,
             "GPU color and depth targets follow output resizing");
      renderer.endFrame();
      expect(SDL_SetWindowSize(window, 1280, 720), "window size restores");
      SDL_PumpEvents();
    }
    {
      const ResourceId file("bga/mesh-clip.json");
      BgaMeshGpu gpu(renderer, file, readJson(file));
      renderer.beginFrame(Color::rgb(0, 0, 0));
      gpu.draw(renderer, 0);
      const auto value = pixel(renderer, 640, 360);
      expect(
          value.r == 0 && value.g == 255 && value.b == 0,
          "GPU clips triangles crossing the near plane and culls back faces");
      renderer.endFrame();
    }
  }
  for (float opacity : {1.f, .5f, 0.f}) {
    renderer.beginFrame(Color::rgb(0, 0, 0));
    presentation.background(renderer, cover, 0, ResourceId("bga/mesh.json"), 0,
                            0, opacity);
    const auto value = pixel(renderer, 640, 360);
    expect(value.g == 255 && std::abs(value.r - 255 * (1 - opacity)) <= 1,
           "3D backgrounds compose into the existing cover transition");
    renderer.endFrame();
  }
  presentation.clear();
  renderer.shutdown();
  SDL_Quit();
  std::println("BGA curves, sampled signals, rendering and seeking passed");
  return 0;
} catch (const std::exception &error) {
  std::println(stderr, "BGA: {}", error.what());
  return 1;
}
