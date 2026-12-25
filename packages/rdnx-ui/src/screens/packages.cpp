#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include <dnx/ui/choices.h>
#include <dnx/ui/screens/packages.h>
#include <dnx/ui/typography.h>

namespace dnx::ui {
namespace {
constexpr float rowHeight = 96;
constexpr float rowGap = 12;
constexpr float rowStride = rowHeight + rowGap;
constexpr float handleMinWidth = 60;
constexpr float autoScrollEdge = 72;
constexpr float autoScrollMaxSpeed = 680;

void drawGrip(render::Canvas &canvas, Rect area, render::Color color) {
  constexpr float barW = 24;
  constexpr float barH = 3;
  constexpr float barGap = 7;
  const float x = std::round(area.x + (area.w - barW) / 2);
  const float cy = area.y + area.h / 2;
  for (int i = -1; i <= 1; ++i) {
    const float y = std::round(cy + i * (barH + barGap) - barH / 2);
    canvas.fillRect({x, y, barW, barH}, color);
  }
}

class DragHandle final : public Component {
public:
  std::function<void(Drag, Point)> onDrag;

private:
  SizeHint onMeasure(const Layout &layout, Extent available) override {
    const float width = std::max(handleMinWidth, layout.style.minTouch);
    return {{width, available.height}, {width, 0}};
  }

  void onDraw(render::Canvas &canvas, const Style &style) const override {
    const auto color = !enabled()  ? opacity(style.disabled, .45f)
                       : pressed() ? style.accent
                       : hovered() ? style.primary
                                   : style.muted;
    drawGrip(canvas, bounds(), color);
  }

  bool interactive() const override { return enabled(); }
  bool draggable(Axis axis) const override {
    return enabled() && axis == Axis::Vertical;
  }
  void drag(Drag phase, Point point) override {
    if (onDrag) {
      onDrag(phase, point);
    }
  }
};

class RowBody final : public Component {
public:
  RowBody() {
    attach(title_);
    attach(subtitle_);
  }

  void set(const PackageEntry &entry) {
    interactive_ = entry.toggleable;
    active_ = entry.active;
    lockedToggle_ = entry.lockedToggle;
    title_.setText(entry.title);
    subtitle_.setText(entry.subtitle);
    badge_ = entry.badge;
    invalidate();
  }

  std::function<void()> onClick;

private:
  SizeHint onMeasure(const Layout &layout, Extent available) override {
    const auto &style = layout.style;
    if (active_ && !lockedToggle_) {
      title_.setColor(style.accent);
    } else {
      title_.clearColor();
    }
    badgeWidth_ = 0;
    if (!badge_.empty()) {
      const auto metrics =
          layout.measureText({badge_, style.font(TextSize::Caption)},
                             Style::size(TextSize::Caption));
      badgeWidth_ = metrics.width + 24;
    }
    const float textW = std::max(
        0.f, available.width - (badgeWidth_ > 0 ? badgeWidth_ + style.gap : 0));
    titleHeight_ =
        title_.measure(layout, {textW, available.height}).preferred.height;
    subtitleHeight_ =
        subtitle_.measure(layout, {textW, available.height}).preferred.height;
    return {available, {0, available.height}};
  }

  void onArrange(const Layout &layout, Rect area) override {
    const auto &style = layout.style;
    const float textW =
        std::max(0.f, area.w - (badgeWidth_ > 0 ? badgeWidth_ + style.gap : 0));
    const bool hasSub = !subtitle_.text().empty();
    const float gap = hasSub ? 4.f : 0.f;
    const float totalH = titleHeight_ + (hasSub ? gap + subtitleHeight_ : 0.f);
    const float top = area.y + std::max(0.f, (area.h - totalH) / 2);
    title_.arrange(layout, {area.x, top, textW, titleHeight_});
    if (hasSub) {
      subtitle_.arrange(
          layout, {area.x, top + titleHeight_ + gap, textW, subtitleHeight_});
    } else {
      subtitle_.arrange(layout, {area.x, area.y, 0, 0});
    }
  }

