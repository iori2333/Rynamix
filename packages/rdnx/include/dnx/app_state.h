#pragma once

#include <optional>

#include <dnx/audio.h>
#include <dnx/chart.h>
#include <dnx/game/session.h>
#include <dnx/render.h>
#include <dnx/replay.h>
#include <dnx/settings.h>
#include <dnx/theme.h>

namespace dnx {

struct AppState {
  Renderer render;
  Audio audio;
  Library library;
  ThemeCatalog themes;
  Theme activeTheme;
  void refreshTheme() { activeTheme = themes.compose(settings.enabledThemes); }
  const Theme &theme() const {
    return activeTheme.defaults ? activeTheme : themes.selected(defaultThemeId);
  }
  bool libraryLoaded = false;

  game::Session session;
  bool chartLoaded = false;
  std::optional<TutorialHints> tutorial;

  double playbackRate = 1.0;

  ViewerSettings settings;
  std::optional<GameOptions> rankOptions;
  std::optional<int> rankHealth;
  ReplayChart replayChart;
  std::optional<ReplayData> replay;
  std::optional<TextId> replayError;

  int currentSong = -1;
  int currentChart = -1;

  const GameOptions &gameOptions() const {
    return rankOptions ? *rankOptions : settings.gameOptions;
  }

  double gameRate() const { return rankOptions ? 1.0 : playbackRate; }

  AutoPlayOptions effectiveAutoplayOptions() const {
    if (tutorial) {
      return {AutoMode::FullAuto};
    }
    return replay ? AutoPlayOptions{AutoMode::Off} : gameOptions().autoplay;
  }
};

} // namespace dnx
