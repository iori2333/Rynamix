#pragma once

#include <memory>

#include <dnx/ui/layout.h>
#include <dnx/ui/mode_summary.h>

namespace dnx::ui {
class GradeBadge;

struct ResultsLabels {
  std::string title, name, score, combo, retry, next;
  std::array<std::string, 3> judgments;
  HudLabel difficulty;
  ModeSummary modes;
  std::vector<std::string> stages;
};

struct ResultDetail {
  std::string subtitle, score, combo, total;
  std::array<std::string, 3> counts;
  HudLabel status;
  const GradeBadge *grade = nullptr;
  TextSize statusSize = TextSize::Heading;
};

enum class ResultAction { Retry, Continue, Stage };

struct ResultEvent {
  ResultAction action;
  std::size_t index = 0;
};

class ResultsPage final : public Page {
public:
  ResultsPage();
  ~ResultsPage() override;
  void setLabels(ResultsLabels labels);
  void setDetail(ResultDetail detail);
  void advance(double seconds) { elapsed_ += seconds; }
  Rect gradeBounds() const;
  std::vector<ResultEvent> takeEvents();

private:
  void onDrawUnderlay(render::Canvas &, float opacity) const override;
  double elapsed_ = 0;
  struct Impl;
  std::unique_ptr<Impl> data_;
};
} // namespace dnx::ui
