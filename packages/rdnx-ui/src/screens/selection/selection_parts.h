#pragma once

#include <dnx/ui/screens/selection.h>
#include <dnx/ui/typography.h>

namespace dnx::ui::selection {

class DifficultyCard final : public Component {
public:
  void set(ListItemData item, bool selected);
  std::function<void()> onClick;

private:
  bool interactive() const override { return true; }
  void activate() override { onClick(); }
  SizeHint onMeasure(const Layout &, Extent) override;
  void onDraw(render::Canvas &, const Style &) const override;
  ListItemData item_;
  bool selected_ = false;
  render::Font nameFont_, levelFont_;
  float nameY_ = 0, levelY_ = 0;
};

enum class TileKind { Option, Score };

class Tile final : public Component {
public:
  explicit Tile(TileKind kind = TileKind::Option) : kind_(kind) {}
  void set(ListItemData item, bool selected = false);
  std::function<void()> onClick;

private:
  bool interactive() const override { return true; }
  void activate() override { onClick(); }
  SizeHint onMeasure(const Layout &, Extent) override;
  void onDraw(render::Canvas &, const Style &) const override;
  TileKind kind_;
  ListItemData item_;
  bool selected_ = false;
  TextSize firstSize_ = TextSize::Body, secondSize_ = TextSize::Body;
  render::Font firstFont_, secondFont_;
  render::FontView firstFace_;
  TextLine first_, second_;
};

class Information final : public Component {
public:
  Information();
  void update(const SelectionDetail &);
  void prepare(render::Device &, float seconds);
  void clear();
  render::TextureView texture() const { return cache_.view(); }

private:
  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  void onDraw(render::Canvas &, const Style &) const override;

  Column heading_;
  Context headingContext_;
  MarqueeLabel title_{TextSize::Display};
  MarqueeLabel author_{TextSize::Body};
  MarqueeLabel metadata_{TextSize::Caption};
  float headingHeight_ = 0;
  render::Texture cache_;
};

class Navigation final : public Linear {
public:
  Navigation(SelectionMode, ActionQueue<SelectionEvent> &);

private:
  IconButton first_, decorations_{IconId::Background},
      settings_{IconId::Settings};
};

class PlayActions final : public Component {
public:
  PlayActions();
  Tile score{TileKind::Score};
  ActionButton play{ActionButton::Kind::Primary, {360, 90}};
  IconButton replay{IconId::Replay};
  Rect badge() const;

private:
  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  bool hasContent() const override { return false; }
};
} // namespace dnx::ui::selection
