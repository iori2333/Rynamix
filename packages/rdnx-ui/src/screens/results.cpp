#include <numeric>
#include <string>

#include <dnx/ui/card.h>
#include <dnx/ui/grade_badge.h>
#include <dnx/ui/list_item.h>
#include <dnx/ui/menu.h>
#include <dnx/ui/screens/results.h>
#include <dnx/ui/stat_group.h>
#include <dnx/ui/typography.h>

namespace dnx::ui {
namespace {

class JudgmentStats final : public Component {
public:
  const ResultsLabels &labels;
  const ResultDetail &detail;
  bool showTiming = false;

  JudgmentStats(const ResultsLabels &labels, const ResultDetail &detail)
      : labels(labels), detail(detail) {}

  void refresh() { invalidatePaint(); }

private:
  bool interactive() const override { return detail.timing.has_value(); }

  void activate() override {
    showTiming = !showTiming;
    invalidatePaint();
  }

  void interactionChanged() override { invalidatePaint(); }

  SizeHint onMeasure(const Layout &, Extent available) override {
    return {available, {}};
  }

  void onDraw(render::Canvas &canvas, const Style &style) const override {
    const auto b = bounds();
    if (interactive()) {
      if (pressed()) {
        canvas.fillRect(b, opacity(style.pressed, .36f));
      } else if (hovered()) {
        canvas.fillRect(b, opacity(style.hover, .22f));
      }
    }

    const float left = b.x + 24;
    const float statWidth = b.w - 18;
    const std::array colors{style.gold, style.success, style.warning};
    std::array<Stat, 3> stats;

    for (std::size_t i = 0; i < stats.size(); ++i) {
      stats[i] = {labels.judgments[i], detail.counts[i], colors[i],
                  style.primary};
    }

    StatGroup{TextSize::Title}.draw(canvas, style, {left, b.y + 54}, statWidth,
                                    stats);

    if (!showTiming || !detail.timing) {
      return;
    }

    const auto small = style.titleFont(TextSize::Small);
    const float timingY = b.y + 120;
    for (std::size_t i = 0; i < detail.timing->size(); ++i) {
      const auto &entry = (*detail.timing)[i];
      const float x = left + i * statWidth / stats.size();
      const auto fastText = "-" + std::to_string(entry.fast);
      const auto slowText = "+" + std::to_string(entry.slow);
      const auto fastColor =
          opacity(style.accent, entry.fast > 0 ? .95f : .42f);
      const auto slowColor =
          opacity(style.warning, entry.slow > 0 ? .95f : .42f);
      const float fastWidth =
          drawLine(canvas, {x, timingY}, fastText, small, fastColor);
      drawLine(canvas, {x + fastWidth + 14, timingY}, slowText, small,
               slowColor);
    }
  }
};

class ScorePanel final : public Component {
public:
  ResultsLabels labels;
  ResultDetail detail;
  JudgmentStats stats{labels, detail};
  IconButton stages{IconId::Sort};
  std::size_t selectedStage = 0;
  Menu stageMenu{[this] {
    auto row = std::make_unique<ListItem>(
        ListItemStyle{.padding = 24}, [this](ListItem &row, std::size_t index) {
          row.show({labels.stages.at(index)}, stageMenu.selected(index));
        });
    row->onSelect = [this](std::size_t index) { stageMenu.choose(index); };
    return row;
  }};
  Rect grade;

  ScorePanel() {
    attach(name_);
    attach(score_);
    attach(stats);
    attach(stages);
    stages.onClick = [this] {
      stageMenu.open(*context(), stages, labels.stages.size(), 483,
                     selectedStage);
    };
  }

  void refresh() {
    stats.refresh();
    invalidate();
  }

private:
  static constexpr float panelHeight = 495;
  Rect panel_;
  FittedLabel name_{TextSize::Display};
  FittedLabel score_{TextSize::Score, Typeface::Title, 5.f / 6};

  SizeHint onMeasure(const Layout &layout, Extent e) override {
    name_.setText(labels.name);
    score_.setText(detail.score);
    name_.measure(layout, {e.width - 438, 60});
    score_.measure(layout, {e.width - 930, 120});
    stats.measure(layout, e);
    stages.measure(layout, e);
    return {e, {}};
  }