  void onDraw(render::Canvas &canvas, const Style &style) const override {
    const auto box = bounds();
    if (!badge_.empty() && badgeWidth_ > 0) {
      const float pillH = Style::size(TextSize::Caption) + 14;
      const Rect pill{box.x + box.w - badgeWidth_, box.y + (box.h - pillH) / 2,
                      badgeWidth_, pillH};
      const auto bg =
          active_ ? opacity(style.selected, .9f) : opacity(style.track, .9f);
      const auto fg = active_ ? style.accent : style.muted;
      canvas.fillRect(pill, bg);
      drawLine(canvas, {pill.x + pill.w / 2, pill.y + pill.h / 2}, badge_,
               style.font(TextSize::Caption), fg, Align::Center);
    }
  }

  bool interactive() const override { return interactive_; }
  void activate() override {
    if (interactive_ && onClick) {
      onClick();
    }
  }
  void interactionChanged() override {
    title_.setActive(hovered() || pressed());
    if (interactive_) {
      invalidatePaint();
    }
  }

  MarqueeLabel title_{TextSize::Body, Align::Start};
  MarqueeLabel subtitle_{TextSize::Caption, Align::Start};
  std::string badge_;
  float badgeWidth_ = 0, titleHeight_ = 0, subtitleHeight_ = 0;
  bool interactive_ = false, active_ = false, lockedToggle_ = false;
};

class SwitchPill final : public Component {
public:
  void setState(bool checked, bool locked) {
    if (checked_ != checked || locked_ != locked) {
      checked_ = checked;
      locked_ = locked;
      setEnabled(!locked);
      invalidatePaint();
    }
  }

  std::function<void()> onToggle;

private:
  SizeHint onMeasure(const Layout &layout, Extent available) override {
    const float w = std::max(96.f, layout.style.minTouch);
    return {{w, available.height}, {w, 0}};
  }

  void onDraw(render::Canvas &canvas, const Style &style) const override {
    const auto box = bounds();
    constexpr float trackW = 68.f;
    constexpr float trackH = 36.f;
    constexpr float pad = 4.f;
    constexpr float thumbSide = trackH - 2 * pad;
    const Rect track{std::round(box.x + (box.w - trackW) / 2),
                     std::round(box.y + (box.h - trackH) / 2), trackW, trackH};
    const float alpha = locked_ ? .55f : 1.f;
    const auto trackBg =
        checked_ ? opacity(style.selected, alpha) : opacity(style.track, alpha);
    const auto border =
        checked_ ? opacity(style.accent, alpha) : opacity(style.divider, alpha);
    canvas.fillRect(track, border);
    canvas.fillRect({track.x + 2, track.y + 2, track.w - 4, track.h - 4},
                    trackBg);
    const float thumbX =
        checked_ ? track.x + track.w - pad - thumbSide : track.x + pad;
    const auto thumbColor =
        checked_ ? opacity(style.primary, alpha)
                 : (hovered() || pressed() ? style.primary : style.muted);
    canvas.fillRect({thumbX, track.y + pad, thumbSide, thumbSide}, thumbColor);
  }

  bool interactive() const override { return !locked_; }
  void activate() override {
    if (!locked_ && onToggle) {
      onToggle();
    }
  }
  void interactionChanged() override { invalidatePaint(); }

  bool checked_ = false;
  bool locked_ = false;
};

class RemoveButton final : public Component {
public:
  std::function<void()> onClick;

private:
  SizeHint onMeasure(const Layout &layout, Extent available) override {
    const float side =
        std::max(layout.style.controlHeight, layout.style.minTouch);
    return {{side, available.height}, {side, 0}};
  }

  void onDraw(render::Canvas &canvas, const Style &style) const override {
    if (!enabled()) {
      return;
    }
    const auto box = bounds();
    if (pressed() || hovered()) {
      canvas.fillRect(box, pressed() ? opacity(style.warning, .28f)
                                     : opacity(style.warning, .14f));
    }
    const float side = 30.f;
    const auto tint = pressed() || hovered() ? style.warning : style.muted;
    Icon::draw(
        canvas, style, IconId::Close,
        {box.x + (box.w - side) / 2, box.y + (box.h - side) / 2, side, side},
        tint);
  }

  bool interactive() const override { return enabled(); }
  void activate() override {
    if (onClick) {
      onClick();
    }
  }
  void interactionChanged() override { invalidatePaint(); }
};

class PackageRow final : public Component {
public:
  PackageRow() {
    attach(handle_);
    attach(body_);
    attach(toggle_);
    attach(remove_);
  }

