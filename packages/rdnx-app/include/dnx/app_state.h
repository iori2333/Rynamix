#pragma once

#include "dnx/audio.h"
#include "dnx/calibration.h"
#include "dnx/chart.h"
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
  bool libraryLoaded = false;

  // Scene anchors, extracted from the shipped level via dump_layout.py.
  Layout layout;
  Calibration calibration;

  Chart chart;
  JudgeWindows windows;
  bool chartLoaded = false;
  bool tutorial = false;

  // Playback clock in BARS (matches CNote.m_time units).
  double nowBars = 0;
  bool playing = false;
  double playbackRate = 1.0;

  ViewerSettings settings;
  bool developmentResult = false;
  ReplayChart replayChart;
  std::optional<Replay> replay;
  std::string replayError;

  int currentSong = -1;
  int currentChart = -1;

  double gameRate() const { return replay ? replay->rate : playbackRate; }
  AutoPlayOptions effectiveAutoplayOptions() const {
    if (tutorial) {
      return {AutoMode::FullAuto};
    }
    return replay ? AutoPlayOptions{AutoMode::Off}
                  : settings.gameOptions.autoplay;
  }
};

} // namespace dnx
