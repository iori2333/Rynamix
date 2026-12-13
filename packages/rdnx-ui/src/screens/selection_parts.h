#pragma once
#include "dnx/ui/screens/selection.h"
#include "dnx/ui/typography.h"

namespace dnx::ui::selection {

enum class EntryKind { Library, Stage, Menu };

class Entry final : public VirtualList::Item {
public:
  using Bind = std::function<void(Entry &, std::size_t)>;
  Entry(EntryKind kind, Bind bind);
  void bindRow(std::size_t index) override;
  void show(const SelectionItem &item, bool selected,
            bool reserveCover = false);
  void setCover(render::TextureView cover);
  std::function<void(std::size_t)> onSelect;

private:
  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  void onDraw(render::Canvas &, const Style &) const override;
  bool interactive() const override { return true; }
  void activate() override;
  void interactionChanged() override;

  Bind bind_;
  std::size_t index_ = 0;
  EntryKind kind_;
  bool selected_ = false;
  MarqueeLabel title_, subtitle_{TextSize::Caption};
  std::string suffix_;
  bool reserveCover_ = false;
  render::TextureView cover_;
  render::FontView suffixFont_;
  std::optional<render::Color> color_;
  float suffixWidth_ = 0;
  float titleHeight_ = 0, subtitleHeight_ = 0, suffixHeight_ = 0;
};

class DifficultyCard final : public Component {
public:
  void set(SelectionItem item, bool selected);
  std::function<void()> onClick;

private:
  bool interactive() const override { return true; }
  void activate() override { onClick(); }
  SizeHint onMeasure(const Layout &, Extent) override;
  void onDraw(render::Canvas &, const Style &) const override;
  SelectionItem item_;
  bool selected_ = false;
  render::Font nameFont_, levelFont_;
  float nameY_ = 0, levelY_ = 0;
};

enum class TileKind { Option, Score };

class Tile final : public Component {
public:
  explicit Tile(TileKind kind = TileKind::Option) : kind_(kind) {}
  void set(SelectionItem item, bool selected = false);
  std::function<void()> onClick;

private:
  bool interactive() const override { return true; }
  void activate() override { onClick(); }
  SizeHint onMeasure(const Layout &, Extent) override;
  void onDraw(render::Canvas &, const Style &) const override;
  TileKind kind_;
  SelectionItem item_;
  bool selected_ = false;
  TextSize firstSize_ = TextSize::Body, secondSize_ = TextSize::Body;
  render::Font firstFont_, secondFont_;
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
  void setIcons(const SelectionIcons &);

private:
  SelectionMode mode_;
  Button first_, decorations_, settings_;
};

class PlayActions final : public Component {
public:
  PlayActions();
  Tile score{TileKind::Score};
  ActionButton play{ActionButton::Kind::Primary, {360, 90}};
  Button replay;
  Rect badge() const;

private:
  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  bool hasContent() const override { return false; }
};
} // namespace dnx::ui::selection