  void set(const PackageEntry &entry, bool canDrag) {
    entry_ = entry;
    deletable_ = entry.deletable;
    hasToggle_ = entry.toggleable || entry.lockedToggle;
    handle_.setEnabled(canDrag);
    body_.set(entry);
    toggle_.setState(entry.active || entry.lockedToggle, entry.lockedToggle);
    remove_.setEnabled(deletable_);
    invalidate();
  }

  void setGhost(bool ghost) {
    if (ghost_ != ghost) {
      ghost_ = ghost;
      invalidatePaint();
    }
  }

  const PackageEntry &entry() const { return entry_; }
  DragHandle &handle() { return handle_; }
  RowBody &body() { return body_; }
  SwitchPill &toggleButton() { return toggle_; }
  RemoveButton &removeButton() { return remove_; }

private:
  SizeHint onMeasure(const Layout &layout, Extent available) override {
    const auto &style = layout.style;
    handleW_ =
        handle_.measure(layout, {available.width, rowHeight}).preferred.width;
    toggleW_ = hasToggle_
                   ? toggle_.measure(layout, {available.width, rowHeight})
                         .preferred.width
                   : 0.f;
    removeW_ = deletable_
                   ? remove_.measure(layout, {available.width, rowHeight})
                         .preferred.width
                   : 0.f;
    const float rightPad =
        (hasToggle_ || deletable_) ? style.gap / 2 : style.buttonPadding;
    const float bodyW = std::max(0.f, available.width - handleW_ - toggleW_ -
                                          removeW_ - rightPad);
    body_.measure(layout, {bodyW, rowHeight});
    return {{available.width, rowHeight}, {available.width, rowHeight}};
  }

  void onArrange(const Layout &layout, Rect area) override {
    const auto &style = layout.style;
    handle_.arrange(layout, {area.x, area.y, handleW_, area.h});
    const float rightPad =
        (hasToggle_ || deletable_) ? style.gap / 2 : style.buttonPadding;
    const float bodyW =
        std::max(0.f, area.w - handleW_ - toggleW_ - removeW_ - rightPad);
    body_.arrange(layout, {area.x + handleW_, area.y, bodyW, area.h});
    float rightX = area.x + area.w;
    if (deletable_) {
      rightX -= removeW_;
      remove_.arrange(layout, {rightX, area.y, removeW_, area.h});
    } else {
      remove_.arrange(layout, {rightX, area.y, 0, 0});
    }
    if (hasToggle_) {
      rightX -= toggleW_;
      toggle_.arrange(layout, {rightX, area.y, toggleW_, area.h});
    } else {
      toggle_.arrange(layout, {rightX, area.y, 0, 0});
    }
  }

  void onDraw(render::Canvas &canvas, const Style &style) const override {
    const auto box = bounds();
    if (ghost_) {
      canvas.fillRect(box, opacity(style.track, .45f));
      return;
    }
    const bool bodyHot =
        entry_.toggleable && (body_.hovered() || body_.pressed());
    const auto bg = bodyHot ? (body_.pressed() ? style.pressed : style.hover)
                    : (entry_.active && !entry_.lockedToggle) ? style.selected
                                                              : style.button;
    canvas.fillRect(box, bg);
    if (entry_.active && !entry_.lockedToggle) {
      style.drawUnderline(canvas, box);
    }
  }

  PackageEntry entry_;
  DragHandle handle_;
  RowBody body_;
  SwitchPill toggle_;
  RemoveButton remove_;
  float handleW_ = 0, toggleW_ = 0, removeW_ = 0;
  bool hasToggle_ = false;
  bool deletable_ = false;
  bool ghost_ = false;
};

struct DragState {
  bool active = false;
  PackageSection section = PackageSection::Packages;
  std::size_t from = 0;
  std::size_t to = 0;
  float grabOffsetY = 0;
  float pointerY = 0;
  float width = 0;
  float x = 0;
  PackageEntry entry;
};

class ReorderableSection final : public Component {
public:
  ReorderableSection(PackageSection section, DragState &drag)
      : section_(section), drag_(drag) {
    heading_.setMuted(true);
    empty_.setMuted(true);
    attach(heading_);
    attach(empty_);
  }

