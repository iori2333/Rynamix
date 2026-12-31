#pragma once

#include <optional>
#include <string>
#include <string_view>

#include <dnx/ui/component.h>
#include <dnx/ui/icon.h>

namespace dnx::ui {

// Line height controls placement. Glyphs can extend above or below that
// line, so only the parent (button, list row, viewport) clips vertically.
class TextComponent : public Component {
private:
  bool clipToOwnHeight() const final { return false; }
};

class Label final : public TextComponent {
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

enum class Typeface { Body, Title };

class FittedLabel final : public TextComponent {
public:
  explicit FittedLabel(TextSize role, Typeface face = Typeface::Body,
                       float overflowScale = 1)
      : role_(role), face_(face), overflowScale_(overflowScale) {}

  void setText(std::string_view text);
  float inkHeight() const { return height_; }

private:
  SizeHint onMeasure(const Layout &, Extent) override;
  void onDraw(render::Canvas &, const Style &) const override;
  bool hasContent() const override { return !text_.empty(); }
  TextSize role_;
  Typeface face_;
  float overflowScale_;
  std::string text_;
  render::Font fitted_;
  render::FontView font_;
  float height_ = 0, originY_ = 0;
};

class MarqueeLabel final : public TextComponent {
public:
  explicit MarqueeLabel(TextSize role = TextSize::Body,
                        Align align = Align::Start)
      : role_(role), align_(align) {}

  void setText(std::string_view);
  void setActive(bool);
  std::string_view text() const { return text_; }

  void setColor(render::Color color) {
    if (color_ == color) {
      return;
    }
    color_ = color;
    invalidatePaint();
  }

  void clearColor() {
    if (!color_) {
      return;
    }
    color_.reset();
    invalidatePaint();
  }

  void reset();
  float offset() const { return offset_; }
  std::string_view preview() const { return overflow_ ? preview_ : text_; }

private:
  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  bool hasContent() const override { return !text_.empty(); }
  bool drawsOverlay() const override { return offset_ > 0; }
  void drawOverlay(render::Canvas &, const Style &, float) const override;
  void setOverlayPainted(bool painted) const override {
    overlayPainted_ = painted;
  }
  void onDraw(render::Canvas &, const Style &) const override;
  void interactionChanged() override;
  void tick(float) override;
  TextSize role_;
  Align align_;
  std::string text_, preview_;
  std::optional<render::Color> color_;
  bool active_ = false, overflow_ = false;
  mutable bool overlayPainted_ = false;
  float width_ = 0, height_ = 0, limit_ = -1, offset_ = 0, elapsed_ = 0;
};

class ButtonBase : public Component {
public:
  void setSelected(bool selected);
  void setIcon(IconId icon);
  std::function<void()> onClick;

protected:
  ButtonBase() = default;
  // Each button attaches one content component for the padded area.
  void setContent(Component &content) { attach(content); }
  void onDraw(render::Canvas &, const Style &) const override;

private:
  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  bool interactive() const override { return true; }

  void activate() override {
    if (onClick) {
      onClick();
    }
  }

  IconId icon_ = IconId::None;
  bool selected_ = false;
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

class IconButton final : public Component {
public:
  explicit IconButton(IconId id, float size = 0) : size_(size), icon_(id) {}
  void setIcon(IconId icon);
  // Overlay controls supply their own tint, including transition opacity.
  void setTint(render::Color tint);
  std::function<void()> onClick;

private:
  SizeHint onMeasure(const Layout &, Extent) override;
  void onDraw(render::Canvas &, const Style &) const override;
  bool interactive() const override { return true; }

  void activate() override {
    if (onClick) {
      onClick();
    }
  }

  float size_;
  IconId icon_ = IconId::None;
  std::optional<render::Color> tint_;
};

class ActionButton final : public Component {
public:
  enum class Kind { Primary, Secondary };

  ActionButton(Kind kind, Extent size) : kind_(kind), size_(size) {}
  void setText(std::string_view text);
  void setIcon(IconId icon);
  std::function<void()> onClick;

private:
  bool interactive() const override { return true; }

  void activate() override {
    if (onClick) {
      onClick();
    }
  }

  SizeHint onMeasure(const Layout &, Extent) override;
  void onDraw(render::Canvas &, const Style &) const override;

  static constexpr TextSize labelSize = TextSize::Heading;
  Kind kind_;
  Extent size_;
  std::string text_;
  IconId icon_ = IconId::None;
  render::Font fitted_;
  float width_ = 0, originY_ = 0;
};

class TextField final : public Component {
public:
  void setHint(std::string_view hint);
  void setText(std::string_view text);
  std::string_view text() const { return value_; }
  bool focused() const { return focused_; }
  void blur();
  void insert(std::string_view text);
  void compose(std::string_view text);
  void eraseBackward();
  void clear();
  std::function<void()> onChange;

private:
  SizeHint onMeasure(const Layout &, Extent) override;
  void onDraw(render::Canvas &, const Style &) const override;
  bool interactive() const override { return true; }
  void activate() override;
  std::string hint_, value_, composition_;
  bool focused_ = false;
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
  void setFormat(std::function<std::string(float)> format);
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
  std::function<std::string(float)> format_;
  std::string text_;
};

class Toggle final : public Component {
public:
  Toggle();
  void setText(std::string_view text);
  void setChecked(bool checked);
  bool checked() const { return checked_; }
  std::function<void(bool)> onChange;

private:
  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  void onDraw(render::Canvas &, const Style &) const override;
  void interactionChanged() override { label_.setActive(hovered()); }
  void tick(float seconds) override;
  bool interactive() const override { return true; }
  void activate() override;
  MarqueeLabel label_{TextSize::Body, Align::Start};
  bool checked_ = false, initialized_ = false;
  float position_ = 0;
};
} // namespace dnx::ui
