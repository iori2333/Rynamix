#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>

#include <dnx/app.h>
#include <dnx/render.h>
#include <dnx/stage_settings.h>

namespace {
using dnx::TextId;
using dnx::Texts;

std::string rendererLabel(const std::string &driver, Texts tr) {
  if (driver == "auto") {
    return tr(TextId::Automatic);
  }

  if (driver == "direct3d") {
    return tr(TextId::RendererDirect3D);
  }

  if (driver == "direct3d11") {
    return tr(TextId::RendererDirect3D11);
  }

  if (driver == "direct3d12") {
    return tr(TextId::RendererDirect3D12);
  }

  if (driver == "gpu") {
    return tr(TextId::RendererSDLGPU);
  }

  if (driver == "metal") {
    return tr(TextId::RendererMetal);
  }

  if (driver == "opengl") {
    return tr(TextId::RendererOpenGL);
  }

  if (driver == "opengles2") {
    return tr(TextId::RendererOpenGLES2);
  }

  if (driver == "software") {
    return tr(TextId::SoftwareRenderer);
  }

  if (driver == "vulkan") {
    return tr(TextId::RendererVulkan);
  }

  return driver;
}

using dnx::ui::Level;
using dnx::ui::Setting;
using dnx::ui::ToggleSetting;

constexpr std::string_view importThemeOptionKey = "\x01import-theme";

dnx::ui::SettingsLabels labelsFor(const dnx::AppState &state) {
  using namespace dnx;
  const auto tr = state.settings.texts();
  ui::SettingsLabels labels;
  labels.title = tr(TextId::Settings);
  labels.display = tr(TextId::Display);
  labels.audio = tr(TextId::AudioAndChart);
  labels.debug = tr(TextId::Debug);
  labels.tutorial = tr(TextId::Tutorial);
  labels.advancedTutorial = tr(TextId::AdvancedTutorial);
  labels.reset = tr(TextId::ResetSettings);
  labels.exit = tr(TextId::ExitGame);
  labels.version = tr.format(TextId::Version, RDNX_VERSION);
  auto &c = labels.choices;
  auto &language = c[Setting::Language];
  language.label = tr(TextId::LanguageLabel);

  for (auto lang : languages) {
    language.options.push_back(
        {std::string(languageTag(lang)), languageName(lang)});
  }

  auto &frame = c[Setting::FrameRate];
  frame.label = tr(TextId::FrameRate);
  constexpr std::array rates{TextId::Unlimited, TextId::FrameRate120,
                             TextId::FrameRate60, TextId::VSync};

  for (std::size_t i = 0; i < frameModes.size(); ++i) {
    frame.options.push_back(
        {std::string(frameModeName(frameModes[i])), tr(rates[i])});
  }

  auto &t = labels.toggles;
  t[ToggleSetting::Indicator] = tr(TextId::ApFcIndicator);
  t[ToggleSetting::Chord] = tr(TextId::ChordHighlight);
  t[ToggleSetting::Chain] = tr(TextId::ChainPattern);
  t[ToggleSetting::Guides] = tr(TextId::MeasureGuides);
  t[ToggleSetting::DebugHud] = tr(TextId::DebugHud);
  c[Setting::Effects] = {tr(TextId::ColorfulEffects),
                         {{"more", tr(TextId::EffectsMore)},
                          {"less", tr(TextId::EffectsLess)},
                          {"off", tr(TextId::Disabled)}}};
  auto &theme = c[Setting::Theme];
  theme.label = tr(TextId::Theme);
  theme.options.push_back(
      {std::string(importThemeOptionKey), tr(TextId::ImportTheme), true, true});

  for (const auto &entry : state.themes.entries) {
    theme.options.push_back(
        {entry.id,
         entry.id == defaultThemeId ? tr(TextId::DefaultTheme) : entry.name,
         true, false, entry.id != defaultThemeId});
  }

  auto &backend = c[Setting::Renderer];
  backend = {tr(TextId::RendererBackend), {{"auto", tr(TextId::Automatic)}}};

  for (const auto &driver : Renderer::availableDrivers()) {
    backend.options.push_back({driver, rendererLabel(driver, tr)});
  }

  const auto current = rendererLabel(state.render.driverName(), tr);
  labels.automatic = tr.format(TextId::AutomaticBackend, current);
  labels.backendHint = tr.format(TextId::BackendRestartHint, current);
  labels.levels[Level::Background] = tr(TextId::BackgroundOpacity);
  labels.levels[Level::Master] = tr(TextId::MasterVolume);
  labels.levels[Level::Music] = tr(TextId::BgmVolume);
  labels.levels[Level::Sound] = tr(TextId::EffectsVolume);
  labels.levels[Level::Speed] = tr(TextId::ScrollSpeed);
  return labels;
}

dnx::ui::SettingsView viewOf(const dnx::ViewerSettings &s,
                             std::string_view fps) {
  using namespace dnx;
  ui::SettingsView view;
  auto &choices = view.choices;
  choices[Setting::Language] = languageTag(s.language);
  choices[Setting::FrameRate] = frameModeName(s.frameMode);
  choices[Setting::Effects] = s.particleDetail == ParticleDetail::More ? "more"
                              : s.particleDetail == ParticleDetail::Less
                                  ? "less"
                                  : "off";
  choices[Setting::Theme] = s.gameplayTheme;
  choices[Setting::Renderer] = s.rendererBackend;
  auto &toggles = view.toggles;
  toggles[ToggleSetting::Indicator] = s.apFcIndicator;
  toggles[ToggleSetting::Chord] = s.chordHighlight;
  toggles[ToggleSetting::Chain] = s.chainCenterPattern;
  toggles[ToggleSetting::Guides] = s.showMeasureGuides;
  toggles[ToggleSetting::DebugHud] = s.debugHud;
  view.automaticRenderer = s.rendererBackend == "auto";
  view.levels[Level::Background] = s.gameplayBackgroundTransparency;
  view.levels[Level::Master] = s.volume;
  view.levels[Level::Music] = s.bgmVolume;
  view.levels[Level::Sound] = s.hitSoundVolume;
  view.levels[Level::Speed] = s.scrollSpeed;
  view.fps = fps;
  return view;
}

void choose(dnx::App &app, dnx::AppState &state,
            const dnx::ui::ChooseSetting &action) {
  using namespace dnx;
  auto &s = state.settings;
  const auto &key = action.key;

  if (action.field == Setting::Theme && key == importThemeOptionKey) {
    app.openThemeImport();
    return;
  }
  if (viewOf(s, {}).choices[action.field] == key) {
    return;
  }

  switch (action.field) {
  case Setting::Language:
    s.language = parseLanguage(key);
    break;
  case Setting::FrameRate:
    app.setFrameMode(parseFrameMode(key));
    return;
  case Setting::Effects:
    s.particleDetail = key == "more"   ? ParticleDetail::More
                       : key == "less" ? ParticleDetail::Less
                                       : ParticleDetail::Off;
    break;
  case Setting::Theme:
    s.gameplayTheme = state.themes.selected(key).id;
    break;
  case Setting::Renderer:
    s.rendererBackend = key;
    break;
  case Setting::Count:
    return;
  }

  app.saveSettings();
}

void setToggle(dnx::App &app, dnx::AppState &state, dnx::ui::SetToggle action) {
  using namespace dnx;
  auto &s = state.settings;
  if (viewOf(s, {}).toggles[action.field] == action.value) {
    return;
  }

  switch (action.field) {
  case ToggleSetting::Indicator:
    s.apFcIndicator = action.value;
    break;
  case ToggleSetting::Chord:
    s.chordHighlight = action.value;
    break;
  case ToggleSetting::Chain:
    s.chainCenterPattern = action.value;
    break;
  case ToggleSetting::Guides:
    s.showMeasureGuides = action.value;
    break;
  case ToggleSetting::DebugHud:
    s.debugHud = action.value;
    app.applySettings(true);
    return;
  case ToggleSetting::Count:
    return;
  }

  app.saveSettings();
}

void editLevel(dnx::App &app, dnx::AppState &state, dnx::ui::EditLevel action) {
  using namespace dnx;
  auto &s = state.settings;
  auto [value, phase] = action.edit;
  const bool commit = phase == ui::EditPhase::Commit;

  if (phase == ui::EditPhase::Cancel) {
    app.applySettings(false);
    return;
  }

  switch (action.field) {
  case Level::Master:
    state.audio.setVolume(value);
    if (commit) {
      s.volume = value;
    }
    break;
  case Level::Music:
    state.audio.setBgmVolume(value);
    if (commit) {
      s.bgmVolume = value;
    }
    break;
  case Level::Sound:
    state.audio.setEffectsVolume(value);
    if (commit) {
      s.hitSoundVolume = value;
    }
    break;
  case Level::Background:
    if (commit) {
      s.gameplayBackgroundTransparency = value;
    }
    break;
  case Level::Speed:
    if (commit) {
      s.scrollSpeed = value;
    }
    break;
  case Level::Count:
    return;
  }

  if (commit) {
    app.saveSettings();
  }
}
} // namespace
namespace dnx {
void SettingsStage::apply(App &app, AppState &state) {
  for (const auto &action : page_.takeActions()) {
    if (auto choice = std::get_if<ui::ChooseSetting>(&action)) {
      choose(app, state, *choice);
    } else if (auto toggle = std::get_if<ui::SetToggle>(&action)) {
      setToggle(app, state, *toggle);
    } else if (auto level = std::get_if<ui::EditLevel>(&action)) {
      editLevel(app, state, *level);
    } else if (auto remove = std::get_if<ui::RemoveTheme>(&action)) {
      app.requestDeleteTheme(remove->id);
    } else {
      switch (std::get<ui::SettingsCommand>(action)) {
      case ui::SettingsCommand::Close:
        app.closeSettings();
        return;
      case ui::SettingsCommand::Tutorial:
        app.startTutorial(TutorialKind::Basic);
        return;
      case ui::SettingsCommand::AdvancedTutorial:
        app.startTutorial(TutorialKind::Advanced);
        return;
      case ui::SettingsCommand::Reset:
        app.requestResetSettings();
        break;
      case ui::SettingsCommand::Exit:
        app.requestExitToStartup();
        break;
      }
    }
  }
}

void SettingsStage::prepare(App &app, UiAssets &assets) {
  auto &state = app.state();
  auto &s = state.settings;
  if (theme_ != s.gameplayTheme ||
      !context_.style().font(ui::TextSize::Body).valid()) {
    context_.setStyle(assets.menuStyle());
    theme_ = s.gameplayTheme;
  }
  const bool themesChanged =
      themeIds_.size() != state.themes.entries.size() ||
      !std::ranges::equal(themeIds_, state.themes.entries, {}, {}, &Theme::id);
  if (language_ != s.language || themesChanged) {
    page_.setLabels(labelsFor(state));
    language_ = s.language;
    themeIds_.clear();
    themeIds_.reserve(state.themes.entries.size());
    for (const auto &entry : state.themes.entries) {
      themeIds_.push_back(entry.id);
    }
    fpsValue_ = -1;
    viewValid_ = false;
  }
  const auto fps = int(std::round(app.fps()));
  if (fpsValue_ != fps) {
    fps_ = s.texts().format(TextId::FrameRateValue, app.fps());
    fpsValue_ = fps;
  }
  auto view = viewOf(s, fps_);
  view.tutorialAvailable = app.tutorialAvailable(TutorialKind::Basic);
  view.advancedTutorialAvailable =
      app.tutorialAvailable(TutorialKind::Advanced);
  bool changed = !viewValid_;

  if (!changed) {
    for (std::size_t i = 0; i < choices_.size(); ++i) {
      if (choices_[i] != view.choices.values[i]) {
        changed = true;
        break;
      }
    }
  }

  if (!changed) {
    for (std::size_t i = 0; i < toggles_.size(); ++i) {
      if (toggles_[i] != view.toggles.values[i]) {
        changed = true;
        break;
      }
    }
  }

  if (!changed) {
    for (std::size_t i = 0; i < levels_.size(); ++i) {
      if (levels_[i] != view.levels.values[i]) {
        changed = true;
        break;
      }
    }
  }

  changed |= automaticRenderer_ != view.automaticRenderer ||
             tutorialAvailable_ != view.tutorialAvailable ||
             advancedTutorialAvailable_ != view.advancedTutorialAvailable ||
             fpsText_ != view.fps;
  if (!changed) {
    return;
  }

  for (std::size_t i = 0; i < choices_.size(); ++i) {
    choices_[i] = view.choices.values[i];
  }

  for (std::size_t i = 0; i < toggles_.size(); ++i) {
    toggles_[i] = view.toggles.values[i];
  }

  for (std::size_t i = 0; i < levels_.size(); ++i) {
    levels_[i] = view.levels.values[i];
  }

  automaticRenderer_ = view.automaticRenderer;
  tutorialAvailable_ = view.tutorialAvailable;
  advancedTutorialAvailable_ = view.advancedTutorialAvailable;
  fpsText_ = view.fps;
  viewValid_ = true;
  page_.update(view);
}

void SettingsStage::enter(App &app, UiAssets &assets) {
  context_.mount(page_);
  theme_.clear();
  language_.reset();
  themeIds_.clear();
  viewValid_ = false;
  prepare(app, assets);
}

void SettingsStage::cancel(App &app, AppState &state) {
  context_.cancel();
  context_.closePopup();
  context_.hover({-1, -1});
  apply(app, state);
}
} // namespace dnx
