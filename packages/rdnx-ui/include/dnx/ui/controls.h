#pragma once
#include "dnx/ui/component.h"
#include <optional>
#include <string>
#include <string_view>

namespace dnx::ui {
enum class Align { Start, Center, End, Stretch };

class Label final : public Component {
public:
  explicit Label(TextSize role = TextSize::Body, Align align = Align::Start)
      : role_(role), align_(align) {}
  void setText(std::string_view text);
  void setMuted(bool muted) {
    if (muted_ != muted) {
      muted_ = muted;
      invalidatePaint();
    }
  }
  std::string_view text() const { return text_; }
  std::size_t lineCount() const { return lines_.size(); }

private:
  SizeHint onMeasure(const Layout &, Extent) override;
  bool hasContent() const override { return !lines_.empty(); }
  void onDraw(render::Canvas &, const Style &) const override;
  struct Line {
    std::size_t start, length;
    float width, height;
  };
  bool muted_ = false;
  TextSize role_;
  Align align_;
  std::string text_;
  std::vector<Line> lines_;
};

class MarqueeLabel final : public Component {
public:
  explicit MarqueeLabel(TextSize role = TextSize::Body,
                        Align align = Align::Start)
      : role_(role), align_(align) {}
  void setText(std::string_view);
  void setActive(bool);
  void reset();
  float offset() const { return offset_; }
  std::string_view preview() const { return overflow_ ? preview_ : text_; }

private:
  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  bool hasContent() const override { return !text_.empty(); }
  void onDraw(render::Canvas &, const Style &) const override;
  void interactionChanged() override;
  void tick(float) override;
  TextSize role_;
  Align align_;
  std::string text_, preview_;
  bool active_ = false, overflow_ = false;
  float width_ = 0, height_ = 0, limit_ = -1, offset_ = 0, elapsed_ = 0;
};

class ButtonBase : public Component {
public:
  void setSelected(bool selected);
  void setIcon(render::TextureView image, bool iconOnly = false);
  std::function<void()> onClick;

protected:
  ButtonBase() = default;
  // Each button attaches one content component for the padded area.
  void setContent(Component &content) { attach(content); }

private:
  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  void onDraw(render::Canvas &, const Style &) const override;
  bool interactive() const override { return true; }
  void activate() override {
    if (onClick)
      onClick();
  }
  render::TextureView icon_;
  bool iconOnly_ = false, selected_ = false;
  float contentHeight_ = 0;
};

class Button : public ButtonBase {
public:
  explicit Button(Align align = Align::Center) : label_(TextSize::Body, align) {
    setContent(label_);
  }
  void setText(std::string_view text) { label_.setText(text); }

private:
  void interactionChanged() override { label_.setActive(hovered()); }
  MarqueeLabel label_;
};

enum class EditPhase { Preview, Commit, Cancel };
struct Edit {
  float value;
  EditPhase phase;
};
class Slider final : public Component {
public:
  explicit Slider(float low = 0, float high = 1, float step = .01f);
  void setValue(float value);
  float value() const { return value_; }
  std::function<void(Edit)> onEdit;

private:
  SizeHint onMeasure(const Layout &, Extent) override;
  void onDraw(render::Canvas &, const Style &) const override;
  bool interactive() const override { return true; }
  bool draggable(Axis axis) const override { return axis == Axis::Horizontal; }
  void drag(Drag, Point) override;
  void update(float);
  float low_, high_, step_, value_, original_ = 0;
  bool editing_ = false;
  mutable std::optional<render::TextMetrics> metrics_;
  std::string text_;
};
} // namespace dnx::ui
