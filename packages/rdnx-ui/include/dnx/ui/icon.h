#pragma once

#include <unordered_map>

#include <dnx/render/device.h>
#include <dnx/task.h>
#include <dnx/ui/component.h>

namespace dnx::ui {
enum class IconId {
  Settings,
  Close,
  Back,
  Forward,
  Retry,
  Replay,
  Play,
  Pause,
  Sort,
  Narrow,
  Mirror,
  Character,
  Bleed,
  Accel,
  Auto,
  Background,
  ChevronUp,
  ChevronDown,
  Rank,
  Songs,
  None
};

// One cache per theme and device. The application supplies SVG data only.
class IconCache {
public:
  explicit IconCache(render::Device &device) : device_(device) {}
  void invalidate();
  void warm(render::Viewport viewport, float side);
  void set(IconId id, std::vector<std::uint8_t> svg);
  const render::Texture &get(IconId id, float side, render::Viewport viewport);

private:
  struct Source {
    std::vector<std::uint8_t> svg;
    std::unordered_map<int, render::Texture> sizes;
  };

  render::Device &device_;
  Task<render::Image> raster_;
  std::size_t next_ = 0;
  int pendingSize_ = 0;
  std::array<Source, static_cast<std::size_t>(IconId::None)> sources_;
};

class Icon final : public Component {
public:
  explicit Icon(IconId id, float size = 48) : id_(id), size_(size) {}
  void setIcon(IconId id);
  void setSize(float size);
  void setTint(render::Color tint);
  static void draw(render::Canvas &, const Style &, IconId, Rect,
                   render::Color);

private:
  SizeHint onMeasure(const Layout &, Extent) override;
  void onDraw(render::Canvas &, const Style &) const override;
  IconId id_;
  float size_;
  render::Color tint_{};
};
} // namespace dnx::ui
