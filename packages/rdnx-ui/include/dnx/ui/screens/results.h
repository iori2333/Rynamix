#pragma once
#include "dnx/ui/choices.h"
#include "dnx/ui/mode_summary.h"
#include <memory>

namespace dnx::ui {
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
  void setIcons(render::TextureView retry, render::TextureView next,
                render::TextureView stages);
  void setDetail(ResultDetail detail);
  Rect gradeBounds() const;
  std::vector<ResultEvent> takeEvents();

private:
  struct Impl;
  std::unique_ptr<Impl> data_;
};
} // namespace dnx::ui
