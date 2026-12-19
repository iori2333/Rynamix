#pragma once

#include <memory>

#include <dnx/ui/layout.h>

namespace dnx::ui {
// Full-screen modal. Only an explicit button release resolves it.
class Dialog final : public Component {
public:
  enum class Choice { Primary, Secondary };
  Dialog();
  ~Dialog() override;
  void show(std::string_view title, std::string_view message,
            std::string_view primary, std::string_view secondary,
            bool primaryEnabled = true);
  // Shows a single-button notification.
  void showNotice(std::string_view title, std::string_view message,
                  std::string_view primary);
  // Shows a non-dismissible modal status message (e.g. while importing).
  void showStatus(std::string_view title, std::string_view message);
  void close();
  bool open() const { return open_; }
  std::optional<Choice> takeChoice();

private:
  class Actions;
  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  void onDraw(render::Canvas &, const Style &) const override;
  bool acceptsPoint(Point) const override { return open_; }
  bool hasContent() const override { return open_; }
  bool isTopLayer() const override { return open_; }
  void present(std::string_view title, std::string_view message,
               std::string_view primary, std::string_view secondary,
               bool primaryEnabled, bool single);
  Column content_;
  Label title_{TextSize::Heading}, message_{TextSize::Body};
  ScrollView body_;
  std::unique_ptr<Actions> actions_;
  bool open_ = false;
  std::optional<Choice> choice_;
  Rect panel_{};
};
} // namespace dnx::ui
