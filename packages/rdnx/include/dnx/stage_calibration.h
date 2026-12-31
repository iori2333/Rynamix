#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include <dnx/game/calibration.h>
#include <dnx/input.h>
#include <dnx/text.h>
#include <dnx/ui/screens/calibration.h>

namespace dnx {
class App;
class UiAssets;
struct AppState;

class CalibrationStage {
public:
  explicit CalibrationStage(ui::Context &context) : context_(context) {}
  void enter(App &, AppState &, UiAssets &);
  void leave(AppState &);
  void cancel(App &, AppState &);
  void update(double dt);
  void apply(App &, AppState &);
  void prepare(App &, UiAssets &);
  bool handlePointer(App &, AppState &, const PointerFrame::Event &);

  int candidateOffsetMs() const { return offsetMs_; }
  int sampleCount() const { return calibrator_.sampleCount(); }
  ui::Rect padBounds() const { return page_.padBounds(); }

private:
  void recordTap(AppState &, std::uint64_t eventTimestampNs);

  ui::CalibrationPage page_;
  ui::Context &context_;
  game::OffsetCalibrator calibrator_;
  std::optional<Language> language_;
  std::string theme_;
  int offsetMs_ = 0;
  float tapFlash_ = 0;
  ui::CalibrationFeedbackKind feedbackKind_ = ui::CalibrationFeedbackKind::None;
  std::string feedbackText_;
};
} // namespace dnx
