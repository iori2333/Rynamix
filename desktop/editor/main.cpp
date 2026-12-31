#include <cstdlib>
#include <filesystem>
#include <format>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <nlohmann/json.hpp>

#include <dnx/editor/audio_analysis.h>
#include <dnx/editor/document.h>
#include <dnx/editor/protocol.h>
#include <dnx/editor/serializer.h>
#include <dnx/editor/validator.h>
#include <dnx/pathutil.h>
#include <dnx/platform.h>
#include <dnx/print.h>
#include <dnx/resources.h>
#include <dnx/theme.h>
#include "gui.h"
#include "ipc.h"
#include "preview.h"

namespace {

using namespace dnx;
using namespace dnx::editor;

void printUsage() {
  dnx::println(
      stderr,
      "usage: rdnx-editor [open] [chart.json] [gui options]\n"
      "       rdnx-editor <command> [options]\n"
      "\n"
      "GUI options (default when no subcommand or 'open'):\n"
      "  --audio FILE         Preload song audio file\n"
      "  --cover FILE         Preload song cover image\n"
      "  --assets SOURCE      Resource directory or .rpak archive\n"
      "  --themes DIR         External themes directory\n"
      "  --theme ID           Theme ID (default: default)\n"
      "  --ipc [PORT]         Enable localhost JSON-RPC IPC (default: 47820)\n"
      "\n"
      "Headless Commands:\n"
      "  inspect <chart.json>                  Inspect chart metadata, "
      "density, "
      "and diagnostics\n"
      "  validate <chart.json>                 Validate chart structure and "
      "gameplay rules\n"
      "  query <chart.json> [filters]          Query notes in a bar/lane/type "
      "range\n"
      "  patch <chart.json> --ops ...          Apply atomic JSON edit "
      "operations\n"
      "  render-preview <chart.json> --out P   Render playfield or 2D timeline "
      "PNG preview\n"
      "  render-audio <chart.json> --out W     Render offline mixed audio + "
      "hitsounds WAV\n"
      "  export-song-zip --chart C --audio A --out Z\n"
      "                                        Export standalone importable "
      "song ZIP\n"
      "  analyze-tempo <audio>                 Estimate BPM candidates and "
      "first-beat offset\n"
      "  analyze-sections <audio>              Compute per-bar energy and "
      "structural sections\n"
      "  extract-onsets <audio>                Extract multi-band onsets, "
      "sustain, and pitch contour\n"
      "  render-spectrogram <audio> --out P    Render spectrogram + onsets + "
      "optional chart overlay PNG\n"
      "\n"
      "Common options:\n"
      "  --assets SOURCE      Resource directory or .rpak archive\n"
      "  --themes DIR         External themes directory\n"
      "  --theme ID           Theme ID (default: default)\n"
      "  --from-bar N         Start bar (inclusive)\n"
      "  --to-bar N           End bar (inclusive)\n"
      "  --bar N              Single bar for playfield preview\n"
      "  --step N             Bar step for contact sheet (default: 0.25)\n"
      "  --cols N             Grid columns for contact sheet (default: 4)\n"
      "  --view MODE          playfield (default) or timeline\n"
      "  --width N            Output/cell width in pixels\n"
      "  --height N           Output/cell height in pixels\n"
      "  --speed F            Scroll speed for playfield preview (default: 1)\n"
      "  --grid N             Subdivision per bar for timeline (default: 4)\n"
      "  --no-ids             Hide note IDs on timeline preview\n"
      "  --audio FILE         Song audio file (for waveform / audio preview / "
      "ZIP export)\n"
      "  --metronome          Include beat metronome ticks in audio preview\n"
      "  --music-vol F        Music volume in audio preview (default: 0.75)\n"
      "  --sfx-vol F          Hit sound volume in audio preview (default: "
      "0.85)\n"
      "  --ops JSON           Inline JSON array/object of edit ops\n"
      "  --ops-file FILE      JSON file containing edit ops\n"
      "  --stdin              Read edit ops JSON from stdin\n"
      "  --out FILE           Output file path\n"
      "  --in-place           Overwrite input chart file in patch command");
}

double parseDouble(std::string_view s, std::string_view flag) {
  try {
    return std::stod(std::string{s});
  } catch (const std::exception &) {
    throw std::invalid_argument(
        std::format("{} expects a number, got '{}'", flag, s));
  }
}

int parseInt(std::string_view s, std::string_view flag) {
  try {
    return std::stoi(std::string{s});
  } catch (const std::exception &) {
    throw std::invalid_argument(
        std::format("{} expects an integer, got '{}'", flag, s));
  }
}

void writeJsonStdout(const nlohmann::json &j) {
  const auto text = j.dump(2) + "\n";
  std::fwrite(text.data(), 1, text.size(), stdout);
}

Chart loadChartFile(const std::filesystem::path &path) {
  const auto bytes = platform::readFile(path);
  return parseChartBytes(bytes);
}

std::optional<Theme> loadOptionalTheme(const std::optional<std::string> &assets,
                                       const std::optional<std::string> &themes,
                                       const std::string &themeId) {
  if (assets) {
    resources().useSource(pathFromUtf8(*assets));
  }
  const auto themeDir =
      themes ? pathFromUtf8(*themes) : platform::themesDirectory();
  try {
    const auto catalog = loadThemes(themeDir);
    if (themeId.empty() || themeId == defaultThemeId) {
      return catalog.entries.front();
    }
    return catalog.selected(themeId);
  } catch (const std::exception &) {
    return std::nullopt;
  }
}

int cmdInspect(const std::vector<std::string_view> &args) {
  if (args.empty()) {
    throw std::invalid_argument("inspect requires <chart.json>");
  }
  const auto chart = loadChartFile(pathFromUtf8(args[0]));
  writeJsonStdout(toJson(inspectChart(chart)));
  return 0;
}

int cmdValidate(const std::vector<std::string_view> &args) {
  if (args.empty()) {
    throw std::invalid_argument("validate requires <chart.json>");
  }
  const auto chart = loadChartFile(pathFromUtf8(args[0]));
  const auto diags = validateChart(chart);
  nlohmann::json list = nlohmann::json::array();
  for (const auto &d : diags) {
    list.push_back(toJson(d));
  }
  const bool valid = !hasValidationErrors(diags);
  writeJsonStdout({{"valid", valid}, {"diagnostics", std::move(list)}});
  return valid ? 0 : 1;
}

int cmdQuery(const std::vector<std::string_view> &args) {
  if (args.empty()) {
    throw std::invalid_argument("query requires <chart.json>");
  }
  const auto path = pathFromUtf8(args[0]);
  QueryFilter filter;
  for (std::size_t i = 1; i < args.size(); ++i) {
    const auto a = args[i];
    auto next = [&](std::string_view flag) {
      if (i + 1 >= args.size()) {
        throw std::invalid_argument(std::format("{} requires a value", flag));
      }
      return args[++i];
    };
    if (a == "--from-bar") {
      filter.fromBar = parseDouble(next(a), a);
    } else if (a == "--to-bar") {
      filter.toBar = parseDouble(next(a), a);
    } else if (a == "--lane") {
      const auto v = next(a);
      filter.lane = parseLaneName(v);
      if (!filter.lane) {
        throw std::invalid_argument(std::format("Invalid lane: {}", v));
      }
    } else if (a == "--type") {
      const auto v = next(a);
      filter.type = parseNoteTypeName(v);
      if (!filter.type) {
        throw std::invalid_argument(std::format("Invalid note type: {}", v));
      }
    } else {
      throw std::invalid_argument(std::format("Unknown option: {}", a));
    }
  }

  ChartDocument doc(loadChartFile(path));
  const auto notes = doc.query(filter);
  nlohmann::json items = nlohmann::json::array();
  for (const auto &n : notes) {
    items.push_back(toJson(n));
  }
  writeJsonStdout({{"count", notes.size()}, {"notes", std::move(items)}});
  return 0;
}

int cmdPatch(const std::vector<std::string_view> &args) {
  if (args.empty()) {
    throw std::invalid_argument("patch requires <chart.json>");
  }
  const auto inputPath = pathFromUtf8(args[0]);
  std::optional<std::filesystem::path> outputPath;
  bool inPlace = false;
  std::optional<std::string> opsInline;
  std::optional<std::filesystem::path> opsFile;
  bool readStdin = false;

  for (std::size_t i = 1; i < args.size(); ++i) {
    const auto a = args[i];
    auto next = [&](std::string_view flag) {
      if (i + 1 >= args.size()) {
        throw std::invalid_argument(std::format("{} requires a value", flag));
      }
      return args[++i];
    };
    if (a == "--out") {
      outputPath = pathFromUtf8(next(a));
    } else if (a == "--in-place") {
      inPlace = true;
    } else if (a == "--ops") {
      opsInline = std::string(next(a));
    } else if (a == "--ops-file") {
      opsFile = pathFromUtf8(next(a));
    } else if (a == "--stdin") {
      readStdin = true;
    } else {
      throw std::invalid_argument(std::format("Unknown option: {}", a));
    }
  }

  if (inPlace) {
    outputPath = inputPath;
  }
  if (!outputPath) {
    throw std::invalid_argument("patch requires --out <file> or --in-place");
  }

  nlohmann::json opsJson;
  if (opsInline) {
    opsJson = nlohmann::json::parse(*opsInline);
  } else if (opsFile) {
    const auto raw = platform::readFile(*opsFile);
    opsJson = nlohmann::json::parse(raw.begin(), raw.end());
  } else if (readStdin) {
    std::string body((std::istreambuf_iterator<char>(std::cin)),
                     std::istreambuf_iterator<char>());
    opsJson = nlohmann::json::parse(body);
  } else {
    throw std::invalid_argument(
        "patch requires one of --ops, --ops-file, or --stdin");
  }

  ChartDocument doc(loadChartFile(inputPath));
  const auto ops = parseEditOps(opsJson);
  const auto result = doc.apply(ops, "CLI patch");
  auto response = toJson(result);
  if (!result.ok) {
    writeJsonStdout(response);
    return 1;
  }

  const auto serialized = serializeChart(doc.chart());
  platform::writeFile(
      *outputPath, {reinterpret_cast<const std::uint8_t *>(serialized.data()),
                    serialized.size()});

  const auto diags = validateChart(doc.chart());
  nlohmann::json diagArr = nlohmann::json::array();
  for (const auto &d : diags) {
    diagArr.push_back(toJson(d));
  }
  response["output"] = pathToUtf8(*outputPath);
  response["combo"] = doc.comboCount();
  response["valid"] = !hasValidationErrors(diags);
  response["diagnostics"] = std::move(diagArr);
  writeJsonStdout(response);
  return 0;
}

int cmdRenderPreview(const std::vector<std::string_view> &args) {
  if (args.empty()) {
    throw std::invalid_argument("render-preview requires <chart.json>");
  }
  const auto chartPath = pathFromUtf8(args[0]);
  std::optional<std::filesystem::path> outPath;
  std::string view = "playfield";
  std::optional<std::string> assets;
  std::optional<std::string> themes;
  std::string themeId = defaultThemeId;
  std::optional<std::filesystem::path> audioPath;

  PlayfieldPreviewOptions pf;
  TimelinePreviewOptions tl;
  bool customWidth = false;
  bool customHeight = false;
  int width = 960;
  int height = 540;

  for (std::size_t i = 1; i < args.size(); ++i) {
    const auto a = args[i];
    auto next = [&](std::string_view flag) {
      if (i + 1 >= args.size()) {
        throw std::invalid_argument(std::format("{} requires a value", flag));
      }
      return args[++i];
    };
    if (a == "--out") {
      outPath = pathFromUtf8(next(a));
    } else if (a == "--view") {
      view = std::string(next(a));
    } else if (a == "--assets") {
      assets = std::string(next(a));
    } else if (a == "--themes") {
      themes = std::string(next(a));
    } else if (a == "--theme") {
      themeId = std::string(next(a));
    } else if (a == "--audio") {
      audioPath = pathFromUtf8(next(a));
    } else if (a == "--bar") {
      pf.bar = parseDouble(next(a), a);
    } else if (a == "--from-bar") {
      const double v = parseDouble(next(a), a);
      pf.fromBar = v;
      tl.fromBar = v;
    } else if (a == "--to-bar") {
      const double v = parseDouble(next(a), a);
      pf.toBar = v;
      tl.toBar = v;
    } else if (a == "--step") {
      pf.step = parseDouble(next(a), a);
    } else if (a == "--cols") {
      pf.cols = parseInt(next(a), a);
    } else if (a == "--width") {
      width = parseInt(next(a), a);
      customWidth = true;
    } else if (a == "--height") {
      height = parseInt(next(a), a);
      customHeight = true;
    } else if (a == "--speed") {
      pf.scrollSpeed = static_cast<float>(parseDouble(next(a), a));
    } else if (a == "--grid") {
      tl.gridDiv = parseInt(next(a), a);
    } else if (a == "--no-ids") {
      tl.showNoteIds = false;
    } else if (a == "--no-chord") {
      pf.chordHighlight = false;
    } else if (a == "--no-guides") {
      pf.showMeasureGuides = false;
    } else {
      throw std::invalid_argument(std::format("Unknown option: {}", a));
    }
  }

  if (!outPath) {
    throw std::invalid_argument("render-preview requires --out <file.png>");
  }

  if (!SDL_Init(SDL_INIT_VIDEO)) {
    throw std::runtime_error(std::string("SDL_Init: ") + SDL_GetError());
  }
  struct SdlGuard {
    ~SdlGuard() { SDL_Quit(); }
  } sdlGuard;

  const auto chart = loadChartFile(chartPath);
  const auto theme = loadOptionalTheme(assets, themes, themeId);

  RenderedImage image;
  if (view == "playfield") {
    if (!theme) {
      throw std::runtime_error(
          "Playfield preview requires valid assets/theme (--assets)");
    }
    pf.width = customWidth ? width : 960;
    pf.height = customHeight ? height : 540;
    image = renderPlayfieldPreview(chart, *theme, pf);
  } else if (view == "timeline") {
    tl.width = customWidth ? width : 960;
    tl.height = customHeight ? height : 1080;
    WaveformData wave;
    if (audioPath) {
      wave = decodeWaveform(platform::readFile(*audioPath));
    }
    image = renderTimelinePreview(chart, theme ? &*theme : nullptr,
                                  wave.empty() ? nullptr : &wave, tl);
  } else {
    throw std::invalid_argument(
        "Unknown --view (expected playfield or timeline)");
  }

  platform::writeFile(*outPath, image.png);
  writeJsonStdout({{"ok", true},
                   {"view", view},
                   {"output", pathToUtf8(*outPath)},
                   {"width", image.width},
                   {"height", image.height},
                   {"frames", image.frameCount},
                   {"bytes", image.png.size()}});
  return 0;
}

int cmdRenderAudio(const std::vector<std::string_view> &args) {
  if (args.empty()) {
    throw std::invalid_argument("render-audio requires <chart.json>");
  }
  const auto chartPath = pathFromUtf8(args[0]);
  std::optional<std::filesystem::path> outPath;
  std::optional<std::filesystem::path> audioPath;
  std::optional<std::string> assets;
  std::optional<std::string> themes;
  std::string themeId = defaultThemeId;
  AudioPreviewOptions opts;

  for (std::size_t i = 1; i < args.size(); ++i) {
    const auto a = args[i];
    auto next = [&](std::string_view flag) {
      if (i + 1 >= args.size()) {
        throw std::invalid_argument(std::format("{} requires a value", flag));
      }
      return args[++i];
    };
    if (a == "--out") {
      outPath = pathFromUtf8(next(a));
    } else if (a == "--audio") {
      audioPath = pathFromUtf8(next(a));
    } else if (a == "--assets") {
      assets = std::string(next(a));
    } else if (a == "--themes") {
      themes = std::string(next(a));
    } else if (a == "--theme") {
      themeId = std::string(next(a));
    } else if (a == "--from-bar") {
      opts.fromBar = parseDouble(next(a), a);
    } else if (a == "--to-bar") {
      opts.toBar = parseDouble(next(a), a);
    } else if (a == "--metronome") {
      opts.metronome = true;
    } else if (a == "--music-vol") {
      opts.musicVolume = static_cast<float>(parseDouble(next(a), a));
    } else if (a == "--sfx-vol") {
      opts.sfxVolume = static_cast<float>(parseDouble(next(a), a));
    } else {
      throw std::invalid_argument(std::format("Unknown option: {}", a));
    }
  }

  if (!outPath) {
    throw std::invalid_argument("render-audio requires --out <file.wav>");
  }

  const auto chart = loadChartFile(chartPath);
  const auto theme = loadOptionalTheme(assets, themes, themeId);
  std::vector<std::uint8_t> audioBytes;
  if (audioPath) {
    audioBytes = platform::readFile(*audioPath);
  }
  const auto rendered =
      renderAudioPreview(chart, theme ? &*theme : nullptr, audioBytes, opts);
  platform::writeFile(*outPath, rendered.wav);
  writeJsonStdout({{"ok", true},
                   {"output", pathToUtf8(*outPath)},
                   {"sampleRate", rendered.sampleRate},
                   {"channels", rendered.channels},
                   {"durationSeconds", rendered.durationSeconds},
                   {"hitEvents", rendered.hitEvents},
                   {"bytes", rendered.wav.size()}});
  return 0;
}

int cmdExportSongZip(const std::vector<std::string_view> &args) {
  std::vector<std::filesystem::path> chartPaths;
  std::optional<std::filesystem::path> audioPath;
  std::optional<std::filesystem::path> coverPath;
  std::optional<std::filesystem::path> outPath;
  std::optional<std::string> id, name, author, genre;
  std::optional<double> duration;

  for (std::size_t i = 0; i < args.size(); ++i) {
    const auto a = args[i];
    auto next = [&](std::string_view flag) {
      if (i + 1 >= args.size()) {
        throw std::invalid_argument(std::format("{} requires a value", flag));
      }
      return args[++i];
    };
    if (a == "--chart") {
      chartPaths.push_back(pathFromUtf8(next(a)));
    } else if (a == "--audio") {
      audioPath = pathFromUtf8(next(a));
    } else if (a == "--cover") {
      coverPath = pathFromUtf8(next(a));
    } else if (a == "--out") {
      outPath = pathFromUtf8(next(a));
    } else if (a == "--id") {
      id = std::string(next(a));
    } else if (a == "--name") {
      name = std::string(next(a));
    } else if (a == "--author") {
      author = std::string(next(a));
    } else if (a == "--genre") {
      genre = std::string(next(a));
    } else if (a == "--duration") {
      duration = parseDouble(next(a), a);
    } else {
      throw std::invalid_argument(std::format("Unknown option: {}", a));
    }
  }

  if (chartPaths.empty() || !audioPath || !outPath) {
    throw std::invalid_argument(
        "export-song-zip requires --chart, --audio, and --out");
  }

  SongExportSpec spec;
  spec.audioBytes = platform::readFile(*audioPath);
  spec.audioName = pathToUtf8(audioPath->filename());
  if (coverPath) {
    spec.coverBytes = platform::readFile(*coverPath);
    spec.coverName = pathToUtf8(coverPath->filename());
  }

  for (const auto &cp : chartPaths) {
    auto chart = loadChartFile(cp);
    std::string chartId =
        chart.mapId.empty() ? pathToUtf8(cp.stem()) : chart.mapId;
    spec.charts.push_back(
        {chartId, "maps/" + pathToUtf8(cp.filename()), std::move(chart)});
  }

  const auto &primary = spec.charts.front().chart;
  spec.id =
      id.value_or(primary.songId.empty() ? "custom_song" : primary.songId);
  spec.name =
      name.value_or(primary.songName.empty() ? spec.id : primary.songName);
  spec.author = author.value_or("Unknown");
  spec.genre = genre.value_or("Electronic");
  spec.bpm = primary.barPerMin > 0.f ? primary.barPerMin * 4.f : 120.f;
  spec.durationSeconds = duration.value_or(probeAudioDuration(spec.audioBytes));
  if (!(spec.durationSeconds > 0.0)) {
    spec.durationSeconds =
        std::max(1.0, audioSeconds(primary.lastNoteTime(), primary));
  }

  const auto zip = buildStandaloneSongZip(spec);
  platform::writeFile(*outPath, zip);
  writeJsonStdout({{"ok", true},
                   {"output", pathToUtf8(*outPath)},
                   {"id", spec.id},
                   {"charts", spec.charts.size()},
                   {"durationSeconds", spec.durationSeconds},
                   {"bytes", zip.size()}});
  return 0;
}

int cmdAnalyzeTempo(const std::vector<std::string_view> &args) {
  std::optional<std::filesystem::path> audioPath;
  TempoOptions opts;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const auto a = args[i];
    auto next = [&](std::string_view flag) {
      if (i + 1 >= args.size()) {
        throw std::invalid_argument(std::format("{} requires a value", flag));
      }
      return args[++i];
    };
    if (a == "--min-bpm") {
      opts.minBpm = parseDouble(next(a), a);
    } else if (a == "--max-bpm") {
      opts.maxBpm = parseDouble(next(a), a);
    } else if (a == "--candidates") {
      opts.maxCandidates = parseInt(next(a), a);
    } else if (!a.starts_with('-') && !audioPath) {
      audioPath = pathFromUtf8(a);
    } else {
      throw std::invalid_argument(std::format("Unknown option: {}", a));
    }
  }
  if (!audioPath) {
    throw std::invalid_argument("analyze-tempo requires <audio>");
  }
  const auto bytes = platform::readFile(*audioPath);
  const auto pcm = decodeMonoPcm(bytes, 22050);
  writeJsonStdout(toJson(estimateTempo(pcm.samples, pcm.sampleRate, opts)));
  return 0;
}

