#pragma once

#include <string>
#include <variant>

#include <dnx/ui/layout.h>

namespace dnx::ui {

struct CalibrationLabels {
  std::string title;
  std::string instruction;
  std::string tapPrompt;
  std::string strongBeat;
  std::string complete;
  std::string offBeat;
  std::string retry;
  std::string resetZero;
  std::string cancel;
  std::string apply;
};

enum class CalibrationFeedbackKind { None, Accepted, OffBeat, Complete };

struct CalibrationView {
  int offsetMs = 0;
  int beatIndex = 0;      // 0..3 (0 = strong beat)
  float beatProgress = 0; // [0, 1)
  float barProgress = 0;  // [0, 1)
  int sampleCount = 0;
  int targetSamples = 8;
  CalibrationFeedbackKind feedbackKind = CalibrationFeedbackKind::None;
  std::string feedbackText;
  float tapFlash = 0; // [0, 1]
  bool playing = false;
};

struct AdjustOffset {
  int deltaMs = 0;
};

enum class CalibrationCommand { Close, Retry, ResetZero, Apply };
using CalibrationAction = std::variant<AdjustOffset, CalibrationCommand>;

class CalibrationPage final : public Page {
public:
  CalibrationPage();
  void setLabels(const CalibrationLabels &);
  void update(const CalibrationView &);
  Rect padBounds() const { return pad_.bounds(); }
  auto takeActions() { return actions_.take(); }

private:
  class BeatPad final : public Component {
  public:
    void setLabels(std::string tapPrompt, std::string strongBeat,
                   std::string complete, std::string offBeat);
    void update(const CalibrationView &view);

  private:
    SizeHint onMeasure(const Layout &, Extent) override;
    void onDraw(render::Canvas &, const Style &) const override;
    bool drawsOverlay() const override { return true; }
    void drawOverlay(render::Canvas &, const Style &, float) const override;
    void renderPad(render::Canvas &, const Style &, float) const;

    CalibrationView view_{};
    std::string tapPrompt_, strongBeat_, complete_, offBeat_;
  };

  ActionQueue<CalibrationAction> actions_;
  Column body_;
  Label instruction_{TextSize::Body, Align::Center};
  BeatPad pad_;
  Row adjustRow_{Justify::Equal, Align::Stretch};
  Button minus10_, minus1_, zero_, plus1_, plus10_;
  Row footer_{Justify::Between};
  Row footerActions_;
  IconButton close_{IconId::Close};
  Button retry_, cancel_, apply_;
};

} // namespace dnx::ui