  void setHeading(std::string_view text) { heading_.setText(text); }
  void setEmptyText(std::string_view text) { empty_.setText(text); }

  void setEntries(const std::vector<PackageEntry> &entries) {
    if (drag_.active && drag_.section == section_) {
      drag_.active = false;
    }
    draggableCount_ = 0;
    while (draggableCount_ < entries.size() &&
           !entries[draggableCount_].pinned) {
      ++draggableCount_;
    }
    while (rows_.size() > entries.size()) {
      rows_.pop_back();
    }
    for (std::size_t i = 0; i < entries.size(); ++i) {
      if (i == rows_.size()) {
        auto row = std::make_unique<PackageRow>();
        attach(*row);
        rows_.push_back(std::move(row));
      }
      auto &row = *rows_[i];
      const bool canDrag = !entries[i].pinned && draggableCount_ > 1;
      row.set(entries[i], canDrag);
      row.setGhost(false);
      row.handle().onDrag = [this, i](Drag phase, Point point) {
        if (onDrag) {
          onDrag(section_, i, phase, point);
        }
      };
      const auto emitToggle = [this, id = entries[i].id,
                               next = !entries[i].active] {
        if (onToggle) {
          onToggle(section_, id, next);
        }
      };
      row.body().onClick = emitToggle;
      row.toggleButton().onToggle = emitToggle;
      row.removeButton().onClick = [this, id = entries[i].id] {
        if (onRemove) {
          onRemove(section_, id);
        }
      };
    }
    setVisibleRange(0, rows_.empty() ? 2 : 2 + rows_.size());
    invalidate();
  }

  std::size_t count() const { return rows_.size(); }
  std::size_t draggableCount() const { return draggableCount_; }
  float listTop() const { return bounds().y + listOffset_; }
  Rect rowBounds(std::size_t index) const { return rows_.at(index)->bounds(); }
  const PackageEntry &entryAt(std::size_t index) const {
    return rows_.at(index)->entry();
  }

  void refreshDrag() {
    const bool active = drag_.active && drag_.section == section_;
    for (std::size_t i = 0; i < rows_.size(); ++i) {
      rows_[i]->setGhost(active && i == drag_.from);
    }
    invalidatePlacement();
    invalidatePaint();
  }

  std::function<void(PackageSection, std::size_t, Drag, Point)> onDrag;
  std::function<void(PackageSection, std::string, bool)> onToggle;
  std::function<void(PackageSection, std::string)> onRemove;

private:
  SizeHint onMeasure(const Layout &layout, Extent available) override {
    const float headH = heading_.measure(layout, available).preferred.height;
    const float headGap = 14.f;
    listOffset_ = headH + headGap;
    if (rows_.empty()) {
      emptyH_ =
          std::max(60.f, empty_.measure(layout, available).preferred.height);
      return {{available.width, listOffset_ + emptyH_},
              {available.width, listOffset_ + emptyH_}};
    }
    emptyH_ = 0;
    for (auto &row : rows_) {
      row->measure(layout, {available.width, rowHeight});
    }
    const float rowsH = rows_.size() * rowHeight + (rows_.size() - 1) * rowGap;
    return {{available.width, listOffset_ + rowsH},
            {available.width, listOffset_ + rowsH}};
  }

  void onArrange(const Layout &layout, Rect area) override {
    heading_.arrange(layout, {area.x, area.y, area.w, listOffset_ - 14.f});
    if (rows_.empty()) {
      empty_.arrange(layout, {area.x, area.y + listOffset_, area.w, emptyH_});
      return;
    }
    empty_.arrange(layout, {area.x, area.y + listOffset_, 0, 0});
    const bool active = drag_.active && drag_.section == section_;
    for (std::size_t i = 0; i < rows_.size(); ++i) {
      std::size_t slot = i;
      if (active) {
        if (i == drag_.from) {
          slot = drag_.to;
        } else if (drag_.from < drag_.to && i > drag_.from && i <= drag_.to) {
          slot = i - 1;
        } else if (drag_.from > drag_.to && i >= drag_.to && i < drag_.from) {
          slot = i + 1;
        }
      }
      rows_[i]->arrange(
          layout,
          {area.x, area.y + listOffset_ + slot * rowStride, area.w, rowHeight});
    }
  }