int cmdAnalyzeSections(const std::vector<std::string_view> &args) {
  std::optional<std::filesystem::path> audioPath;
  std::optional<std::filesystem::path> chartPath;
  double bpm = 120.0;
  double offset = 0.0;
  bool hasBpm = false;
  bool hasOffset = false;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const auto a = args[i];
    auto next = [&](std::string_view flag) {
      if (i + 1 >= args.size()) {
        throw std::invalid_argument(std::format("{} requires a value", flag));
      }
      return args[++i];
    };
    if (a == "--chart") {
      chartPath = pathFromUtf8(next(a));
    } else if (a == "--bpm") {
      bpm = parseDouble(next(a), a);
      hasBpm = true;
    } else if (a == "--offset") {
      offset = parseDouble(next(a), a);
      hasOffset = true;
    } else if (!a.starts_with('-') && !audioPath) {
      audioPath = pathFromUtf8(a);
    } else {
      throw std::invalid_argument(std::format("Unknown option: {}", a));
    }
  }
  if (!audioPath) {
    throw std::invalid_argument("analyze-sections requires <audio>");
  }
  double barPerMin = bpm / 4.0;
  if (chartPath) {
    const auto chart = loadChartFile(*chartPath);
    if (!hasBpm && chart.barPerMin > 0.f) {
      barPerMin = chart.barPerMin;
    }
    if (!hasOffset) {
      offset = chart.timeOffset;
    }
  }
  const auto bytes = platform::readFile(*audioPath);
  const auto pcm = decodeMonoPcm(bytes, 22050);
  if (!chartPath && !hasBpm) {
    const auto t = estimateTempo(pcm.samples, pcm.sampleRate);
    barPerMin = t.primaryBarPerMin;
    if (!hasOffset) {
      offset = t.suggestedTimeOffset;
    }
  }
  writeJsonStdout(
      toJson(analyzeSections(pcm.samples, pcm.sampleRate, barPerMin, offset)));
  return 0;
}

