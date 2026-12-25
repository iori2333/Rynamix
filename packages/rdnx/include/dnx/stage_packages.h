#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include <dnx/app_state.h>
#include <dnx/ui/screens/packages.h>
#include <dnx/ui_assets.h>

namespace dnx {
class App;

class PackagesStage {
public:
  explicit PackagesStage(ui::Context &context) : context_(context) {}

  void enter(App &app, UiAssets &assets,
             ui::PackagesTab tab = ui::PackagesTab::Packages);
  void prepare(App &app, UiAssets &assets);
  void apply(App &app, AppState &state);
  void cancel(App &app, AppState &state);
  void invalidate() { dirty_ = true; }
  ui::Dialog &dialog() { return page_.dialog(); }
  ui::PackagesPage &page() { return page_; }

private:
  ui::Context &context_;
  ui::PackagesPage page_;
  ui::PackagesTab tab_ = ui::PackagesTab::Packages;
  std::string theme_;
  std::optional<Language> language_;
  std::vector<std::string> packageIds_;
  std::vector<std::string> standaloneIds_;
  std::vector<std::string> themeIds_;
  bool importing_ = false;
  bool dirty_ = true;
};
} // namespace dnx
