#include <algorithm>
#include <cmath>
#include <utility>

#include <dnx/game/session.h>

namespace dnx::game {
namespace {
constexpr double leadInDuration = 1;
constexpr double fadeDuration = .7;
} // namespace

bool EndingState::advance(double dt, bool musicFinished,
                          EndingDurations durations) {
  elapsed += dt;
  switch (kind) {
  case EndingKind::Failed:
    return elapsed >= durations.failed;
  case EndingKind::AllPerfect:
    return musicFinished && elapsed >= durations.allPerfect;
  case EndingKind::FullCombo:
    return musicFinished && elapsed >= durations.fullCombo;
  case EndingKind::Cleared:
    return musicFinished;
  case EndingKind::None:
    return false;
  }
  std::unreachable();
}

Session::Session(PreparedChart prepared) : prepared_(std::move(prepared)) {}

void Session::start(StartInfo info) {
  options_ = info;
  lastNoteBars_ = chart().lastNoteTime();
  judgments_.reset(chart(), windows(), info.autoplay, info.bleed, info.health);
  restart();
}

void Session::restart() {
  leadIn_ = 0;
  playing_ = false;
  seek(chart().timeOffset);
  if (options_.initialHealth) {
    judgments_.carryHealth(*options_.initialHealth);
  }
  if (options_.record && !options_.tutorial &&
      options_.autoplay.mode == AutoMode::Off) {
    recording_.emplace();
    // Avoid relocating thousands of input frames during a live performance.
    // This is a capacity estimate only, independent of the recording limit.
    constexpr double framesPerSecond = 120;
    constexpr double maxReserveSeconds = 10 * 60;
    const double seconds = (lastNoteBars_ - chart().timeOffset) *
                           chart().barDurationSeconds() / options_.rate;
    if (std::isfinite(seconds) && seconds > 0) {
      const auto duration = std::min(seconds + 2, maxReserveSeconds);
      recording_->reserve(static_cast<std::size_t>(duration * framesPerSecond));
    }
  }
}

void Session::seek(double bars) {
  nowBars_ = bars;
  ending_ = {};
  fading_ = false;
  resultTaken_ = false;
  recording_.reset();
  replayFrame_ = 0;
  playbackInput_.reset();
  judgments_.seek(bars);
  mixer_.seek(chart(), bars, options_.autoplay);
}

void Session::beginLeadIn() {
  playing_ = false;
  leadIn_ = leadInDuration;
}

bool Session::advanceLeadIn(double dt) {
  if (!preparing()) {
    return false;
  }
  leadIn_ = std::max(0., leadIn_ - dt);
  playing_ = !preparing();
  return playing_;
}

void Session::setPlaying(bool playing) {
  if (!preparing() && !ending_.active()) {
    playing_ = playing;
  }
}

std::optional<double> Session::backgroundTime() const {
  if (ending_.active()) {
    return std::nullopt;
  }
  return std::max(0., audioSeconds(nowBars_, chart()));
}

double Session::visualBars(ScrollTiming timing) const {
  if (!preparing()) {
    return nowBars_;
  }
  const double rate = chart().barPerMin / 60. * options_.rate;
  const double target =
      chartBars(-options_.audioOffsetSeconds * options_.rate, chart());
  const double extra =
      std::max(0., timing.travelBars() - rate * leadInDuration);
  const double fraction = leadIn_ / leadInDuration;
  return target - rate * leadIn_ - extra * fraction * fraction;
}

void Session::beginEnding(EndingKind kind, StepOutput &out, bool musicPlaying) {
  playing_ = false;
  ending_ = {kind};
  if (kind == EndingKind::Failed) {
    recording_.reset();
    if (musicPlaying && !fading_) {
      out.fadeOut = options_.durations.failed;
    }
    out.playFailure = true;
  }
}

std::optional<RunResult> Session::takeResult() {
  if (!ending_.active() || resultTaken_) {
    return std::nullopt;
  }
  resultTaken_ = true;
  RunResult result{
      judgments_.score(), judgments_.health().current, ending_.failed(), {}};
  if (recording_ && result.score.total > 0) {
    result.recording = std::move(*recording_);
  }
  recording_.reset();
  return result;
}

StepOutput Session::step(const FrameInput &input) {
  StepOutput out;
  const auto &audio = input.audio;
  const bool musicPlaying = audio && audio->playing;
  const auto fadeAtEnd = [&] {
    if (!musicPlaying || fading_) {
      return;
    }
    const auto remaining = (audio->duration - audio->position) / options_.rate;
    if (remaining <= fadeDuration) {
      out.fadeOut = std::max(0., remaining);
      fading_ = true;
    }
  };
  const double delta = input.dt * chart().barPerMin / 60. * options_.rate;
  const double audioShift = options_.audioOffsetSeconds * options_.rate;

  if (ending_.active()) {
    if (ending_.failed() && musicPlaying) {
      nowBars_ = chartBars(audio->position - audioShift, chart());
    } else {
      nowBars_ += delta;
    }
    mixer_.advance(chart(), nowBars_, input.dt, options_.autoplay);
    if (!ending_.failed()) {
      fadeAtEnd();
    }
    out.finished = ending_.advance(input.dt, !musicPlaying, options_.durations);
    return out;
  }

  if (judgments_.failed()) {
    beginEnding(EndingKind::Failed, out, musicPlaying);
    return out;
  }

  if (!playing_) {
    return out;
  }

  if (audio) {
    playing_ = musicPlaying;
    nowBars_ = chartBars(
        (playing_ ? audio->position : audio->duration) - audioShift, chart());
    fadeAtEnd();
  } else {
    nowBars_ += delta;
    if (nowBars_ > lastNoteBars_ + 1) {
      playing_ = false;
    }
  }

  processInput(input, out);
  mixer_.advance(chart(), nowBars_, input.dt, options_.autoplay);
  const auto &score = judgments_.score();

  if (options_.tutorial) {
    out.finished = !playing_;
  } else if (judgments_.failed()) {
    beginEnding(EndingKind::Failed, out, musicPlaying);
  } else if (score.total > 0 &&
             score.perfect + score.good + score.miss == score.total) {
    beginEnding(score.miss > 0   ? EndingKind::Cleared
                : score.good > 0 ? EndingKind::FullCombo
                                 : EndingKind::AllPerfect,
                out, musicPlaying);
  } else if (!playing_) {
    beginEnding(EndingKind::Cleared, out, musicPlaying);
  }

  return out;
}
} // namespace dnx::game