int cmdExtractOnsets(const std::vector<std::string_view> &args) {
  std::optional<std::filesystem::path> audioPath;
  std::optional<std::filesystem::path> chartPath;
  OnsetExtractOptions opts;
  bool hasBpm = false;
  bool hasOffset = false;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const auto a = args[i];
    auto next = [&](std::string_view flag) {
      if (i + 1 >= args.size()) {
        throw std::invalid_argument(std::format("{} requires a value", flag));
      }
      return args[++i];
    };
    if (a == "--chart") {
      chartPath = pathFromUtf8(next(a));
    } else if (a == "--bpm") {
      opts.barPerMin = parseDouble(next(a), a) / 4.0;
      hasBpm = true;
    } else if (a == "--offset") {
      opts.timeOffset = parseDouble(next(a), a);
      hasOffset = true;
    } else if (a == "--from-bar") {
      opts.fromBar = parseDouble(next(a), a);
    } else if (a == "--to-bar") {
      opts.toBar = parseDouble(next(a), a);
    } else if (a == "--grid") {
      opts.gridDiv = parseInt(next(a), a);
    } else if (a == "--band") {
      const auto b = parseBandName(next(a));
      if (!b) {
        throw std::invalid_argument("--band must be all, low, mid, or high");
      }
      opts.band = *b;
    } else if (a == "--sensitivity") {
      opts.sensitivity = static_cast<float>(parseDouble(next(a), a));
    } else if (a == "--min-interval-ms") {
      opts.minIntervalMs = parseDouble(next(a), a);
    } else if (a == "--max-events") {
      opts.maxEvents = parseInt(next(a), a);
    } else if (!a.starts_with('-') && !audioPath) {
      audioPath = pathFromUtf8(a);
    } else {
      throw std::invalid_argument(std::format("Unknown option: {}", a));
    }
  }
  if (!audioPath) {
    throw std::invalid_argument("extract-onsets requires <audio>");
  }
  if (chartPath) {
    const auto chart = loadChartFile(*chartPath);
    if (!hasBpm && chart.barPerMin > 0.f) {
      opts.barPerMin = chart.barPerMin;
    }
    if (!hasOffset) {
      opts.timeOffset = chart.timeOffset;
    }
  }
  const auto bytes = platform::readFile(*audioPath);
  const auto pcm = decodeMonoPcm(bytes, 22050);
  if (!chartPath && !hasBpm) {
    const auto t = estimateTempo(pcm.samples, pcm.sampleRate);
    opts.barPerMin = t.primaryBarPerMin;
    if (!hasOffset) {
      opts.timeOffset = t.suggestedTimeOffset;
    }
  }
  writeJsonStdout(toJson(extractOnsets(pcm.samples, pcm.sampleRate, opts)));
  return 0;
}

