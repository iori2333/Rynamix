#include "dnx/ui/screens/results.h"
#include "screen_text.h"
#include <charconv>
#include <numeric>

namespace dnx::ui {
namespace {
using screen::line;
using screen::opacity;

class ModeLabels final : public Component {
public:
  ModeSummary modes;

private:
  SizeHint onMeasure(const Layout &, Extent) override { return {}; }
  void onDraw(render::Canvas &canvas, const Style &style) const override {
    const auto b = bounds();
    const auto font = style.titleFont(TextSize::Caption);
    const bool both =
        !modes.status.text.empty() &&
        std::ranges::any_of(modes.options, [](const HudLabel &item) {
          return !item.text.empty();
        });
    const float center = b.y + b.h / 2;
    const float shift = both ? (Style::size(TextSize::Caption) + 16) / 2 : 0;
    line(canvas, {b.x, center - shift}, modes.status.text, font,
         modes.status.color);
    float x = b.x;
    for (const auto &item : modes.options) {
      if (item.text.empty())
        continue;
      if (x != b.x)
        x += 18 + line(canvas, {x + 9, center + shift}, "/", font, style.muted);
      x += line(canvas, {x, center + shift}, item.text, font, item.color);
    }
  }
};

class ScorePanel final : public Component {
public:
  ResultsLabels labels;
  ResultDetail detail;
  Select stages{Align::Start};
  Rect grade;

  ScorePanel() {
    attach(stages);
    stages.setPopupWidth(483);
  }
  void refresh() { invalidate(); }

private:
  static constexpr float panelHeight = 495;
  Rect panel_;
  render::Font fittedName_, fittedScore_;

  static render::Font fit(const Layout &layout, render::FontView face,
                          std::string_view text, float limit, float size) {
    const auto width = layout.measureText({text, face}, size).width;
    if (!face.valid() || width <= limit)
      return {};
    return face.resized(std::max(1.f, size * limit / width));
  }

