#pragma once

#include <array>
#include <optional>
#include <string>

#include <dnx/render/image.h>
#include <dnx/ui/component.h>
#include <dnx/ui/fade.h>
#include <dnx/ui/layout.h>
#include <dnx/ui/mode_summary.h>
#include <dnx/ui/typography.h>

namespace dnx::ui {
enum class HudAction { None, Pause, Resume, Retry, Exit };
enum class HudMode { ReadOnly, Playing, Paused };

struct ProgressStrip {
  render::Texture body, head;
  static ProgressStrip compose(render::Device &,
                               const std::array<render::Image, 4> &);
};

struct HudStyle {
  static constexpr float digitSize = 94, captionSize = 20;
  render::FontView digits;
  render::TextureView body, head;
  render::Color score, combo, subtitle, icon, topGradient, healthGradient,
      pauseOverlay;
};

// Fixed for a run. The anchors are supplied by the playfield's owner.
struct HudInfo {
  std::string title, author;
  HudLabel difficulty, status;
  std::array<HudLabel, 2> upperModes;
  std::array<HudLabel, 3> lowerModes;
  float rightLine, bottomLine;
};

struct HudView {
  int score = 0, combo = 0;
  float progress = 0;
  std::optional<float> health;
  std::optional<std::string_view> hint;
  std::optional<std::string_view> debugHud;
  HudMode mode = HudMode::ReadOnly;
};

class PauseOverlay final : public Component {
public:
  PauseOverlay();
  void drawShade(render::Canvas &) const;
  void setStyle(const HudStyle &style);
  void update(HudMode mode, float seconds);
  void reset();
  HudAction takeAction() { return std::exchange(action_, HudAction::None); }

private:
  void emit(HudAction action);
  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  bool hasContent() const override { return false; }
  HudAction action_ = HudAction::None;
  HudAction toggleAction_ = HudAction::Pause;
  IconButton toggle_{IconId::Pause, 69}, back_{IconId::Back, 60},
      retry_{IconId::Retry, 60};
  render::Color tint_;
  render::Color shade_;
  Fade fade_;
  bool resuming_ = false;
};

class GameplayHud final : public Component {
public:
  GameplayHud();
  void setStyle(HudStyle style);
  void setInfo(HudInfo info);
  void update(const HudView &view, float seconds);
  void reset();
  HudAction takeAction() { return pause_.takeAction(); }

private:
  struct Counter {
    int value = 0;
    std::string text = "0";
    void set(int next);
  };

  class FooterColumn {
  public:
    explicit FooterColumn(Align align);
    void setRows(ModeSummary top, ModeSummary bottom);
    void measure(const Layout &, Extent available);
    void arrange(const Layout &, Rect footer);
    void draw(render::Canvas &, const Style &) const;
    float width() const { return size_.width; }

  private:
    Align align_;
    ModeLabels top_, bottom_;
    Column column_;
    Extent size_;
  };

  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  void onDraw(render::Canvas &, const Style &) const override;
  void number(render::Canvas &, const Counter &, float right,
              render::Color) const;
  HudStyle style_;
  HudInfo info_;
  render::Font fittedTitle_, fittedDigits_, authorFont_;
  float progress_ = 0;
  PauseOverlay pause_;
  Counter score_, combo_;
  std::optional<float> health_;
  std::optional<std::string> hint_, debugHud_;
  std::array<Rect, 10> digits_{};
  mutable bool prepareDigits_ = true;
  FooterColumn leftColumn_{Align::Start}, rightColumn_{Align::End};
  TextLine title_, author_, hintLine_;
  float captionBaseline_ = 0, centerWidth_ = 0;
};
} // namespace dnx::ui