  void onArrange(const Layout &layout, Rect b) override {
    constexpr float heading = 60 + 12 + 24 + 18;
    const float top =
        b.y + (heading + b.h + layout.style.gap - panelHeight) / 2;
    const auto [left, right] = Split{.5f, 36}.columns(b);
    panel_ = {right.x - 48, top, right.w + 48, panelHeight};
    grade = {left.x + (left.w - 48) / 2 - 270, top - 75, 540, 540};
    name_.arrange(layout, {b.x, b.y, b.w - 438, 60});
    score_.arrange(layout, {panel_.x + 45, top + 57, b.w - 930, 120});
    stats.arrange(layout, {panel_.x + 24, top + 204, panel_.w - 48, 150});
    const float size = std::max(57.f, layout.style.minTouch);
    stages.arrange(layout, labels.stages.empty()
                               ? Rect{}
                               : Rect{panel_.x + panel_.w - 36 - size,
                                      top + 13.5f, size, size});
  }

  void onDraw(render::Canvas &canvas, const Style &style) const override {
    const auto b = bounds();
    const auto p = panel_;
    Card{style.resultPanel}.draw(canvas, p);
    const float dividerY = p.y + 369;
    canvas.fillRect({p.x + 48, dividerY, p.w - 96, 1},
                    opacity(style.divider, .78f));
    const auto primary = style.primary;
    const auto muted = style.muted;
    const auto caption = style.titleFont(TextSize::Caption);
    const auto count = style.titleFont(TextSize::Title);
    drawLine(canvas, {b.x + 3, b.y + 84}, detail.subtitle,
             style.font(TextSize::Caption), muted);
    drawLine(canvas, {b.x + b.w - 3, b.y + 36}, labels.difficulty.text,
             style.titleFont(TextSize::Body), labels.difficulty.color,
             Align::End);
    drawLine(canvas, {grade.x + grade.w / 2, p.y + 423}, detail.status.text,
             style.titleFont(detail.statusSize), detail.status.color,
             Align::Center);

    const float left = p.x + 48;
    drawLine(canvas, {left, p.y + 39}, labels.score, caption, primary);
    const auto height = score_.inkHeight();
    canvas.fillRect({p.x, p.y + 117 - height / 2, 6, height}, style.accent);

    const float comboCenter = std::midpoint(dividerY, p.y + p.h);
    drawLine(canvas, {left, comboCenter}, labels.combo, caption, muted);
    const float comboX = p.x + 270;
    const float width =
        drawLine(canvas, {comboX, comboCenter}, detail.combo, count, primary);
    drawLine(canvas, {comboX + width + 18, comboCenter}, detail.total, caption,
             muted);
  }
};
} // namespace

struct ResultsPage::Impl {
  ScorePanel body;
  Row footer;
  ModeLabels modes{Align::Start, Typeface::Title,
                   Style::size(TextSize::Caption)};
  ActionButton retry{ActionButton::Kind::Secondary, {282, 93}};
  ActionButton next{ActionButton::Kind::Primary, {294, 93}};
  ActionQueue<ResultEvent> events;
};

ResultsPage::ResultsPage() : data_(std::make_unique<Impl>()) {
  auto &d = *data_;
  setBody(d.body);
  setFooter(d.footer);
  d.footer.add(d.modes, 1);
  d.retry.setIcon(IconId::Retry);
  d.next.setIcon(IconId::Forward);
  d.footer.add(d.retry);
  d.footer.add(d.next);
  d.retry.onClick = [&d] { d.events.push({ResultAction::Retry}); };
  d.next.onClick = [&d] { d.events.push({ResultAction::Continue}); };
  d.body.stageMenu.onChoose = [&d](std::size_t index) {
    d.body.selectedStage = index;
    d.events.push({ResultAction::Stage, index});
  };
}

ResultsPage::~ResultsPage() = default;

void ResultsPage::setLabels(ResultsLabels labels) {
  auto &d = *data_;
  d.events.take();
  setTitle(labels.title);
  d.modes.setModes(std::move(labels.modes));
  d.retry.setText(labels.retry);
  d.next.setText(labels.next);
  d.body.selectedStage = 0;
  d.body.stats.showTiming = false;
  d.body.labels = std::move(labels);
  d.body.refresh();
}

void ResultsPage::setDetail(ResultDetail detail) {
  elapsed_ = 0;
  data_->body.detail = std::move(detail);
  data_->body.refresh();
}

void ResultsPage::onDrawUnderlay(render::Canvas &canvas, float opacity) const {
  if (const auto *grade = data_->body.detail.grade) {
    grade->draw(canvas, gradeBounds(), elapsed_, opacity);
  }
}

bool ResultsPage::timingVisible() const { return data_->body.stats.showTiming; }

Rect ResultsPage::gradeBounds() const { return data_->body.grade; }

std::vector<ResultEvent> ResultsPage::takeEvents() {
  return data_->events.take();
}
} // namespace dnx::ui
