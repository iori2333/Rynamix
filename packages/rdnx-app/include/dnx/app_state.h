#pragma once

#include "dnx/audio.h"
#include "dnx/chart.h"
#include "dnx/gameplay_theme.h"
#include "dnx/layout.h"
#include "dnx/render.h"
#include "dnx/replay.h"
#include "dnx/settings.h"
#include <optional>

namespace dnx {

struct AppState {
  Renderer render;
  Audio audio;
  Library library;
  ThemeCatalog themes;
  const GameplayTheme &theme() const {
    return themes.selected(settings.gameplayTheme);
  }
  bool libraryLoaded = false;

  // Scene anchors, extracted from the shipped level via dump_layout.py.
  Layout layout;

  Chart chart;
  JudgeWindows windows;
  bool chartLoaded = false;
  std::optional<TutorialHints> tutorial;

  // Playback clock in BARS (matches CNote.m_time units).
  double nowBars = 0;
  bool playing = false;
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
  double gameRate() const {
    return rankOptions ? 1.0 : playbackRate;
  }
  AutoPlayOptions effectiveAutoplayOptions() const {
    if (tutorial) {
      return {AutoMode::FullAuto};
    }
    return replay ? AutoPlayOptions{AutoMode::Off}
                  : gameOptions().autoplay;
  }
};

} // namespace dnx
