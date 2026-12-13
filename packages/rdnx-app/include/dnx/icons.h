#pragma once
#include "dnx/render/device.h"
#include <array>
#include <unordered_map>

namespace dnx {
struct Theme;
namespace ui {
enum class Icon {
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
  Count
};

class IconCache {
public:
  IconCache(render::Device &device, const Theme &theme)
      : device_(device), theme_(theme) {}
  const render::Texture &get(Icon icon, int pixels);

private:
  render::Device &device_;
  const Theme &theme_;
  std::array<std::unordered_map<int, render::Texture>,
             static_cast<std::size_t>(Icon::Count)>
      textures_;
};
} // namespace ui
} // namespace dnx
