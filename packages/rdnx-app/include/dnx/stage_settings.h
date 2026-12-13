#pragma once
#include "dnx/text.h"
#include "dnx/ui/screens/settings.h"
#include <optional>

namespace dnx {
class App;
class Interface;
class SettingsStage {
public:
  explicit SettingsStage(ui::Context &context) : context_(context) {}
  void enter(App &, Interface &);
  void cancel(App &);
  void invalidateScale() { scale_ = 0; }
  void apply(App &);
  void prepare(App &, Interface &);

private:
  ui::SettingsPage page_;
  ui::Context &context_;
  std::optional<Language> language_;
  std::string theme_, fps_;
  float scale_ = 0;
  int fpsValue_ = -1;
};
} // namespace dnx
