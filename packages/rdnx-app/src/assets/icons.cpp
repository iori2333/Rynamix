#include "dnx/icons.h"
#include "dnx/theme.h"
#include <bit>

namespace dnx::ui {
const render::Texture &IconCache::get(Icon icon, int pixels) {
  static constexpr std::array keys{
      "icons.settings",   "icons.close",     "icons.back",
      "icons.forward",    "icons.retry",     "icons.replay",
      "icons.play",       "icons.pause",     "icons.sort",
      "icons.narrow",     "icons.mirror",    "icons.character",
      "icons.bleed",      "icons.accel",     "icons.auto",
      "icons.background", "icons.chevronUp", "icons.chevronDown",
      "icons.rank",       "icons.songs"};
  static_assert(keys.size() == static_cast<std::size_t>(Icon::Count));
  const auto index = static_cast<std::size_t>(icon);
  const int size =
      static_cast<int>(std::bit_ceil(static_cast<unsigned>(pixels)));
  auto &sizes = textures_.at(index);
  if (auto it = sizes.find(size); it != sizes.end())
    return it->second;

  auto texture = theme_.load(keys[index], [&](const ResourceId &file) {
    return device_.upload(
        render::Image::svg(resources().read(file), {size, size}));
  });
  return sizes.emplace(size, std::move(texture)).first->second;
}
} // namespace dnx::ui
