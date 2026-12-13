#pragma once

#include <optional>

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

private:
  ui::SettingsPage page_;
  ui::Context &context_;
  std::optional<Language> language_;
  std::string theme_, fps_;
  int fpsValue_ = -1;
};
} // namespace dnx
