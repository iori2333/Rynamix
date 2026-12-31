#include <algorithm>
#include <stdexcept>
#include <string>

#include <dnx/app.h>
#include <dnx/platform.h>
#include <dnx/print.h>
#include <dnx/resources.h>
#include <dnx/stage_calibration.h>

namespace dnx {
namespace {
ResourceId calibrationAudioResource() {
  return gameAssets / "audio" / "calibration.ogg";
}

ui::CalibrationLabels labelsFor(Texts tr) {
  ui::CalibrationLabels labels;
  labels.title = tr(TextId::AudioCalibration);
  labels.instruction = tr(TextId::CalibrationInstruction);
  labels.tapPrompt = tr(TextId::CalibrationTapPrompt);
  labels.strongBeat = tr(TextId::CalibrationStrongBeat);
  labels.complete = tr(TextId::CalibrationComplete);
  labels.offBeat = tr(TextId::CalibrationOffBeat);
  labels.retry = tr(TextId::Retry);
  labels.resetZero = tr(TextId::CalibrationResetZero);
  labels.cancel = tr(TextId::Cancel);
  labels.apply = tr(TextId::CalibrationApply);
  return labels;
}

bool contains(ui::Rect box, float x, float y) {
  return box.w > 0 && box.h > 0 && x >= box.x && x < box.x + box.w &&
         y >= box.y && y < box.y + box.h;
}
} // namespace

void CalibrationStage::enter(App &app, AppState &state, UiAssets &assets) {
  context_.mount(page_);
  theme_.clear();
  language_.reset();
  calibrator_.reset();
  offsetMs_ = std::clamp(state.settings.audioOffsetMs, minAudioOffsetMs,
                         maxAudioOffsetMs);
  tapFlash_ = 0;
  feedbackKind_ = ui::CalibrationFeedbackKind::None;
  feedbackText_.clear();

  const auto audioFile = calibrationAudioResource();
  if (resources().exists(audioFile)) {
    try {
      state.audio.load(audioFile);
      state.audio.setRate(1);
      state.audio.play(true);
    } catch (const std::exception &error) {
      dnx::println(stderr, "load calibration audio {}: {}", audioFile.uri(),
                   error.what());
    }
  } else {
    state.audio.stop();
  }

  prepare(app, assets);
}

void CalibrationStage::leave(AppState &state) { state.audio.stop(); }

void CalibrationStage::update(double dt) {
  if (tapFlash_ > 0) {
    tapFlash_ = std::max(0.f, tapFlash_ - static_cast<float>(dt) * 2.4f);
  }
}

void CalibrationStage::recordTap(AppState &state,
                                 std::uint64_t eventTimestampNs) {
  if (!state.audio.isLoaded() || !state.audio.isPlaying()) {
    return;
  }
  const auto nowNs = static_cast<std::uint64_t>(platform::ticks().count());
  const double ageSec =
      eventTimestampNs > 0 && nowNs > eventTimestampNs
          ? static_cast<double>(nowNs - eventTimestampNs) * 1e-9
          : 0.0;
  const double tapAudioSec = state.audio.position() - ageSec;
  const double monotonicSec =
      (eventTimestampNs > 0 ? static_cast<double>(eventTimestampNs)
                            : static_cast<double>(nowNs)) *
      1e-9;

  const auto result = calibrator_.recordTap(tapAudioSec, monotonicSec);
  const auto tr = state.settings.texts();
  switch (result.outcome) {
  case game::TapOutcome::Accepted:
    if (const auto rec = calibrator_.recommendedOffsetMs()) {
      offsetMs_ = std::clamp(*rec, minAudioOffsetMs, maxAudioOffsetMs);
    }
    tapFlash_ = 1.f;
    feedbackKind_ = calibrator_.complete()
                        ? ui::CalibrationFeedbackKind::Complete
                        : ui::CalibrationFeedbackKind::Accepted;
    feedbackText_ = tr.format(TextId::CalibrationTapDelta, result.deltaMs);
    break;
  case game::TapOutcome::OffBeat:
    tapFlash_ = 1.f;
    feedbackKind_ = ui::CalibrationFeedbackKind::OffBeat;
    feedbackText_.clear();
    break;
  case game::TapOutcome::Completed:
    tapFlash_ = 0.5f;
    feedbackKind_ = ui::CalibrationFeedbackKind::Complete;
    break;
  case game::TapOutcome::TooSoon:
    break;
  }
}

bool CalibrationStage::handlePointer(App &, AppState &state,
                                     const PointerFrame::Event &event) {
  if (event.phase != PointerFrame::Phase::Down) {
    return false;
  }
  context_.layout(state.render.canvas());
  if (!contains(page_.padBounds(), event.x, event.y)) {
    return false;
  }
  recordTap(state, event.timestamp);
  return true;
}

void CalibrationStage::apply(App &app, AppState &state) {
  for (const auto &action : page_.takeActions()) {
    if (const auto *adj = std::get_if<ui::AdjustOffset>(&action)) {
      offsetMs_ = std::clamp(offsetMs_ + adj->deltaMs, minAudioOffsetMs,
                             maxAudioOffsetMs);
    } else {
      switch (std::get<ui::CalibrationCommand>(action)) {
      case ui::CalibrationCommand::Close:
        app.closeCalibration();
        return;
      case ui::CalibrationCommand::Retry:
        calibrator_.reset();
        offsetMs_ = std::clamp(state.settings.audioOffsetMs, minAudioOffsetMs,
                               maxAudioOffsetMs);
        tapFlash_ = 0;
        feedbackKind_ = ui::CalibrationFeedbackKind::None;
        feedbackText_.clear();
        break;
      case ui::CalibrationCommand::ResetZero:
        offsetMs_ = 0;
        break;
      case ui::CalibrationCommand::Apply:
        state.settings.audioOffsetMs = offsetMs_;
        app.saveSettings();
        app.closeCalibration();
        return;
      }
    }
  }
}

void CalibrationStage::prepare(App &app, UiAssets &assets) {
  const auto &state = app.state();
  const auto &s = state.settings;
  const auto &currentThemeId = state.theme().id;
  if (theme_ != currentThemeId ||
      !context_.style().font(ui::TextSize::Body).valid()) {
    context_.setStyle(assets.menuStyle());
    theme_ = currentThemeId;
  }
  if (language_ != s.language) {
    page_.setLabels(labelsFor(s.texts()));
    language_ = s.language;
  }

  ui::CalibrationView view;
  view.offsetMs = offsetMs_;
  view.sampleCount = calibrator_.sampleCount();
  view.targetSamples = calibrator_.spec().targetSamples;
  view.feedbackKind = feedbackKind_;
  view.feedbackText = feedbackText_;
  view.tapFlash = tapFlash_;
  view.playing = state.audio.isLoaded() && state.audio.isPlaying();
  if (view.playing) {
    const auto beat = calibrator_.beatAt(state.audio.position());
    view.beatIndex = beat.beatIndex;
    view.beatProgress = static_cast<float>(beat.beatProgress);
    view.barProgress = static_cast<float>(beat.barProgress);
  }
  page_.update(view);
}

void CalibrationStage::cancel(App &app, AppState &state) {
  context_.cancel();
  context_.closePopup();
  context_.hover({-1, -1});
  apply(app, state);
}

} // namespace dnx
