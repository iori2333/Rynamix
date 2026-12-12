#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include "dnx/app.h"
#include "dnx/pathutil.h"
#include "dnx/platform.h"
#include "dnx/print.h"
#include "dnx/resources.h"
#include <SDL3/SDL_main.h>

namespace {

struct Options {
  dnx::ResourceId libraryIndex{"packages/index.json"};
  std::optional<std::string> assetSource;
  std::optional<std::filesystem::path> musicPackages;
  std::optional<std::filesystem::path> themes;
  std::optional<dnx::Stage> stage;
  bool bleed = false;
  bool mirror = false;
  std::optional<dnx::NarrowMode> narrow;
  std::optional<dnx::AutoMode> autoMode;
  std::optional<std::pair<int, int>> windowSize;
  int song = -1;
  int chart = 0;
  std::optional<dnx::FrameMode> frameMode;
  std::optional<double> bars;
  std::optional<double> runSeconds; // headless: run the real loop for N s
};

void usage() {
  dnx::println(
      stderr,
      "usage: rdnx [libraryIndex] [options]\n"
      "\n"
      "  libraryIndex            logical library index (default: "
      "packages/index.json)\n"
      "  --assets SOURCE      resource directory or .rpak archive\n"
      "  --themes DIR         external gameplay theme directory\n"
      "  --packages DIR       external music package directory\n"
      "  --stage N            0 = song select, 1 = gameplay, 2 = settings, "
      "4 = startup, 6 = rank select\n"
      "  --song N             song index in the library index\n"
      "  --chart N            chart index within that song\n"
      "  --bars T             start gameplay at bar T\n"
      "  --auto MODE          off, l, r, lr or full\n"
      "  --narrow MODE        off, 75 or 50 percent note width\n"
      "  --mirror             enable Mirror mode\n"
      "  --bleed              enable Bleed mode\n"
      "  --size WIDTHxHEIGHT   window dimensions\n"
      "  --fps MODE           unlimited, 120, 60, vsync\n"
      "  --run SECONDS        run the real loop for N seconds, printing the\n"
      "                       audio position and bar clock, then exit");
}

[[noreturn]] void die(std::string_view msg) {
  dnx::println(stderr, "error: {}", msg);
  std::exit(2);
}

int toInt(std::string_view s, std::string_view what) {
  try {
    return std::stoi(std::string{s});
  } catch (const std::exception &) {
    die(std::format("{} expects an integer, got '{}'", what, s));
  }
}

dnx::Stage parseStage(std::string_view value) {
  switch (toInt(value, "--stage")) {
  case 0:
    return dnx::Stage::SongSelect;
  case 1:
    return dnx::Stage::Gameplay;
  case 2:
    return dnx::Stage::Settings;
  case 4:
    return dnx::Stage::Startup;
  case 6:
    return dnx::Stage::RankSelect;
  default:
    die("--stage expects 0, 1, 2, 4 or 6");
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
    } else if (a == "--themes") {
      o.themes = dnx::pathFromUtf8(next("--themes"));
    } else if (a == "--packages") {
      o.musicPackages = dnx::pathFromUtf8(next("--packages"));
    } else if (a == "--stage") {
      o.stage = parseStage(next("--stage"));
    } else if (a == "--song") {
      o.song = toInt(next("--song"), "--song");
    } else if (a == "--chart") {
      o.chart = toInt(next("--chart"), "--chart");
    } else if (a == "--bars") {
      o.bars = toDouble(next("--bars"), "--bars");
    } else if (a == "--size") {
      const auto dimensions = next("--size");
      const auto separator = dimensions.find('x');
      if (separator == std::string_view::npos) {
        die("--size expects WIDTHxHEIGHT");
      }
      o.windowSize = {{toInt(dimensions.substr(0, separator), "width"),
                       toInt(dimensions.substr(separator + 1), "height")}};
    } else if (a == "--auto") {
      o.autoMode = dnx::parseAutoMode(next("--auto"));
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
  using dnx::Stage;
  const bool startup =
      opt.stage == Stage::Startup || (!opt.stage && opt.song < 0);
  if (!app.init(opt.libraryIndex, {}, opt.musicPackages,
                startup ? dnx::StartupMode::Interactive
                        : dnx::StartupMode::Direct,
                opt.themes)) {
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
  if (opt.frameMode) {
    app.setFrameMode(*opt.frameMode, false);
  }

  if (!startup) {
    const Stage stage = opt.stage.value_or(opt.song >= 0 ? Stage::Gameplay
                                                        : Stage::SongSelect);
    if (opt.song >= 0 || stage == Stage::Gameplay) {
      const int song = opt.song >= 0 ? opt.song : 0;
      if (!app.loadChartAt(song, opt.chart)) {
        dnx::println(stderr, "failed to load song {} chart {}", song,
                     opt.chart);
        app.shutdown();
        return 1;
      }
    }
    if (stage == Stage::Settings && opt.song >= 0) {
      app.setStage(Stage::SongSelect);
    }
    app.setStage(stage);
    if (stage == Stage::Gameplay) {
      if (opt.bars) {
        app.seekBars(*opt.bars);
      }
      app.state().playing = true;
      app.state().audio.play();
    }
  }

  if (opt.runSeconds) {
    app.runFor(*opt.runSeconds);
  } else {
    app.run();
  }
  app.shutdown();
  return 0;
}

catch (const std::exception &error) {
  dnx::println(stderr, "rdnx: {}", error.what());
  return 1;
}
