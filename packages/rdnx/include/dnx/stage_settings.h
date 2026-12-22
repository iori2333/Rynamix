#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include <dnx/text.h>
#include <dnx/ui/screens/settings.h>

namespace dnx {
class App;
class UiAssets;
struct AppState;

class SettingsStage {
public:
  explicit SettingsStage(ui::Context &context) : context_(context) {}
  void enter(App &, UiAssets &);
  void cancel(App &, AppState &);
  void apply(App &, AppState &);
  void prepare(App &, UiAssets &);
  ui::Dialog &dialog() { return page_.dialog(); }

private:
  ui::SettingsPage page_;
  ui::Context &context_;
  std::optional<Language> language_;
  std::string theme_, fps_;
  std::vector<std::string> themeIds_;
  int fpsValue_ = -1;
  std::array<std::string, static_cast<std::size_t>(ui::Setting::Count)>
      choices_;
  std::array<bool, static_cast<std::size_t>(ui::ToggleSetting::Count)>
      toggles_{};
  std::array<float, static_cast<std::size_t>(ui::Level::Count)> levels_{};
  std::string fpsText_;
  bool automaticRenderer_ = false;
  bool tutorialAvailable_ = false;
  bool advancedTutorialAvailable_ = false;
  bool viewValid_ = false;
};
} // namespace dnx
