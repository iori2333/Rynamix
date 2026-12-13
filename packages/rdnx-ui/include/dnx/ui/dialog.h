#pragma once

#include <dnx/ui/layout.h>

namespace dnx::ui {
// Full-screen modal. Only an explicit button release resolves it.
class Dialog final : public Component {
public:
  enum class Choice { Primary, Secondary };
  Dialog();
  void show(std::string_view title, std::string_view message,
            std::string_view primary, std::string_view secondary,
            bool primaryEnabled = true);
  bool open() const { return open_; }
  std::optional<Choice> takeChoice();

private:
  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  void onDraw(render::Canvas &, const Style &) const override;
  bool acceptsPoint(Point) const override { return open_; }
  bool hasContent() const override { return open_; }
  Column content_;
  Label title_{TextSize::Heading}, message_{TextSize::Body};
  ScrollView body_;
  Row actions_{Justify::Equal};
  Button primary_, secondary_;
  bool open_ = false;
  std::optional<Choice> choice_;
  Rect panel_{};
};
} // namespace dnx::ui
