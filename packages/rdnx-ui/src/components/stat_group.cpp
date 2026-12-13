#include <dnx/ui/stat_group.h>
#include <dnx/ui/typography.h>

namespace dnx::ui {
void StatGroup::draw(render::Canvas &canvas, const Style &style, Point origin,
                     float width, std::span<const Stat> columns) const {
  if (columns.empty()) {
    return;
  }
  const auto label = style.titleFont(TextSize::Caption);
  const auto value = style.titleFont(valueSize);
  const float labelY = origin.y - rowSpacing / 2;
  const float valueY = origin.y + rowSpacing / 2;
  for (std::size_t i = 0; i < columns.size(); ++i) {
    const auto &stat = columns[i];
    const float x = origin.x + i * width / columns.size();
    drawLine(canvas, {x, labelY}, stat.label, label, stat.labelColor);
    drawLine(canvas, {x, valueY}, stat.value, value, stat.valueColor);
  }
}
} // namespace dnx::ui
