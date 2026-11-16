#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <numeric>
#include <optional>
#include <print>
#include <string>
#include <string_view>

#include "dnx/app.h"
#include "dnx/pathutil.h"
#include "dnx/platform.h"
#include "dnx/resources.h"
#include <SDL3/SDL_main.h>

namespace {

struct Options {
  dnx::ResourceId libraryIndex{"packages/index.json"};
  std::optional<std::string> assetSource;
  std::optional<std::filesystem::path> musicPackages;
  std::string shot;
  int stage = -1;
  bool bleed = false;
  bool mirror = false;
  std::optional<dnx::NarrowMode> narrow;
  std::optional<dnx::DevelopmentResult> result;
  bool directResult = false;
  std::optional<dnx::AutoMode> autoMode;
  std::optional<std::uint32_t> testSeed;
  std::optional<std::array<double, 3>> testWeights;
  std::optional<std::pair<int, int>> windowSize;
  int song = -1;
  int chart = 0;
  std::optional<dnx::FrameMode> frameMode;
  std::optional<double> bars;
  int frames = 3;
  std::optional<double> runSeconds; // headless: run the real loop for N s
};

void usage() {
  std::println(
      stderr,
      "usage: rdnx [libraryIndex] [options]\n"
      "\n"
      "  libraryIndex            logical library index (default: "
      "packages/index.json)\n"
      "  --assets SOURCE      resource directory or .rpak archive\n"
      "  --packages DIR       external music package directory\n"
      "  --shot FILE          render one frame to PNG and exit\n"
      "  --stage N            0 = song select, 1 = gameplay, 2 = settings, 3 = "
      "results, 4 = startup\n"
      "  --song N             song index in the library index\n"
      "  --chart N            chart index within that song\n"
      "  --bars T             seek gameplay to bar T before the screenshot\n"
      "  --result MODE        developer ending: ap, fc, cleared, failed\n"
      "  --direct-result      skip the developer ending animation\n"
      "  --auto MODE          full or test (development preview)\n"
      "  --test-seed N        repeatable TEST random seed\n"
      "  --test-weights P G M TEST judgment weights (default 80 18 2)\n"
      "  --narrow MODE        off, 75 or 50 percent note width\n"
      "  --mirror             enable Mirror mode\n"
      "  --bleed              enable Bleed mode\n"
      "  --frames N           frames to settle before the shot (default 3)\n"
      "  --size WIDTHxHEIGHT   window dimensions\n"
      "  --fps MODE           unlimited, 120, 60, vsync\n"
      "  --run SECONDS        run the real loop for N seconds, printing the\n"
      "                       audio position and bar clock, then exit");
}

[[noreturn]] void die(std::string_view msg) {
  std::println(stderr, "error: {}", msg);
  std::exit(2);
}

int toInt(std::string_view s, std::string_view what) {
  try {
    return std::stoi(std::string{s});
  } catch (const std::exception &) {
    die(std::format("{} expects an integer, got '{}'", what, s));
  }
}

double toDouble(std::string_view s, std::string_view what) {
  try {
    return std::stod(std::string{s});
  } catch (const std::exception &) {
    die(std::format("{} expects a number, got '{}'", what, s));
  }
}

Options parseArgs(int argc, char **argv) {
  Options o;
  for (int i = 1; i < argc; ++i) {
    std::string_view a = argv[i];
    auto next = [&](std::string_view what) -> std::string_view {
      if (i + 1 >= argc) {
        die(std::format("{} needs a value", what));
      }
      return argv[++i];
    };

    if (a == "--assets") {
      o.assetSource = next("--assets");
    } else if (a == "--packages") {
      o.musicPackages = dnx::pathFromUtf8(next("--packages"));
    } else if (a == "--shot") {
      o.shot = next("--shot");
    } else if (a == "--stage") {
      o.stage = toInt(next("--stage"), "--stage");
    } else if (a == "--song") {
      o.song = toInt(next("--song"), "--song");
    } else if (a == "--chart") {
      o.chart = toInt(next("--chart"), "--chart");
    } else if (a == "--bars") {
      o.bars = toDouble(next("--bars"), "--bars");
    } else if (a == "--frames") {
      o.frames = toInt(next("--frames"), "--frames");
    } else if (a == "--size") {
      const auto dimensions = next("--size");
      const auto separator = dimensions.find('x');
      if (separator == std::string_view::npos) {
        die("--size expects WIDTHxHEIGHT");
      }
      o.windowSize = {{toInt(dimensions.substr(0, separator), "width"),
                       toInt(dimensions.substr(separator + 1), "height")}};
    } else if (a == "--result") {
      o.result = dnx::parseDevelopmentResult(next("--result"));
    } else if (a == "--direct-result") {
      o.directResult = true;
    } else if (a == "--auto") {
      o.autoMode = dnx::parseAutoMode(next("--auto"));
    } else if (a == "--test-seed") {
      o.testSeed =
          static_cast<std::uint32_t>(toInt(next("--test-seed"), "seed"));
    } else if (a == "--test-weights") {
      std::array<double, 3> weights;
      for (auto &weight : weights) {
        weight = toDouble(next("--test-weights"), "weight");
      }
      if (std::ranges::any_of(weights,
                              [](double weight) { return weight < 0; }) ||
          std::accumulate(weights.begin(), weights.end(), 0.0) <= 0) {
        die("TEST weights must be nonnegative with a positive total");
      }
      o.testWeights = weights;
    } else if (a == "--narrow") {
      o.narrow = dnx::parseNarrow(next("--narrow"));
    } else if (a == "--mirror") {
      o.mirror = true;
    } else if (a == "--bleed") {
      o.bleed = true;
    } else if (a == "--fps") {
      o.frameMode = dnx::parseFrameMode(next("--fps"));
    } else if (a == "--run") {
      o.runSeconds = toDouble(next("--run"), "--run");
    } else if (a == "-h" || a == "--help") {
      usage();
      std::exit(0);
    } else if (!a.empty() && a.front() != '-') {
      o.libraryIndex = a.starts_with("res://") ? dnx::ResourceId::fromUri(a)
                                               : dnx::ResourceId(a);
    } else {
      usage();
      die(std::format("unknown option: {}", a));
    }
  }
  return o;
}

} // namespace