int cmdRenderSpectrogram(const std::vector<std::string_view> &args) {
  std::optional<std::filesystem::path> audioPath;
  std::optional<std::filesystem::path> chartPath;
  std::optional<std::filesystem::path> outPath;
  SpectrogramPreviewOptions opts;
  bool hasBpm = false;
  bool hasOffset = false;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const auto a = args[i];
    auto next = [&](std::string_view flag) {
      if (i + 1 >= args.size()) {
        throw std::invalid_argument(std::format("{} requires a value", flag));
      }
      return args[++i];
    };
    if (a == "--chart") {
      chartPath = pathFromUtf8(next(a));
    } else if (a == "--out") {
      outPath = pathFromUtf8(next(a));
    } else if (a == "--bpm") {
      opts.barPerMin = parseDouble(next(a), a) / 4.0;
      hasBpm = true;
    } else if (a == "--offset") {
      opts.timeOffset = parseDouble(next(a), a);
      hasOffset = true;
    } else if (a == "--from-bar") {
      opts.fromBar = parseDouble(next(a), a);
    } else if (a == "--to-bar") {
      opts.toBar = parseDouble(next(a), a);
    } else if (a == "--width") {
      opts.width = parseInt(next(a), a);
    } else if (a == "--height") {
      opts.height = parseInt(next(a), a);
    } else if (a == "--grid") {
      opts.gridDiv = parseInt(next(a), a);
    } else if (a == "--band") {
      const auto b = parseBandName(next(a));
      if (!b) {
        throw std::invalid_argument("--band must be all, low, mid, or high");
      }
      opts.band = *b;
    } else if (a == "--sensitivity") {
      opts.sensitivity = static_cast<float>(parseDouble(next(a), a));
    } else if (!a.starts_with('-') && !audioPath) {
      audioPath = pathFromUtf8(a);
    } else {
      throw std::invalid_argument(std::format("Unknown option: {}", a));
    }
  }
  if (!audioPath || !outPath) {
    throw std::invalid_argument(
        "render-spectrogram requires <audio> and --out <file.png>");
  }
  std::optional<Chart> chart;
  if (chartPath) {
    chart = loadChartFile(*chartPath);
    if (!hasBpm && chart->barPerMin > 0.f) {
      opts.barPerMin = chart->barPerMin;
    }
    if (!hasOffset) {
      opts.timeOffset = chart->timeOffset;
    }
  }
  const auto bytes = platform::readFile(*audioPath);
  const auto img =
      renderSpectrogramPreview(bytes, chart ? &*chart : nullptr, opts);
  platform::writeFile(*outPath, img.png);
  writeJsonStdout({{"ok", true},
                   {"output", pathToUtf8(*outPath)},
                   {"width", img.width},
                   {"height", img.height},
                   {"fromBar", opts.fromBar},
                   {"toBar", opts.toBar},
                   {"bytes", img.png.size()}});
  return 0;
}