  void onDraw(render::Canvas &canvas, const Style &style) const override {
    if (!drag_.active || drag_.section != section_ || rows_.empty()) {
      return;
    }
    const auto box = bounds();
    const float y = box.y + listOffset_ + drag_.to * rowStride;
    canvas.fillRect({box.x, y, box.w, 3}, style.accent);
    canvas.fillRect({box.x, y + rowHeight - 3, box.w, 3}, style.accent);
  }

  PackageSection section_;
  DragState &drag_;
  Label heading_{TextSize::Caption};
  Label empty_{TextSize::Body};
  std::vector<std::unique_ptr<PackageRow>> rows_;
  std::size_t draggableCount_ = 0;
  float listOffset_ = 0;
  float emptyH_ = 0;
};

class DragPreview final : public Component {
public:
  explicit DragPreview(const DragState &drag) : drag_(drag) {}
  void refresh() { invalidatePaint(); }

private:
  SizeHint onMeasure(const Layout &, Extent available) override {
    return {available, {}};
  }
  bool acceptsPoint(Point) const override { return false; }

  void onDraw(render::Canvas &canvas, const Style &style) const override {
    if (!drag_.active) {
      return;
    }
    const auto clip = bounds();
    const float y =
        std::clamp(drag_.pointerY - drag_.grabOffsetY, clip.y - rowHeight / 2,
                   clip.y + clip.h - rowHeight / 2);
    const Rect card{drag_.x, y, drag_.width, rowHeight};
    canvas.fillRect({card.x, card.y + 6, card.w, card.h}, {0, 0, 0, .42f});
    canvas.fillRect(card, style.hover);
    canvas.fillRect({card.x, card.y, card.w, 3}, style.accent);
    canvas.fillRect({card.x, card.y + card.h - 3, card.w, 3}, style.accent);
    const float handleW = std::max(handleMinWidth, style.minTouch);
    drawGrip(canvas, {card.x, card.y, handleW, card.h}, style.accent);

    const float textX = card.x + handleW;
    const auto bodyFont = style.font(TextSize::Body);
    const auto captionFont = style.font(TextSize::Caption);
    if (drag_.entry.subtitle.empty()) {
      drawLine(canvas, {textX, card.y + card.h / 2}, drag_.entry.title,
               bodyFont, style.primary);
    } else {
      drawLine(canvas, {textX, card.y + card.h * .36f}, drag_.entry.title,
               bodyFont, style.primary);
      drawLine(canvas, {textX, card.y + card.h * .68f}, drag_.entry.subtitle,
               captionFont, style.muted);
    }
  }

  const DragState &drag_;
};

class ListStack final : public Component {
public:
  ListStack(ScrollView &packages, ScrollView &singles, ScrollView &themes,
            DragPreview &preview)
      : packages_(packages), singles_(singles), themes_(themes),
        preview_(preview) {
    attach(packages_);
    attach(singles_);
    attach(themes_);
    attach(preview_);
  }

  void setTab(PackagesTab tab) {
    if (tab_ != tab) {
      tab_ = tab;
      invalidate();
    }
  }

  ScrollView &activeScroll() {
    switch (tab_) {
    case PackagesTab::Packages:
      return packages_;
    case PackagesTab::Singles:
      return singles_;
    case PackagesTab::Themes:
      return themes_;
    }
    std::unreachable();
  }

private:
  SizeHint onMeasure(const Layout &layout, Extent available) override {
    preview_.measure(layout, available);
    return activeScroll().measure(layout, available);
  }
  void onArrange(const Layout &layout, Rect area) override {
    const Rect empty{area.x, area.y, 0, 0};
    packages_.arrange(layout, tab_ == PackagesTab::Packages ? area : empty);
    singles_.arrange(layout, tab_ == PackagesTab::Singles ? area : empty);
    themes_.arrange(layout, tab_ == PackagesTab::Themes ? area : empty);
    preview_.arrange(layout, area);
  }
  bool hasContent() const override { return false; }

