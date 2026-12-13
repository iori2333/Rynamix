#pragma once
#include "dnx/render/device.h"
#include "dnx/ui/collection.h"
#include <optional>

namespace dnx::ui {
enum class SelectionMode { Songs, Ranks };
enum class SelectionAction {
  Songs,
  Ranks,
  Decorations,
  Settings,
  Search,
  Sort,
  Filter,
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
struct SelectionItem {
  std::string title, subtitle{}, suffix{};
  bool enabled = true;
  std::optional<render::Color> color{};
  render::TextureView icon{};
};
struct SelectionList {
  std::string filter, count, empty;
  std::vector<SelectionItem> rows, filters, sorting;
  std::size_t selected = 0, filterIndex = 0, sortIndex = 0;
};
struct SelectionDetail {
  // Stable identity of a song or rank, independent of the chosen chart.
  std::size_t key = 0;
  std::string title, author, metadata;
  std::vector<SelectionItem> charts, options, replays, statistics;
  std::optional<std::size_t> chart;
  std::string start, optionsTitle, score, error;
  render::Color scoreColor;
  bool available = true;
};
struct SelectionIcons {
  render::TextureView songs, ranks, decorations, settings, sort, expand, play,
      replay;
};

class SelectionPage final : public Component {
public:
  explicit SelectionPage(SelectionMode mode);
  ~SelectionPage() override;
  void setIcons(const SelectionIcons &icons);
  void setList(SelectionList list);
  void select(std::size_t index, bool center = false);
  void setSubtitle(std::size_t index, std::string subtitle);
  std::pair<std::size_t, std::size_t> visibleRows() const;
  void setCover(std::size_t index, render::TextureView cover);
  void setDetail(SelectionDetail detail);
  void setSearch(std::string_view hint, std::string_view text);
  TextField &search();
  bool navigationContains(Point p) const;
  std::vector<SelectionEvent> takeEvents();
  void prepare(render::Device &, float seconds);
  void invalidateHeading();
  render::TextureView headingTexture() const;
  Rect badge() const;
  float scrollOffset() const;

private:
  struct Impl;
  std::unique_ptr<Impl> data_;
  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  bool hasContent() const override { return false; }
};
} // namespace dnx::ui
