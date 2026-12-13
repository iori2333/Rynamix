#include <algorithm>
#include <cmath>

#include <dnx/ui/card.h>
#include <dnx/ui/image.h>
#include "selection_parts.h"

namespace dnx::ui::selection {
void DifficultyCard::set(ListItemData item, bool selected) {
  item_ = std::move(item);
  selected_ = selected;
  setEnabled(item_.enabled);
  invalidate();
}

SizeHint DifficultyCard::onMeasure(const Layout &layout, Extent available) {
  const float width = available.width - 36;
  const auto offset = [&](std::string_view text, TextSize role,
                          render::Font &fitted) {
    const auto font = layout.style.titleFont(role);
    const auto metrics = fitText(layout, text, role, width, font, fitted);
    return (Style::size(role) - metrics.lineHeight) / 2;
  };
  nameY_ = 33 + offset(item_.title, TextSize::Small, nameFont_);
  levelY_ = 60 + offset(item_.subtitle, TextSize::Title, levelFont_);
  return {available, {}};
}

void DifficultyCard::onDraw(render::Canvas &canvas, const Style &style) const {
  const auto b = bounds();
  const auto color = item_.color.value_or(style.accent);
  SelectableCard{color, selected_, hovered()}.draw(canvas, style, b);
  const float x = b.x + 18;
  canvas.fillRect({x, b.y + 18, 27, 3},
                  enabled() ? color : opacity(style.disabled, 80.f / 255));
  const auto name = nameFont_.view().valid() ? nameFont_.view()
                                             : style.titleFont(TextSize::Small);
  const auto level = levelFont_.view().valid()
                         ? levelFont_.view()
                         : style.titleFont(TextSize::Title);
  canvas.text({x, b.y + nameY_},
              {item_.title, name,
               enabled() ? color : opacity(style.disabled, 140.f / 255)});
  canvas.text(
      {x, b.y + levelY_},
      {item_.subtitle, level,
       enabled() ? style.primary : opacity(style.disabled, 100.f / 255)});
}

void Tile::set(ListItemData item, bool selected) {
  item_ = std::move(item);
  selected_ = selected;
  setEnabled(item_.enabled);
  invalidate();
}

SizeHint Tile::onMeasure(const Layout &layout, Extent available) {
  float inset = 36;

  switch (kind_) {
  case TileKind::Option:
    firstSize_ = TextSize::Caption;
    secondSize_ = TextSize::Small;
    inset = 78;
    break;
  case TileKind::Score:
    firstSize_ = TextSize::Title;
    inset = 96;
    break;
  }

  const float width = available.width - inset;
  const bool score = kind_ == TileKind::Score;
  const auto firstFace = score ? layout.style.titleFont(firstSize_)
                               : layout.style.font(firstSize_);
  const auto secondFace = layout.style.font(secondSize_);
  const auto first = fitText(layout, item_.title, firstSize_, width, firstFace,
                             firstFont_, score ? 5.f / 6 : 1.f);
  const auto second = fitText(layout, item_.subtitle, secondSize_, width,
                              secondFace, secondFont_);
  firstFace_ = firstFont_.view().valid() ? firstFont_.view() : firstFace;
  first_ = textLine(firstFace_, item_.title, first.baseline);
  second_ =
      textLine(secondFont_.view().valid() ? secondFont_.view() : secondFace,
               item_.subtitle, second.baseline);
  return {available, {}};
}

void Tile::onDraw(render::Canvas &canvas, const Style &style) const {
  if (item_.title.empty()) {
    return;
  }

  const auto b = bounds();
  // A rule can be active even when the player cannot change it.
  const bool activeOption =
      kind_ == TileKind::Option && item_.color.has_value();
  const auto visual = style.buttonVisual(
      {enabled() || activeOption, pressed(), selected_, hovered(), false});
  auto title = visual.icon;
  auto value = title;
  auto fill = visual.background;
  float x = b.x + 18;
  const float center = b.y + b.h / 2;

  if (kind_ == TileKind::Score) {
    title = item_.color.value_or(style.accent);
    x = b.x + 84;
  } else {
    title = item_.color.value_or(style.muted);
    if (item_.color == style.warning) {
      // Keep the warning tint independent of the cyan interaction surfaces.
      const float weight = pressed() ? .44f : hovered() ? .34f : .22f;
      fill = Card::tinted(style.button, style.warning, weight);
    } else if (item_.color) {
      fill = Card::tinted(fill, *item_.color, .22f);
    } else if (enabled()) {
      value = style.muted;
    }
    x = b.x + 63;
  }

  if (kind_ == TileKind::Option) {
    Card{fill}.draw(canvas, b);
  }

  Icon::draw(canvas, style, item_.icon, {x - 46, center - 15, 30, 30}, title);

  const auto y = textPairY(first_, second_, center, TextSpacing::Compact);
  const auto second =
      secondFont_.view().valid() ? secondFont_.view() : style.font(secondSize_);
  canvas.text({x, y[0]}, {item_.title, firstFace_, title});

  if (!item_.subtitle.empty()) {
    canvas.text({x, y[1]}, {item_.subtitle, second, value});
  }
}

namespace {
// Use the same line boxes for the cached heading and the chart metadata.
// Leading also leaves space for glyphs below the last baseline in each layer.
constexpr float informationLeading = 12;
} // namespace

Information::Information() {
  heading_.setGap(informationLeading);
  heading_.add(title_);
  heading_.add(author_);
  headingContext_.mount(heading_);
  attach(metadata_);
  title_.setActive(true);
  author_.setActive(true);
  metadata_.setActive(true);
}

void Information::clear() {
  cache_ = {};
  invalidate();
}

void Information::update(const SelectionDetail &detail) {
  if (title_.text() != detail.title || author_.text() != detail.author) {
    title_.setText(detail.title);
    author_.setText(detail.author);
    cache_ = {};
  }
  metadata_.setText(detail.metadata);
}

SizeHint Information::onMeasure(const Layout &layout, Extent available) {
  const auto &style = layout.style;
  // Reserve all three lines. Text width only controls horizontal scrolling.
  const auto lineHeight = [&](TextSize role) {
    const auto metrics =
        layout.measureText({{}, style.font(role)}, Style::size(role));
    return Style::lineHeight(role, metrics);
  };
  headingHeight_ = lineHeight(TextSize::Display) + lineHeight(TextSize::Body) +
                   2 * informationLeading;
  metadata_.measure(layout, available);
  const float height =
      headingHeight_ + lineHeight(TextSize::Caption) + informationLeading;
  return {{available.width, height}, {0, height}};
}

void Information::onArrange(const Layout &layout, Rect b) {
  metadata_.arrange(layout, {b.x, b.y + headingHeight_, b.w,
                             b.h - headingHeight_ - informationLeading});
}

void Information::prepare(render::Device &device, float seconds) {
  headingContext_.advance(seconds);
  auto &canvas = device.canvas();
  const auto box = bounds();

  if (box.w <= 0 || box.h <= 0) {
    return;
  }

  const auto viewport = canvas.viewport();
  const auto pixels = viewport.pixelBounds({0, 0, box.w, headingHeight_});
  const render::Size size{int(pixels.w), int(pixels.h)};

  if (!cache_.valid() || size.width != cache_.w || size.height != cache_.h) {
    cache_ = device.createTarget(size);
    const auto &style = context()->style();
    headingContext_.setStyle(style);
    author_.setColor(style.muted);
  }

  if (!headingContext_.needsRedraw()) {
    return;
  }

  const render::Size logical{int(std::round(box.w)),
                             int(std::round(headingHeight_))};
  render::Device::Target target(device, cache_, logical);
  canvas.clear({0, 0, 0, 0});
  headingContext_.layout(canvas);
  headingContext_.draw(canvas);
  invalidatePaint();
}

void Information::onDraw(render::Canvas &canvas, const Style &) const {
  const auto b = bounds();
  Image{cache_.view()}.draw(canvas, {b.x, b.y, b.w, headingHeight_});
}

Navigation::Navigation(SelectionMode mode, ActionQueue<SelectionEvent> &events)
    : Linear(Axis::Horizontal, Justify::Start, Align::Stretch,
             Scroll::Disabled),
      first_(mode == SelectionMode::Songs ? IconId::Rank : IconId::Songs) {
  setGap(12);
  add(first_);
  add(decorations_);
  add(settings_);

  const auto firstAction = mode == SelectionMode::Songs
                               ? SelectionAction::Ranks
                               : SelectionAction::Songs;
  first_.onClick = [&events, firstAction] { events.push({firstAction}); };
  decorations_.onClick = [&events] {
    events.push({SelectionAction::Decorations});
  };
  settings_.onClick = [&events] { events.push({SelectionAction::Settings}); };
}

PlayActions::PlayActions() {
  play.setIcon(IconId::Play);
  attach(score);
  attach(replay);
  attach(play);
}

SizeHint PlayActions::onMeasure(const Layout &layout, Extent available) {
  const float height = std::max(layout.style.minTouch, 90.f);
  const float playWidth = std::min(360.f, available.width * .45f);
  score.measure(
      layout,
      {std::min(324.f, available.width - playWidth - height - 36), height});
  replay.measure(layout, {height, height});
  play.measure(layout, {playWidth, height});
  return {{available.width, height}, {0, height}};
}

void PlayActions::onArrange(const Layout &layout, Rect area) {
  const float width = std::min(360.f, area.w * .45f);
  const float right = area.x + area.w;
  const float replayX = right - width - 18 - area.h;
  play.arrange(layout, {right - width, area.y, width, area.h});
  replay.arrange(layout, {replayX, area.y, area.h, area.h});
  score.arrange(
      layout, {area.x, area.y, std::min(324.f, replayX - area.x - 18), area.h});
}

Rect PlayActions::badge() const {
  const auto b = score.bounds();
  return {b.x + 9, b.y + (b.h - 66) / 2, 66, 66};
}
} // namespace dnx::ui::selection