  ScrollView &packages_;
  ScrollView &singles_;
  ScrollView &themes_;
  DragPreview &preview_;
  PackagesTab tab_ = PackagesTab::Packages;
};
} // namespace

struct PackagesPage::Impl {
  explicit Impl(PackagesPage &owner)
      : owner(owner), packagesSection(PackageSection::Packages, drag),
        standaloneSection(PackageSection::StandaloneSongs, drag),
        themesSection(PackageSection::Themes, drag), preview(drag),
        listStack(packagesScroll, singlesScroll, themesScroll, preview) {
    body.setGap(18);
    topBar.setGap(24);
    hint.setMuted(true);
    topBar.add(tabs);
    topBar.add(hint, 1);
    body.add(topBar);
    body.add(listStack, 1);

    packagesScroll.content().setGap(28);
    packagesScroll.content().add(packagesSection);
    singlesScroll.content().setGap(28);
    singlesScroll.content().add(standaloneSection);
    themesScroll.content().setGap(28);
    themesScroll.content().add(themesSection);

    footer.add(resetOrder);
    footer.add(importButton);

    close.onClick = [&owner] { owner.actions_.push(PackagesCommand::Close); };
    importButton.onClick = [&owner] {
      owner.actions_.push(PackagesCommand::Import);
    };
    resetOrder.onClick = [&owner] {
      owner.actions_.push(PackagesCommand::ResetOrder);
    };
    tabs.options.onChange = [this, &owner](std::string key) {
      const auto next = key == "themes"    ? PackagesTab::Themes
                        : key == "singles" ? PackagesTab::Singles
                                           : PackagesTab::Packages;
      if (next != currentTab) {
        owner.actions_.push(SwitchPackagesTab{next});
      }
    };

    const auto wire = [&](ReorderableSection &section) {
      section.onDrag = [this](PackageSection which, std::size_t index,
                              Drag phase, Point point) {
        handleDrag(which, index, phase, point);
      };
      section.onToggle = [&owner](PackageSection which, std::string id,
                                  bool enabled) {
        owner.actions_.push(TogglePackage{which, std::move(id), enabled});
      };
      section.onRemove = [&owner](PackageSection which, std::string id) {
        owner.actions_.push(RemovePackage{which, std::move(id)});
      };
    };
    wire(packagesSection);
    wire(standaloneSection);
    wire(themesSection);
  }

  ReorderableSection &sectionFor(PackageSection which) {
    switch (which) {
    case PackageSection::Packages:
      return packagesSection;
    case PackageSection::StandaloneSongs:
      return standaloneSection;
    case PackageSection::Themes:
      return themesSection;
    }
    std::unreachable();
  }

  void updateDropTarget() {
    auto &section = sectionFor(drag.section);
    const std::size_t n = section.draggableCount();
    if (n <= 1) {
      return;
    }
    const float centerY = drag.pointerY - drag.grabOffsetY + rowHeight / 2;
    const int slot =
        static_cast<int>(std::floor((centerY - section.listTop()) / rowStride));
    const auto clamped =
        static_cast<std::size_t>(std::clamp(slot, 0, static_cast<int>(n) - 1));
    if (clamped != drag.to) {
      drag.to = clamped;
      section.refreshDrag();
    }
    preview.refresh();
  }

  void handleDrag(PackageSection which, std::size_t index, Drag phase,
                  Point point) {
    auto &section = sectionFor(which);
    if (phase == Drag::Begin) {
      if (index >= section.draggableCount() || section.draggableCount() <= 1) {
        return;
      }
      const auto box = section.rowBounds(index);
      drag.active = true;
      drag.section = which;
      drag.from = drag.to = index;
      drag.grabOffsetY = std::clamp(point.y - box.y, 0.f, rowHeight);
      drag.pointerY = point.y;
      drag.x = box.x;
      drag.width = box.w;
      drag.entry = section.entryAt(index);
      section.refreshDrag();
      preview.refresh();
      owner.animate(true);
      return;
    }
    if (!drag.active || drag.section != which) {
      return;
    }
    if (phase == Drag::Move) {
      drag.pointerY = point.y;
      updateDropTarget();
      return;
    }
    owner.animate(false);
    const std::size_t from = drag.from;
    const std::size_t to = drag.to;
    drag.active = false;
    section.refreshDrag();
    preview.refresh();
    if (phase == Drag::End && from != to) {
      owner.actions_.push(MovePackage{which, from, to});
    }
  }

