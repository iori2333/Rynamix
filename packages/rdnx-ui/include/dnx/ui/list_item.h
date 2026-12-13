#pragma once
#include "dnx/ui/collection.h"

namespace dnx::ui {
struct ListItemData {
  std::string title, subtitle{}, suffix{};
  bool enabled = true;
  std::optional<render::Color> color{};
  render::TextureView cover{};
  IconId icon = IconId::None;
};

struct ListItemStyle {
  TextSize title = TextSize::Body;
  TextSize suffix = TextSize::Caption;
  Typeface suffixFace = Typeface::Body;
  bool framed = false;
  bool reserveSubtitle = false;
  bool reserveCover = false;
  float padding = 21;
  float trailingInset = 0;
};

class ListItem final : public VirtualList::Item {
public:
  using Bind = std::function<void(ListItem &, std::size_t)>;
  ListItem(ListItemStyle style, Bind bind);
  void bindRow(std::size_t index) override;
  void show(const ListItemData &item, bool selected);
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
  ListItemStyle style_;
  bool selected_ = false;
  MarqueeLabel title_, subtitle_{TextSize::Caption};
  std::string suffix_;
  render::TextureView cover_;
  render::FontView suffixFont_;
  std::optional<render::Color> color_;
  float suffixWidth_ = 0;
  float titleHeight_ = 0, subtitleHeight_ = 0, suffixHeight_ = 0;
};

} // namespace dnx::ui
