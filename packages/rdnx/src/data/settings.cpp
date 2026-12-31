#include <algorithm>
#include <stdexcept>
#include <utility>

#include <dnx/platform.h>
#include <dnx/settings.h>

namespace dnx {
std::string_view frameModeName(FrameMode mode) {
  switch (mode) {
  case FrameMode::Unlimited:
    return "unlimited";
  case FrameMode::Fps120:
    return "120";
  case FrameMode::Fps60:
    return "60";
  case FrameMode::VSync:
    return "vsync";
  }
  std::unreachable();
}

FrameMode parseFrameMode(std::string_view name) {
  for (const auto mode : frameModes) {
    if (frameModeName(mode) == name) {
      return mode;
    }
  }
  throw std::invalid_argument("Frame mode must be unlimited, 120, 60 or vsync");
}

void to_json(nlohmann::json &data, const ViewerSettings &settings) {
  data = {{"frameMode", frameModeName(settings.frameMode)},
          {"enabledThemes", settings.enabledThemes},
          {"rendererBackend", settings.rendererBackend},
          {"volume", settings.volume},
          {"bgmVolume", settings.bgmVolume},
          {"audioOffsetMs", settings.audioOffsetMs},
          {"scrollSpeed", settings.scrollSpeed},
          {"apFcIndicator", settings.apFcIndicator},
          {"particleDetail", settings.particleDetail},
          {"gameplayBackgroundTransparency",
           settings.gameplayBackgroundTransparency},
          {"hitSoundVolume", settings.hitSoundVolume},
          {"gameOptions", settings.gameOptions},
          {"librarySelection", settings.librarySelection},
          {"chordHighlight", settings.chordHighlight},
          {"chainCenterPattern", settings.chainCenterPattern},
          {"showMeasureGuides", settings.showMeasureGuides},
          {"debugHud", settings.debugHud},
          {"decorations", settings.decorations},
          {"language", languageTag(settings.language)},
          {"unlockedDecorations", settings.unlockedDecorations},
          {"packageOrder", settings.packageOrder},
          {"standaloneSongOrder", settings.standaloneSongOrder},
          {"themeOrder", settings.themeOrder}};
}

void from_json(const nlohmann::json &input, ViewerSettings &settings) {
  // Each settings group applies its own defaults, including partial groups.
  nlohmann::json data = ViewerSettings{};
  data.update(input);
  settings.frameMode = parseFrameMode(data.at("frameMode").get<std::string>());
  if (input.contains("enabledThemes")) {
    data.at("enabledThemes").get_to(settings.enabledThemes);
  } else if (const auto legacy = input.find("gameplayTheme");
             legacy != input.end() && legacy->is_string()) {
    const auto id = legacy->get<std::string>();
    settings.enabledThemes.clear();
    if (!id.empty() && id != defaultThemeId) {
      settings.enabledThemes.push_back(id);
    }
  } else {
    settings.enabledThemes.clear();
  }
  data.at("rendererBackend").get_to(settings.rendererBackend);
  data.at("volume").get_to(settings.volume);
  data.at("bgmVolume").get_to(settings.bgmVolume);
  settings.audioOffsetMs = std::clamp(data.at("audioOffsetMs").get<int>(),
                                      minAudioOffsetMs, maxAudioOffsetMs);
  data.at("scrollSpeed").get_to(settings.scrollSpeed);
  data.at("apFcIndicator").get_to(settings.apFcIndicator);
  data.at("particleDetail").get_to(settings.particleDetail);
  data.at("gameplayBackgroundTransparency")
      .get_to(settings.gameplayBackgroundTransparency);
  data.at("hitSoundVolume").get_to(settings.hitSoundVolume);
  data.at("gameOptions").get_to(settings.gameOptions);
  data.at("librarySelection").get_to(settings.librarySelection);
  data.at("chordHighlight").get_to(settings.chordHighlight);
  data.at("chainCenterPattern").get_to(settings.chainCenterPattern);
  data.at("showMeasureGuides").get_to(settings.showMeasureGuides);
  data.at("debugHud").get_to(settings.debugHud);
  data.at("decorations").get_to(settings.decorations);
  settings.language = parseLanguage(data.at("language").get<std::string>());
  data.at("unlockedDecorations").get_to(settings.unlockedDecorations);
  data.at("packageOrder").get_to(settings.packageOrder);
  data.at("standaloneSongOrder").get_to(settings.standaloneSongOrder);
  data.at("themeOrder").get_to(settings.themeOrder);
}

ViewerSettings ViewerSettings::load(const std::filesystem::path &file) {
  if (!std::filesystem::exists(file)) {
    return {};
  }
  const auto bytes = platform::readFile(file);
  return nlohmann::json::parse(bytes.begin(), bytes.end())
      .get<ViewerSettings>();
}

void ViewerSettings::save(const std::filesystem::path &file) const {
  const auto text = nlohmann::json(*this).dump(2) + '\n';
  platform::writeFile(
      file, {reinterpret_cast<const std::uint8_t *>(text.data()), text.size()});
}
} // namespace dnx