  void tick(float seconds) {
    if (!drag.active) {
      return;
    }
    auto &scroll = listStack.activeScroll();
    const auto vp = scroll.bounds();
    if (vp.h <= 0) {
      return;
    }
    float delta = 0;
    if (drag.pointerY < vp.y + autoScrollEdge) {
      const float ratio = std::clamp(
          (vp.y + autoScrollEdge - drag.pointerY) / autoScrollEdge, 0.f, 1.f);
      delta = -autoScrollMaxSpeed * ratio * seconds;
    } else if (drag.pointerY > vp.y + vp.h - autoScrollEdge) {
      const float ratio = std::clamp(
          (drag.pointerY - (vp.y + vp.h - autoScrollEdge)) / autoScrollEdge,
          0.f, 1.f);
      delta = autoScrollMaxSpeed * ratio * seconds;
    }
    if (delta != 0 && scroll.content().scrollBy(delta)) {
      updateDropTarget();
    }
  }

  void syncVisibleSections() { listStack.setTab(currentTab); }

  PackagesPage &owner;
  PackagesLabels labels;
  PackagesTab currentTab = PackagesTab::Packages;
  bool tabInitialized = false;
  DragState drag;

  IconButton close{IconId::Close};
  Column body;
  Row topBar{Justify::Between, Align::Center};
  ChoiceGroup tabs;
  Label hint{TextSize::Caption, Align::End};
  ScrollView packagesScroll;
  ScrollView singlesScroll;
  ScrollView themesScroll;
  ReorderableSection packagesSection;
  ReorderableSection standaloneSection;
  ReorderableSection themesSection;
  DragPreview preview;
  ListStack listStack;
  Row footer{Justify::Between};
  Button resetOrder;
  Button importButton;
  Dialog dialog;
};

PackagesPage::PackagesPage() : data_(std::make_unique<Impl>(*this)) {
  setNavigation(data_->close);
  setBody(data_->body);
  setFooter(data_->footer);
  setOverlay(data_->dialog);
}

PackagesPage::~PackagesPage() = default;

Dialog &PackagesPage::dialog() { return data_->dialog; }

void PackagesPage::setLabels(const PackagesLabels &labels) {
  data_->labels = labels;
  setTitle(labels.title);
  const std::array<Option, 3> tabOptions{
      Option{"packages", labels.packagesTab},
      Option{"singles", labels.singlesTab},
      Option{"themes", labels.themesTab},
  };
  data_->tabs.options.setOptions(tabOptions);
  data_->packagesSection.setHeading(labels.packagesSection);
  data_->packagesSection.setEmptyText(labels.emptyPackages);
  data_->standaloneSection.setHeading(labels.standaloneSection);
  data_->standaloneSection.setEmptyText(labels.emptyStandalone);
  data_->themesSection.setHeading(labels.themesSection);
  data_->themesSection.setEmptyText(labels.emptyThemes);
  data_->resetOrder.setText(labels.resetOrder);
  data_->hint.setText(labels.hint);
}

void PackagesPage::update(const PackagesView &view) {
  auto &d = *data_;
  const bool tabChanged = !d.tabInitialized || d.currentTab != view.tab;
  d.currentTab = view.tab;
  d.tabInitialized = true;
  const std::string_view tabKey = view.tab == PackagesTab::Themes ? "themes"
                                  : view.tab == PackagesTab::Singles
                                      ? "singles"
                                      : "packages";
  d.tabs.options.select(tabKey);

  if (d.drag.active) {
    animate(false);
    d.drag.active = false;
  }

  d.packagesSection.setEntries(view.packages);
  d.standaloneSection.setEntries(view.standaloneSongs);
  d.themesSection.setEntries(view.themes);

  if (tabChanged) {
    d.syncVisibleSections();
  }

  d.resetOrder.setEnabled(view.canResetOrder && !view.importing);
  d.importButton.setEnabled(!view.importing);
  d.hint.setText(view.tab == PackagesTab::Themes && !d.labels.themesHint.empty()
                     ? d.labels.themesHint
                     : d.labels.hint);
  d.importButton.setText(view.importing ? d.labels.importing
                                        : (view.tab == PackagesTab::Themes
                                               ? d.labels.importTheme
                                               : d.labels.importMusic));
}

void PackagesPage::tick(float seconds) { data_->tick(seconds); }
} // namespace dnx::ui