  SizeHint onMeasure(const Layout &layout, Extent e) override {
    const auto &style = layout.style;
    fittedName_ = fit(layout, style.font(TextSize::Display), labels.name,
                      e.width - 438, Style::size(TextSize::Display));
    fittedScore_ = fit(layout, style.titleFont(TextSize::Score), detail.score,
                       e.width - 930, Style::size(TextSize::Score) * 5 / 6);
    stages.measure(layout, e);
    return {e, {}};
  }
  void onArrange(const Layout &layout, Rect b) override {
    constexpr float heading = 60 + 12 + 24 + 18;
    const float top =
        b.y + (heading + b.h + layout.style.gap - panelHeight) / 2;
    const float width = (b.w - 36) / 2;
    panel_ = {b.x + width - 12, top, width + 48, panelHeight};
    grade = {b.x + (width - 48) / 2 - 270, top - 75, 540, 540};
    const float size = std::max(57.f, layout.style.minTouch);
    stages.arrange(layout, labels.stages.empty()
                               ? Rect{}
                               : Rect{panel_.x + panel_.w - 36 - size,
                                      top + 13.5f, size, size});
  }
  void onDraw(render::Canvas &canvas, const Style &style) const override {
    const auto b = bounds();
    const auto p = panel_;
    style.drawCard(canvas, p, style.resultPanel);
    const float dividerY = p.y + 369;
    canvas.fillRect({p.x + 48, dividerY, p.w - 96, 1},
                    opacity(style.divider, .78f));
    const auto primary = style.primary;
    const auto muted = style.muted;
    const auto caption = style.titleFont(TextSize::Caption);
    const auto count = style.titleFont(TextSize::Title);
    const auto name = fittedName_.view().valid()
                          ? fittedName_.view()
                          : style.font(TextSize::Display);
    line(canvas, {b.x, b.y + 30}, labels.name, name, primary);
    line(canvas, {b.x + 3, b.y + 84}, detail.subtitle,
         style.font(TextSize::Caption), muted);
    line(canvas, {b.x + b.w, b.y + 36}, labels.difficulty.text,
         style.titleFont(TextSize::Body), labels.difficulty.color, Align::End);
    line(canvas, {grade.x + grade.w / 2, p.y + 423}, detail.status.text,
         style.titleFont(detail.statusSize), detail.status.color,
         Align::Center);

    const float left = p.x + 48;
    line(canvas, {left, p.y + 39}, labels.score, caption, primary);
    const auto score = fittedScore_.view().valid()
                           ? fittedScore_.view()
                           : style.titleFont(TextSize::Score);
    const auto height = score.inkBounds(detail.score).h;
    canvas.fillRect({p.x, p.y + 117 - height / 2, 6, height}, style.accent);
    line(canvas, {left - 3, p.y + 117}, detail.score, score, primary);
    const std::array colors{style.gold, style.success, style.warning};
    for (std::size_t i = 0; i < detail.counts.size(); ++i) {
      const float x = left + i * (p.w - 66) / 3;
      line(canvas, {x, p.y + 240}, labels.judgments[i], caption, colors[i]);
      line(canvas, {x, p.y + 276}, detail.counts[i], count, primary);
    }
    const float comboCenter = std::midpoint(dividerY, p.y + p.h);
    line(canvas, {left, comboCenter}, labels.combo, caption, muted);
    const float comboX = p.x + 270;
    const float width =
        line(canvas, {comboX, comboCenter}, detail.combo, count, primary);
    line(canvas, {comboX + width + 18, comboCenter}, detail.total, caption,
         muted);
  }
};
} // namespace

struct ResultsPage::Impl {
  ScorePanel body;
  Row footer;
  ModeLabels modes;
  ActionButton retry{ActionButton::Kind::Secondary, {282, 93}};
  ActionButton next{ActionButton::Kind::Primary, {294, 93}};
  ActionQueue<ResultEvent> events;
};

ResultsPage::ResultsPage() : data_(std::make_unique<Impl>()) {
  auto &d = *data_;
  setBody(d.body);
  setFooter(d.footer);
  d.footer.add(d.modes, 1);
  d.footer.add(d.retry);
  d.footer.add(d.next);
  d.retry.onClick = [&d] { d.events.push({ResultAction::Retry}); };
  d.next.onClick = [&d] { d.events.push({ResultAction::Continue}); };
  d.body.stages.onChange = [&d](const std::string &key) {
    std::size_t index = 0;
    std::from_chars(key.data(), key.data() + key.size(), index);
    d.body.stages.setSelectedKey(key);
    d.events.push({ResultAction::Stage, index});
  };
}

ResultsPage::~ResultsPage() = default;

void ResultsPage::setLabels(ResultsLabels labels) {
  auto &d = *data_;
  d.events.take();
  setTitle(labels.title);
  d.modes.modes = std::move(labels.modes);
  d.retry.setText(labels.retry);
  d.next.setText(labels.next);
  std::vector<Option> options;
  for (std::size_t i = 0; i < labels.stages.size(); ++i)
    options.push_back({std::to_string(i), labels.stages[i]});
  d.body.stages.setOptions(options);
  d.body.stages.setSelectedKey("0");
  d.body.labels = std::move(labels);
  d.body.refresh();
}

void ResultsPage::setIcons(render::TextureView retry, render::TextureView next,
                           render::TextureView stages) {
  data_->retry.setIcon(retry);
  data_->next.setIcon(next);
  data_->body.stages.setIcon(stages, true);
}
void ResultsPage::setDetail(ResultDetail detail) {
  data_->body.detail = std::move(detail);
  data_->body.refresh();
}
Rect ResultsPage::gradeBounds() const { return data_->body.grade; }
std::vector<ResultEvent> ResultsPage::takeEvents() {
  return data_->events.take();
}
} // namespace dnx::ui