int cmdOpenGui(const std::vector<std::string_view> &args) {
  GuiOptions opts;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const auto a = args[i];
    auto next = [&](std::string_view flag) {
      if (i + 1 >= args.size()) {
        throw std::invalid_argument(std::format("{} requires a value", flag));
      }
      return args[++i];
    };
    if (a == "--audio") {
      opts.audioPath = pathFromUtf8(next(a));
    } else if (a == "--cover") {
      opts.coverPath = pathFromUtf8(next(a));
    } else if (a == "--assets") {
      opts.assetSource = std::string(next(a));
    } else if (a == "--themes") {
      opts.themesDir = pathFromUtf8(next(a));
    } else if (a == "--theme") {
      opts.themeId = std::string(next(a));
    } else if (a == "--ipc") {
      opts.enableIpc = true;
      if (i + 1 < args.size() && !args[i + 1].starts_with('-')) {
        const int p = parseInt(args[++i], "--ipc");
        if (p < 0 || p > 65535) {
          throw std::invalid_argument("--ipc port must be in 0..65535");
        }
        opts.ipcPort = static_cast<std::uint16_t>(p);
      }
    } else if (a == "--max-frames") {
      opts.maxFrames = parseInt(next(a), a);
    } else if (a == "--hidden") {
      opts.hiddenWindow = true;
    } else if (a == "--capture-window") {
      opts.captureWindowPng = pathFromUtf8(next(a));
    } else if (!a.starts_with('-') && !opts.chartPath) {
      opts.chartPath = pathFromUtf8(a);
    } else {
      throw std::invalid_argument(std::format("Unknown option: {}", a));
    }
  }
  return runEditorGui(opts);
}

} // namespace

