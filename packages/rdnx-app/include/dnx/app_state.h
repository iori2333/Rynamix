#pragma once

#include "dnx/audio.h"
#include "dnx/calibration.h"
#include "dnx/chart.h"
#include "dnx/layout.h"
#include "dnx/render.h"
#include "dnx/settings.h"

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

  int currentSong = -1;
  int currentChart = -1;

  AutoPlayOptions effectiveAutoplayOptions() const {
    AutoPlayOptions forced;
    forced.mode = AutoMode::FullAuto;
    return tutorial ? forced : settings.gameOptions.autoplay;
  }
};

} // namespace dnx
