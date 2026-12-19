#pragma once

#include <array>
#include <variant>

#include <dnx/ui/choices.h>
#include <dnx/ui/dialog.h>

namespace dnx::ui {
// Keys and translated strings only. The app maps these to its own settings.
enum class Setting {
  Language,
  FrameRate,
  Indicator,
  Effects,
  Chord,
  Chain,
  Guides,
  DebugHud,
  Theme,
  Renderer,
  Count
};

enum class Level { Background, Master, Music, Sound, Speed, Count };

template <typename Key, typename Value> struct Fields {
  Value &operator[](Key k) { return values[static_cast<std::size_t>(k)]; }

  const Value &operator[](Key k) const {
    return values[static_cast<std::size_t>(k)];
  }

  std::array<Value, static_cast<std::size_t>(Key::Count)> values;
};

struct ChoiceText {
  std::string label;
  std::vector<Option> options;
};

struct SettingsLabels {
  std::string title, display, audio, debug, tutorial, advancedTutorial, reset,
      backendHint, automatic, version;
  Fields<Setting, ChoiceText> choices;
  Fields<Level, std::string> levels;
};

struct SettingsView {
  Fields<Setting, std::string_view> choices;
  Fields<Level, float> levels;
  std::string_view fps;
  bool automaticRenderer = false;
  bool tutorialAvailable = true;
  bool advancedTutorialAvailable = true;
};

struct ChooseSetting {
  Setting field;
  std::string key;
};

struct EditLevel {
  Level field;
  Edit edit;
};

struct RemoveTheme {
  std::string id;
};

enum class SettingsCommand { Close, Tutorial, AdvancedTutorial, Reset };
using SettingsAction =
    std::variant<ChooseSetting, EditLevel, RemoveTheme, SettingsCommand>;

class SettingsPage final : public Page {
public:
  SettingsPage();
  void setLabels(const SettingsLabels &);
  void update(const SettingsView &);
  auto takeActions() { return actions_.take(); }
  Dialog &dialog() { return dialog_; }

private:
  void onDraw(render::Canvas &, const Style &) const override;
  void addChoice(Setting);
  void addLevel(Level, Slider &);
  void addMenu(Setting, Select &);
  ActionQueue<SettingsAction> actions_;
  ScrollView form_;
  Row footer_{Justify::Between};
  Row tutorials_;
  IconButton close_{IconId::Close};
  Button tutorial_, advancedTutorial_, reset_;
  Label display_, audio_, debug_, fps_{TextSize::Caption},
      hint_{TextSize::Caption};
  Fields<Setting, Label> choiceLabels_;
  Fields<Level, Label> levelLabels_;
  std::array<ChoiceGroup, static_cast<std::size_t>(Setting::Theme)> groups_;
  Slider background_, master_, music_, sound_, speed_{.2f, 3.f};
  Fields<Level, Slider *> sliders_;
  Select theme_{Align::Start}, renderer_{Align::Start};
  Dialog dialog_;
  std::string automatic_, version_;
};
} // namespace dnx::ui