int main(int argc, char **argv) try {
  platform::initialize();

  if (argc < 2) {
    return runEditorGui({});
  }

  const std::string_view cmd = argv[1];
  if (cmd == "-h" || cmd == "--help") {
    printUsage();
    return 0;
  }

  std::vector<std::string_view> rest;
  rest.reserve(static_cast<std::size_t>(argc - 2));
  for (int i = 2; i < argc; ++i) {
    rest.emplace_back(argv[i]);
  }

  if (cmd == "open") {
    return cmdOpenGui(rest);
  }
  if (cmd == "inspect") {
    return cmdInspect(rest);
  }
  if (cmd == "validate") {
    return cmdValidate(rest);
  }
  if (cmd == "query") {
    return cmdQuery(rest);
  }
  if (cmd == "patch") {
    return cmdPatch(rest);
  }
  if (cmd == "render-preview") {
    return cmdRenderPreview(rest);
  }
  if (cmd == "render-audio") {
    return cmdRenderAudio(rest);
  }
  if (cmd == "export-song-zip") {
    return cmdExportSongZip(rest);
  }
  if (cmd == "analyze-tempo") {
    return cmdAnalyzeTempo(rest);
  }
  if (cmd == "analyze-sections") {
    return cmdAnalyzeSections(rest);
  }
  if (cmd == "extract-onsets") {
    return cmdExtractOnsets(rest);
  }
  if (cmd == "render-spectrogram") {
    return cmdRenderSpectrogram(rest);
  }

  // Allow launching GUI directly with flags or a chart path (e.g.
  // `rdnx-editor chart.json --ipc` or `rdnx-editor --ipc`).
  std::vector<std::string_view> guiArgs;
  guiArgs.reserve(static_cast<std::size_t>(argc - 1));
  for (int i = 1; i < argc; ++i) {
    guiArgs.emplace_back(argv[i]);
  }
  return cmdOpenGui(guiArgs);
} catch (const std::exception &error) {
  dnx::println(stderr, "rdnx-editor: {}", error.what());
  return 1;
}
