#pragma once

#include <array>
#include <variant>

#include <dnx/ui/choices.h>
#include <dnx/ui/dialog.h>

namespace dnx::ui {
// Keys and translated strings only. The app maps these to its own settings.
enum class Setting { Language, FrameRate, Effects, Renderer, Count };

enum class ToggleSetting { Indicator, Chord, Chain, Guides, DebugHud, Count };

enum class Level { Background, Master, Music, Sound, Speed, Offset, Count };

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
      exit, backendHint, automatic, version, contentLabel, manageContent,
      calibrationLabel, calibrateAudio;
  Fields<Setting, ChoiceText> choices;
  Fields<ToggleSetting, std::string> toggles;
  Fields<Level, std::string> levels;
};

struct SettingsView {
  Fields<Setting, std::string_view> choices;
  Fields<ToggleSetting, bool> toggles;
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

struct SetToggle {
  ToggleSetting field;
  bool value;
};

struct EditLevel {
  Level field;
  Edit edit;
};

enum class SettingsCommand {
  Close,
  ManageContent,
  CalibrateAudio,
  Tutorial,
  AdvancedTutorial,
  Reset,
  Exit
};
using SettingsAction =
    std::variant<ChooseSetting, SetToggle, EditLevel, SettingsCommand>;

class SettingsPage final : public Page {
public:
  SettingsPage();
  void setLabels(const SettingsLabels &);
  void update(const SettingsView &);
  auto takeActions() { return actions_.take(); }
  Dialog &dialog() { return dialog_; }

private:
  class SettingRow final : public Component {
  public:
    SettingRow();
    void setLabel(std::string_view text) { label_.setText(text); }
    void setControl(Component &control);

  private:
    SizeHint onMeasure(const Layout &, Extent) override;
    void onArrange(const Layout &, Rect) override;
    void onDraw(render::Canvas &, const Style &) const override;
    MarqueeLabel label_{TextSize::Body, Align::Start};
    Component *control_ = nullptr;
    float split_ = 0;
  };

  void onDraw(render::Canvas &, const Style &) const override;
  void addChoice(Setting);
  void addToggle(ToggleSetting);
  void addLevel(Level, Slider &);
  void addMenu(Setting, Select &);
  ActionQueue<SettingsAction> actions_;
  ScrollView form_;
  Row footer_{Justify::Between};
  Row tutorials_, footerActions_;
  IconButton close_{IconId::Close};
  Button tutorial_, advancedTutorial_, reset_, exit_;
  SettingRow contentRow_, calibrationRow_;
  Button manageContent_{Align::Start}, calibrateAudio_{Align::Start};
  Label display_, audio_, debug_, fps_{TextSize::Caption, Align::End},
      hint_{TextSize::Caption, Align::End};
  Fields<Setting, SettingRow> choiceRows_;
  Fields<ToggleSetting, Toggle> toggles_;
  Fields<Level, SettingRow> levelRows_;
  std::array<ChoiceGroup, static_cast<std::size_t>(Setting::Renderer)> groups_;
  Slider background_, master_, music_, sound_, speed_{.2f, 3.f},
      offset_{-300.f, 300.f, 1.f};
  Fields<Level, Slider *> sliders_;
  Select renderer_{Align::Start};
  Dialog dialog_;
  std::string automatic_, version_;
};
} // namespace dnx::ui
