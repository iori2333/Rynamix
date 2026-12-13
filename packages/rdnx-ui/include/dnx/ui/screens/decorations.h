#pragma once
#include "dnx/ui/layout.h"
#include <array>
#include <memory>
#include <optional>
#include <string>

namespace dnx::ui {
struct DecorationGroup {
  std::string title;
  std::vector<std::string> names;
  // Zero denotes the empty choice. Real entries start at one.
  std::size_t selected = 0;
};
struct DecorationLabels {
  std::string title, preview, effects, empty;
  std::array<std::string, 4> attributes;
  std::vector<DecorationGroup> groups;
};
struct DecorationItem {
  std::size_t group, item;
  bool operator==(const DecorationItem &) const = default;
};
struct DecorationEvent {
  enum class Action { Close, Select };
  Action action;
  DecorationItem choice{};
};

class DecorationsPage final : public Page {
public:
  DecorationsPage();
  ~DecorationsPage() override;
  void setContent(DecorationLabels labels);
  void setIcons(render::TextureView close, render::TextureView up,
                render::TextureView down);
  void setEffects(std::array<int, 4> effects);
  std::span<const DecorationItem> visibleItems() const;
  void setThumbnail(DecorationItem key, render::TextureView image);
  Rect previewBounds() const;
  void drawPreview(render::Canvas &canvas, float opacity,
                   const std::function<void()> &paint) const;
  std::vector<DecorationEvent> takeEvents();

private:
  struct Impl;
  std::unique_ptr<Impl> data_;
};
} // namespace dnx::ui
