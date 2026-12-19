#pragma once

#include <memory>
#include <optional>

#include <dnx/ui/controls.h>

namespace dnx::ui {
struct Split {
  float fraction, gap;
  float offset = 0;
  std::pair<Rect, Rect> columns(Rect area) const;
};

enum class Justify { Start, Between, Equal };

enum class Scroll { Disabled, Enabled };
class Linear;
class ScrollBar;

class ScrollController {
public:
  explicit ScrollController(Linear &owner) : owner_(owner) {}
  ~ScrollController();
  ScrollController(const ScrollController &) = delete;
  ScrollController &operator=(const ScrollController &) = delete;
  float offset() const { return offset_; }
  float maximum() const { return maximum_; }
  float extent() const { return extent_; }
  bool scrollTo(float next);
  void setRange(float extent, float content);

private:
  friend class ScrollBar;
  friend class Linear;
  Linear &owner_;
  ScrollBar *bar_ = nullptr;
  float offset_ = 0, maximum_ = 0, extent_ = 0;
};

// Natural sizes first. Weights share extra space on the main axis.
class Linear : public Component {
public:
  void add(Component &child, float weight = 0) { attach(child, weight); }
  void setGap(float gap);
  ScrollController &scrollController() { return scroll_.value(); }
  bool scrollBy(float delta) override;
  bool empty() const { return children().empty(); }

protected:
  Linear(Axis axis, Justify justify, Align align, Scroll scroll);
  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  bool hasContent() const override { return false; }
  void arrangeOverflow(const Layout &, Rect area, float offset);

private:
  struct Item {
    float preferred, minimum, cross, length, start;
    std::uint64_t id;
  };

  float distribute(float space, float gap);
  friend class ScrollController;
  friend class ScrollBar;
  bool scrolls(Axis axis) const override;
  void reveal(const Component &child) override;
  std::optional<ScrollController> scroll_;
  float content_ = 0;
  Axis axis_;
  Justify justify_;
  Align align_;
  std::optional<float> gap_;
  Extent rowConstraint_{};
  std::vector<Item> items_;
};

class Row final : public Linear {
public:
  explicit Row(Justify justify = Justify::Start, Align align = Align::Stretch,
               Scroll scroll = Scroll::Disabled)
      : Linear(Axis::Horizontal, justify, align, scroll) {}

  explicit Row(Scroll scroll) : Row(Justify::Start, Align::Stretch, scroll) {}
};

class Column : public Linear {
public:
  explicit Column(Justify justify = Justify::Start,
                  Align align = Align::Stretch,
                  Scroll scroll = Scroll::Disabled)
      : Linear(Axis::Vertical, justify, align, scroll) {}

  explicit Column(Scroll scroll)
      : Column(Justify::Start, Align::Stretch, scroll) {}
};

class ScrollBar final : public Component {
public:
  enum class Placement { Standalone, Overlay };
  explicit ScrollBar(ScrollController &,
                     Placement placement = Placement::Standalone);
  ~ScrollBar() override;

private:
  friend class ScrollController;
  SizeHint onMeasure(const Layout &, Extent) override;
  void onDraw(render::Canvas &, const Style &) const override;
  bool acceptsPoint(Point) const override;
  bool interactive() const override;
  bool draggable(Axis axis) const override;
  bool scrollBy(float delta) override;
  void drag(Drag, Point) override;
  Rect thumb() const;
  ScrollController *controller_;
  bool vertical_;
  Placement placement_;
  float grab_ = 0, minThumb_ = 0;
};

// A full-width vertical viewport with an overlaid thumb. A scrolling Column
// can also be used without a bar or paired with a bar elsewhere.
class ScrollView final : public Component {
public:
  ScrollView();
  explicit ScrollView(Column &content);
  Column &content() { return content_; }

private:
  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  bool hasContent() const override { return false; }
  std::unique_ptr<Column> owned_;
  Column &content_;
  ScrollBar bar_;
  float barWidth_ = 0;
};

class Page : public Component {
public:
  Page();
  static Rect inset(Rect area, const Style &style);
  void setTitle(std::string_view title) { title_.setText(title); }
  void setBody(Component &body);
  void setNavigation(Component &navigation);
  void setFooter(Component &footer);
  // An overlay such as a modal dialog is measured and arranged over the page.
  void setOverlay(Component &overlay);
  Rect divider() const { return divider_; }

protected:
  void onDraw(render::Canvas &, const Style &) const override;

private:
  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  Component *overlay_ = nullptr;
  Label title_{TextSize::Title};
  Column body_, footer_;
  Row navigation_;
  float navigationWidth_ = 0, navigationHeight_ = 0;
  float titleTextHeight_ = 0;
  float titleHeight_ = 0, footerHeight_ = 0;
  Rect divider_{};
};
} // namespace dnx::ui
