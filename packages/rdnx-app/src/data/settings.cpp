#include "dnx/settings.h"
#include "dnx/json.h"
#include "dnx/platform.h"
#include <stdexcept>
#include <utility>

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
ViewerSettings ViewerSettings::load(const std::filesystem::path &file) {
  if (!std::filesystem::exists(file)) {
    return {};
  }
  const auto data = readJson(file);
  return {parseFrameMode(data.at("frameMode").get<std::string>()),
          data.value("rendererBackend", "auto"),
          data.at("volume"),
          data.at("scrollSpeed"),
          data.value("apFcIndicator", true),
          data.value("particleDetail", ParticleDetail::More),
          data.value("gameplayBackgroundTransparency", 169.f / 255),
          data.value("hitSoundVolume", .5f),
          data.value("gameOptions", GameOptions{}),
          data.value("librarySelection", LibrarySelection{}),
          data.value("chordHighlight", false),
          data.value("chainCenterPattern", true),
          data.value("showMeasureGuides", false),
          data.value("decorations", DecorationSelection{}),
          parseLanguage(data.value("language", std::string{})),
          data.value("unlockedDecorations", std::vector<std::string>{}),
          data.value("bgmVolume", 1.f),
          data.value("gameplayTheme", defaultThemeId)};
}
void ViewerSettings::save(const std::filesystem::path &file) const {
  const auto text = nlohmann::json{{"frameMode", frameModeName(frameMode)},
                                   {"gameplayTheme", gameplayTheme},
                                   {"rendererBackend", rendererBackend},
                                   {"volume", volume},
                                   {"bgmVolume", bgmVolume},
                                   {"scrollSpeed", scrollSpeed},
                                   {"apFcIndicator", apFcIndicator},
                                   {"particleDetail", particleDetail},
                                   {"gameplayBackgroundTransparency",
                                    gameplayBackgroundTransparency},
                                   {"hitSoundVolume", hitSoundVolume},
                                   {"gameOptions", gameOptions},
                                   {"librarySelection", librarySelection},
                                   {"chordHighlight", chordHighlight},
                                   {"chainCenterPattern", chainCenterPattern},
                                   {"showMeasureGuides", showMeasureGuides},
                                   {"decorations", decorations},
                                   {"language", languageTag(language)},
                                   {"unlockedDecorations", unlockedDecorations}}
                        .dump(2) +
                    '\n';
  platform::writeFile(
      file, {reinterpret_cast<const std::uint8_t *>(text.data()), text.size()});
}
} // namespace dnx
