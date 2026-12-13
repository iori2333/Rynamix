#include "selection_parts.h"
#include <algorithm>
#include <cmath>

namespace dnx::ui::selection {
namespace {
void image(render::Canvas &canvas, render::TextureView icon, Rect box,
           render::Color color = {}) {
  if (icon.valid())
    canvas.image(icon, {0, 0, float(icon.w), float(icon.h)}, box, color);
}

render::TextMetrics fit(const Layout &layout, std::string_view text,
                        TextSize role, float width, render::FontView font,
                        render::Font &fitted) {
  fitted = {};
  const float size = Style::size(role);
  const auto metrics = layout.measureText({text, font}, size);
  if (!font.valid() || metrics.width <= width || width <= 0)
    return metrics;

  const float smaller = std::max(1.f, size * width / metrics.width);
  fitted = font.resized(smaller);
  return layout.measureText({text, fitted.view()}, smaller);
}

render::Color withAlpha(render::Color color, int alpha) {
  color.a = alpha / 255.f;
  return color;
}

// Combine the dark base and tint before drawing to avoid a second fill.
render::Color tintedSurface(render::Color base, render::Color tint,
                            float weight) {
  const float alpha = weight + base.a * (1 - weight);
  const float t = weight / alpha;
  return {std::lerp(base.r, tint.r, t), std::lerp(base.g, tint.g, t),
          std::lerp(base.b, tint.b, t), alpha};
}

void selectionSurface(render::Canvas &canvas, const Style &style, Rect b,
                      render::Color tint, bool selected, bool hovered) {
  const auto base = selected ? withAlpha(style.card, 215) : style.card;
  const float weight = (selected ? 46 : hovered ? 30 : 12) / 255.f;
  const auto fill = tintedSurface(base, tint, weight);
  style.drawCard(canvas, b, fill, tint, selected ? 2.25f : 0.f);
  if (selected) {
    const float x = b.x + b.w - 12, y = b.y + 12;
    const render::Vertex corner[] = {{{x - 10.5f, y}, tint, {}},
                                     {{x, y}, tint, {}},
                                     {{x, y + 10.5f}, tint, {}}};
    constexpr int indices[] = {0, 1, 2};
    canvas.triangles(corner, indices);
  }
}
} // namespace

Entry::Entry(EntryKind kind, Bind bind)
    : bind_(std::move(bind)), kind_(kind),
      title_(kind == EntryKind::Menu ? TextSize::Caption : TextSize::Body) {
  attach(title_);
  attach(subtitle_);
}

void Entry::bindRow(std::size_t index) {
  index_ = index;
  bind_(*this, index);
}

void Entry::show(const SelectionItem &item, bool selected, bool reserveCover) {
  reserveCover_ = reserveCover;
  selected_ = selected;
  suffix_ = item.suffix;
  color_ = item.color;
  cover_ = item.icon;
  setEnabled(item.enabled);
  title_.setText(item.title);
  subtitle_.setText(item.subtitle);
  const auto &style = context()->style();
  auto ink = item.enabled ? style.primary : style.muted;
  if (suffix_.empty() && color_)
    ink = *color_;
  title_.setColor(ink);
  subtitle_.setColor(style.muted);
  interactionChanged();
  invalidate();
}

void Entry::setCover(render::TextureView cover) {
  cover_ = cover;
  invalidatePaint();
}

void Entry::interactionChanged() {
  title_.setActive(hovered() || selected_);
  subtitle_.setActive(hovered() || selected_);
}

void Entry::activate() { onSelect(index_); }

SizeHint Entry::onMeasure(const Layout &layout, Extent available) {
  const auto &style = layout.style;
  titleHeight_ = title_.measure(layout, available).preferred.height;
  const auto subtitle = subtitle_.measure(layout, available).preferred;
  const bool paired = kind_ == EntryKind::Library || !subtitle_.text().empty();
  subtitleHeight_ = paired ? subtitle.height : 0;
  if (!suffix_.empty()) {
    const bool difficulty = kind_ == EntryKind::Stage;
    const auto role = difficulty ? TextSize::Body : TextSize::Caption;
    suffixFont_ = difficulty ? style.titleFont(role) : style.font(role);
    const auto metrics =
        layout.measureText({suffix_, suffixFont_}, Style::size(role));
    suffixWidth_ = metrics.width;
    suffixHeight_ =
        difficulty ? metrics.lineHeight : Style::lineHeight(role, metrics);
  }
  return {available, {}};
}

void Entry::onArrange(const Layout &layout, Rect area) {
  const float left = reserveCover_                 ? 162.f
                     : kind_ == EntryKind::Library ? 24.f
                                                   : 21.f;
  const float right = suffix_.empty() ? 24.f : suffixWidth_ + 42;
  const float width = std::max(0.f, area.w - left - right);
  const float gap = subtitleHeight_ > 0 ? 12.f : 0.f;
  const float height = titleHeight_ + gap + subtitleHeight_;
  const float top = area.y + (area.h - height) / 2;
  title_.arrange(layout, {area.x + left, top, width, titleHeight_});
  subtitle_.arrange(layout, {area.x + left, top + titleHeight_ + gap, width,
                             subtitleHeight_});
}

void Entry::onDraw(render::Canvas &canvas, const Style &style) const {
  auto b = bounds();
  if (kind_ == EntryKind::Library) {
    b.w -= 9;
    if (selected_ || hovered())
      selectionSurface(canvas, style, b, style.accent, selected_, hovered());
  } else {
    const auto visual =
        style.buttonVisual({enabled(), pressed(), selected_, hovered(), false});
    canvas.fillRect(b, visual.background);
    if (selected_)
      style.drawUnderline(canvas, b);
  }
  image(canvas, cover_, {b.x + 12, b.y + (b.h - 75) / 2, 132, 75});
  if (!suffix_.empty()) {
    const render::TextRun text{suffix_, suffixFont_,
                               color_.value_or(style.accent)};
    canvas.text(
        {b.x + b.w - 24 - suffixWidth_, b.y + (b.h - suffixHeight_) / 2}, text);
  }
}

void DifficultyCard::set(SelectionItem item, bool selected) {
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
    const auto metrics = fit(layout, text, role, width, font, fitted);
    return (Style::size(role) - metrics.lineHeight) / 2;
  };
  nameY_ = 33 + offset(item_.title, TextSize::Small, nameFont_);
  levelY_ = 60 + offset(item_.subtitle, TextSize::Title, levelFont_);
  return {available, {}};
}