int main(int argc, char **argv) try {
  dnx::platform::initialize();

  const Options opt = parseArgs(argc, argv);

  if (opt.assetSource) {
    dnx::resources().useSource(dnx::pathFromUtf8(*opt.assetSource));
  }
  dnx::App app;
  const bool startup = opt.stage == 4 || (opt.stage < 0 && opt.song < 0 &&
                                          opt.shot.empty() && !opt.result);
  if (!app.init(opt.libraryIndex, {}, opt.musicPackages,
                startup ? dnx::StartupMode::Interactive
                        : dnx::StartupMode::Direct)) {
    app.shutdown();
    return 1;
  }

  if (opt.windowSize) {
    SDL_SetWindowSize(SDL_GetRenderWindow(app.state().render.handle()),
                      opt.windowSize->first, opt.windowSize->second);
  }
  auto &gameOptions = app.state().settings.gameOptions;
  if (opt.bleed) {
    gameOptions.bleed = true;
  }
  if (opt.mirror) {
    gameOptions.mirror = true;
  }
  if (opt.narrow) {
    gameOptions.narrow = *opt.narrow;
  }
  if (opt.autoMode) {
    gameOptions.autoplay.mode = *opt.autoMode;
  }
  if (opt.testSeed) {
    gameOptions.autoplay.testSeed = *opt.testSeed;
  }
  if (opt.testWeights) {
    gameOptions.autoplay.testWeights = *opt.testWeights;
  }
  if (opt.frameMode) {
    app.setFrameMode(*opt.frameMode, false);
  }

  if (opt.runSeconds) {
    if (opt.song < 0) {
      if (!startup) {
        app.setStage(opt.stage >= 0 ? opt.stage : 0);
      }
      if (opt.result) {
        app.previewResult(*opt.result, opt.directResult);
      }
      app.runFor(*opt.runSeconds);
      if (!opt.shot.empty()) {
        app.screenshot(opt.shot, opt.frames);
      }
      app.shutdown();
      return 0;
    }
    app.state().currentSong = opt.song;
    app.state().currentChart = opt.chart;
    if (!app.loadChartAt(opt.song, opt.chart)) {
      die(std::format("failed to load song {} chart {}", opt.song, opt.chart));
    }
    app.setStage(1);
    app.state().playing = true;
    if (opt.bars) {
      app.seekBars(*opt.bars);
    }
    app.state().audio.play();
    if (opt.result) {
      app.previewResult(*opt.result, opt.directResult);
    }
    app.runFor(*opt.runSeconds);
    if (!opt.shot.empty()) {
      app.screenshot(opt.shot, opt.frames);
    }
    app.shutdown();
    return 0;
  }

  if (!opt.shot.empty()) {
    const int stage = opt.stage >= 0 ? opt.stage : (opt.song >= 0 ? 1 : 0);
    if (opt.song >= 0) {
      app.state().currentSong = opt.song;
      app.state().currentChart = opt.chart;
      if (!app.loadChartAt(opt.song, opt.chart)) {
        std::println(stderr, "failed to load song {} chart {}", opt.song,
                     opt.chart);
        app.shutdown();
        return 1;
      }
    }
    if (stage == 2 && opt.song >= 0) {
      app.setStage(0);
    }
    if (stage == 3) {
      app.setStage(1);
      app.seekBars(app.state().chart.lastNoteTime() + app.state().windows.miss +
                   1);
    }
    if (stage != 4) {
      app.setStage(stage);
    }
    if (opt.bars) {
      app.seekBars(*opt.bars);
    }

    if (opt.result) {
      app.previewResult(*opt.result, opt.directResult);
    }
    const bool ok = app.screenshot(opt.shot, opt.frames);
    if (ok) {
      std::println(stderr, "wrote {}", opt.shot);
    } else {
      std::println(stderr, "screenshot failed: {}", opt.shot);
    }
    app.shutdown();
    return ok ? 0 : 1;
  }

  app.run();
  app.shutdown();
  return 0;
}

catch (const std::exception &error) {
  std::println(stderr, "rdnx: {}", error.what());
  return 1;
}
