#pragma once

#include <optional>

#include <dnx/render/device.h>
#include <dnx/ui/list_item.h>

namespace dnx::ui {
class DecorationView;
class Dialog;
class GradeBadge;
enum class SelectionMode { Songs, Ranks };

enum class SelectionAction {
  Songs,
  Ranks,
  Decorations,
  Settings,
  Search,
  Sort,
  Filter,
  Import,
  Remove,
  RemoveItem,
  Select,
  Difficulty,
  Stage,
  Option,
  Replay,
  Play
};

struct SelectionEvent {
  SelectionAction action;
  std::size_t index = 0;
};

struct SelectionList {
  std::string filter, count, empty;
  std::vector<ListItemData> rows, filters, sorting;
  // Optional action placed at the top of the filter menu.
  std::string importLabel;
  std::size_t selected = 0, filterIndex = 0, sortIndex = 0;
};

struct ScoreStatistic {
  std::string label, value;
  render::Color color;
};

struct ReplayEntry {
  render::TextureView icon;
  render::Color scoreColor;
  std::string score, timestamp, judge;
  render::Color judgeColor;
};

struct SelectionDetail {
  // Stable identity of a song or rank, independent of the chosen chart.
  std::size_t key = 0;
  std::string title, author, metadata;
  std::vector<ListItemData> charts, options;
  std::string replayTitle, replayEmpty;
  std::vector<ReplayEntry> replays;
  std::vector<ScoreStatistic> statistics;
  std::optional<std::size_t> chart;
  std::string start, optionsTitle, score, error;
  render::Color scoreColor;
  bool available = true;
  const GradeBadge *grade = nullptr;
};

class SelectionPage final : public Component {
public:
  explicit SelectionPage(SelectionMode mode);
  ~SelectionPage() override;
  void setList(SelectionList list);
  void select(std::size_t index, bool center = false);
  void setSubtitle(std::size_t index, std::string subtitle);
  std::pair<std::size_t, std::size_t> visibleRows() const;
  void setDetail(SelectionDetail detail);
  void setSearch(std::string_view hint, std::string_view text);
  TextField &search();
  Dialog &dialog();
  bool navigationContains(Point p) const;
  std::vector<SelectionEvent> takeEvents();
  void prepare(render::Device &, float seconds);
  void invalidateHeading();
  DecorationView &decoration();
  float scrollOffset() const;

private:
  void onDrawOverlay(render::Canvas &, float opacity) const override;
  void dismissMenu();
  struct Impl;
  std::unique_ptr<Impl> data_;
  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  bool hasContent() const override { return false; }
};
} // namespace dnx::ui