void DifficultyCard::onDraw(render::Canvas &canvas, const Style &style) const {
  const auto b = bounds();
  const auto color = item_.color.value_or(style.accent);
  selectionSurface(canvas, style, b, color, selected_, hovered());
  const float x = b.x + 18;
  canvas.fillRect({x, b.y + 18, 27, 3},
                  enabled() ? color : withAlpha(style.disabled, 80));
  const auto name = nameFont_.view().valid() ? nameFont_.view()
                                             : style.titleFont(TextSize::Small);
  const auto level = levelFont_.view().valid()
                         ? levelFont_.view()
                         : style.titleFont(TextSize::Title);
  canvas.text(
      {x, b.y + nameY_},
      {item_.title, name, enabled() ? color : withAlpha(style.disabled, 140)});
  canvas.text({x, b.y + levelY_},
              {item_.subtitle, level,
               enabled() ? style.primary : withAlpha(style.disabled, 100)});
}

void Tile::set(SelectionItem item, bool selected) {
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
  case TileKind::Play:
    firstSize_ = TextSize::Heading;
    inset = 84;
    break;
  case TileKind::Score:
    firstSize_ = TextSize::Title;
    inset = 96;
    break;
  }
  const float width = available.width - inset;
  const auto firstFace = layout.style.font(firstSize_);
  const auto secondFace = layout.style.font(secondSize_);
  const auto first =
      fit(layout, item_.title, firstSize_, width, firstFace, firstFont_);
  const auto second =
      fit(layout, item_.subtitle, secondSize_, width, secondFace, secondFont_);
  firstWidth_ = first.width;
  const auto line = [](render::FontView font, std::string_view text,
                       float baseline) {
    if (text.empty())
      return TextLine{};
    return TextLine{font.valid() ? font.inkBounds(text).y : 0.f, baseline};
  };
  first_ = line(firstFont_.view().valid() ? firstFont_.view() : firstFace,
                item_.title, first.baseline);
  second_ = line(secondFont_.view().valid() ? secondFont_.view() : secondFace,
                 item_.subtitle, second.baseline);
  return {available, {}};
}

