#pragma once

#include <filesystem>
#include <string>

#include <dnx/decoration.h>
#include <dnx/frame_mode.h>
#include <dnx/game_options.h>
#include <dnx/library_selection.h>
#include <dnx/text.h>
#include <dnx/theme.h>

namespace dnx {
inline constexpr int minAudioOffsetMs = -300;
inline constexpr int maxAudioOffsetMs = 300;

struct ViewerSettings {
  FrameMode frameMode = FrameMode::VSync;
  std::string rendererBackend = "auto";
  float volume = 1.f;
  float scrollSpeed = 1.f;
  bool apFcIndicator = true;
  ParticleDetail particleDetail = ParticleDetail::More;
  float gameplayBackgroundTransparency = 169.f / 255;
  float hitSoundVolume = .5f;
  GameOptions gameOptions;
  LibrarySelection librarySelection;
  bool chordHighlight = false;
  bool chainCenterPattern = true;
  bool showMeasureGuides = false;
  bool debugHud = false;
  DecorationSelection decorations;
  Language language = defaultLanguage;
  std::vector<std::string> unlockedDecorations;
  std::vector<std::string> packageOrder;
  std::vector<std::string> standaloneSongOrder;
  std::vector<std::string> themeOrder;
  std::vector<std::string> enabledThemes;
  float bgmVolume = 1.f;
  int audioOffsetMs = 0;
  Texts texts() const { return Texts(language); }
  static ViewerSettings load(const std::filesystem::path &file);
  void save(const std::filesystem::path &file) const;
};

void to_json(nlohmann::json &data, const ViewerSettings &settings);
void from_json(const nlohmann::json &data, ViewerSettings &settings);
} // namespace dnx