void Tile::onDraw(render::Canvas &canvas, const Style &style) const {
  if (item_.title.empty())
    return;
  const auto b = bounds();
  // A rule can be active even when the player cannot change it.
  const bool activeOption = kind_ == TileKind::Option && item_.color.has_value();
  const auto visual = style.buttonVisual(
      {enabled() || activeOption, pressed(), selected_, hovered(), false});
  auto title = visual.icon;
  auto value = title;
  auto fill = visual.background;
  float x = b.x + 18;
  const float center = b.y + b.h / 2;

  if (kind_ == TileKind::Play && enabled()) {
    fill = pressed() ? style.muted : hovered() ? style.primary : style.accent;
    title = style.onLight;
    x = b.x + (b.w - firstWidth_ + 48) / 2;
  } else if (kind_ == TileKind::Score) {
    title = item_.color.value_or(style.accent);
    x = b.x + 84;
  } else if (kind_ == TileKind::Option) {
    title = item_.color.value_or(style.muted);
    if (item_.color == style.warning) {
      // Keep the warning tint independent of the cyan interaction surfaces.
      const float weight = pressed() ? .44f : hovered() ? .34f : .22f;
      fill = tintedSurface(style.button, style.warning, weight);
    } else if (item_.color) {
      fill = tintedSurface(fill, *item_.color, .22f);
    } else if (enabled()) {
      value = style.muted;
    }
    x = b.x + 63;
  }
  canvas.fillRect(b, fill);
  image(canvas, item_.icon, {x - 46, center - 15, 30, 30}, title);

  const auto y = textPairY(first_, second_, center, TextSpacing::Compact);
  const auto first =
      firstFont_.view().valid() ? firstFont_.view() : style.font(firstSize_);
  const auto second =
      secondFont_.view().valid() ? secondFont_.view() : style.font(secondSize_);
  canvas.text({x, y[0]}, {item_.title, first, title});
  if (!item_.subtitle.empty())
    canvas.text({x, y[1]}, {item_.subtitle, second, value});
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
  if (box.w <= 0 || box.h <= 0)
    return;
  const auto viewport = canvas.viewport();
  const auto pixels = viewport.pixelBounds({0, 0, box.w, headingHeight_});
  const render::Size size{int(pixels.w), int(pixels.h)};
  if (!cache_.valid() || size.width != cache_.w || size.height != cache_.h) {
    cache_ = device.createTarget(size);
    const auto &style = context()->style();
    headingContext_.setStyle(style);
    author_.setColor(style.muted);
  }
  if (!headingContext_.needsRedraw())
    return;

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
  image(canvas, cache_.view(), {b.x, b.y, b.w, headingHeight_});
}

Navigation::Navigation(SelectionMode mode, ActionQueue<SelectionEvent> &events)
    : Linear(Axis::Horizontal, Justify::Start, Align::Stretch,
             Scroll::Disabled),
      mode_(mode) {
  setGap(12);
  add(first_);
  add(decorations_);
  add(settings_);

  const auto firstAction = mode == SelectionMode::Songs ? SelectionAction::Ranks
                                                        : SelectionAction::Songs;
  first_.onClick = [&events, firstAction] { events.push({firstAction}); };
  decorations_.onClick = [&events] {
    events.push({SelectionAction::Decorations});
  };
  settings_.onClick = [&events] { events.push({SelectionAction::Settings}); };
}

void Navigation::setIcons(const SelectionIcons &icons) {
  first_.setIcon(mode_ == SelectionMode::Songs ? icons.ranks : icons.songs,
                 true);
  decorations_.setIcon(icons.decorations, true);
  settings_.setIcon(icons.settings, true);
}

PlayActions::PlayActions() {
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
