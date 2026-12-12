#include "dnx/stage_settings.h"
#include "dnx/app.h"
#include "dnx/render.h"
#include "dnx/window.h"
#include <array>
#include <cmath>
#include <format>
#include <string>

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
dnx::ui::SettingsLabels labelsFor(const dnx::AppState &state) {
  using namespace dnx;
  const auto tr = state.settings.texts();
  ui::SettingsLabels labels;
  labels.title = tr(TextId::Settings);
  labels.display = tr(TextId::Display);
  labels.audio = tr(TextId::AudioAndChart);
  labels.tutorial = tr(TextId::Tutorial);
  labels.reset = tr(TextId::ResetSettings);
  auto &c = labels.choices;
  auto &language = c[Setting::Language];
  language.label = tr(TextId::LanguageLabel);
  for (auto lang : languages)
    language.options.push_back(
        {std::string(languageTag(lang)), languageName(lang)});
  auto &frame = c[Setting::FrameRate];
  frame.label = tr(TextId::FrameRate);
  constexpr std::array rates{TextId::Unlimited, TextId::FrameRate120,
                             TextId::FrameRate60, TextId::VSync};
  for (std::size_t i = 0; i < frameModes.size(); ++i)
    frame.options.push_back(
        {std::string(frameModeName(frameModes[i])), tr(rates[i])});
  const auto toggle = [&](TextId label) {
    return ui::ChoiceText{
        tr(label),
        {{"on", tr(TextId::Enabled)}, {"off", tr(TextId::Disabled)}}};
  };
  c[Setting::Indicator] = toggle(TextId::ApFcIndicator);
  c[Setting::Chord] = toggle(TextId::ChordHighlight);
  c[Setting::Chain] = toggle(TextId::ChainPattern);
  c[Setting::Guides] = toggle(TextId::MeasureGuides);
  c[Setting::Effects] = {tr(TextId::ColorfulEffects),
                         {{"more", tr(TextId::EffectsMore)},
                          {"less", tr(TextId::EffectsLess)},
                          {"off", tr(TextId::Disabled)}}};
  auto &theme = c[Setting::Theme];
  theme.label = tr(TextId::Theme);
  for (const auto &entry : state.themes.entries)
    theme.options.push_back({entry.id, entry.id == defaultThemeId
                                           ? tr(TextId::DefaultTheme)
                                           : entry.name});
  auto &backend = c[Setting::Renderer];
  backend = {tr(TextId::RendererBackend), {{"auto", tr(TextId::Automatic)}}};
  for (const auto &driver : Renderer::availableDrivers())
    backend.options.push_back({driver, rendererLabel(driver, tr)});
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
  choices[Setting::Indicator] = s.apFcIndicator ? "on" : "off";
  choices[Setting::Effects] = s.particleDetail == ParticleDetail::More ? "more"
                              : s.particleDetail == ParticleDetail::Less
                                  ? "less"
                                  : "off";
  choices[Setting::Chord] = s.chordHighlight ? "on" : "off";
  choices[Setting::Chain] = s.chainCenterPattern ? "on" : "off";
  choices[Setting::Guides] = s.showMeasureGuides ? "on" : "off";
  choices[Setting::Theme] = s.gameplayTheme;
  choices[Setting::Renderer] = s.rendererBackend;
  view.automaticRenderer = s.rendererBackend == "auto";
  view.levels[Level::Background] = s.gameplayBackgroundTransparency;
  view.levels[Level::Master] = s.volume;
  view.levels[Level::Music] = s.bgmVolume;
  view.levels[Level::Sound] = s.hitSoundVolume;
  view.levels[Level::Speed] = s.scrollSpeed;
  view.fps = fps;
  return view;
}
void choose(dnx::App &app, const dnx::ui::ChooseSetting &action) {
  using namespace dnx;
  auto &s = app.state().settings;
  const auto &key = action.key;
  if (viewOf(s, {}).choices[action.field] == key)
    return;
  switch (action.field) {
  case Setting::Language:
    s.language = parseLanguage(key);
    break;
  case Setting::FrameRate:
    app.setFrameMode(parseFrameMode(key));
    return;
  case Setting::Indicator:
    s.apFcIndicator = key == "on";
    break;
  case Setting::Effects:
    s.particleDetail = key == "more"   ? ParticleDetail::More
                       : key == "less" ? ParticleDetail::Less
                                       : ParticleDetail::Off;
    break;
  case Setting::Chord:
    s.chordHighlight = key == "on";
    break;
  case Setting::Chain:
    s.chainCenterPattern = key == "on";
    break;
  case Setting::Guides:
    s.showMeasureGuides = key == "on";
    break;
  case Setting::Theme:
    s.gameplayTheme = app.state().themes.selected(key).id;
    break;
  case Setting::Renderer:
    s.rendererBackend = key;
    break;
  case Setting::Count:
    return;
  }
  app.saveSettings();
}
void editLevel(dnx::App &app, dnx::ui::EditLevel action) {
  using namespace dnx;
  auto &state = app.state();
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
    if (commit)
      s.volume = value;
    break;
  case Level::Music:
    state.audio.setBgmVolume(value);
    if (commit)
      s.bgmVolume = value;
    break;
  case Level::Sound:
    state.audio.setEffectsVolume(value);
    if (commit)
      s.hitSoundVolume = value;
    break;
  case Level::Background:
    if (commit)
      s.gameplayBackgroundTransparency = value;
    break;
  case Level::Speed:
    if (commit)
      s.scrollSpeed = value;
    break;
  case Level::Count:
    return;
  }
  if (commit)
    app.saveSettings();
}
void reset(dnx::App &app) {
  auto &s = app.state().settings;
  dnx::ViewerSettings defaults;
  defaults.librarySelection = std::move(s.librarySelection);
  defaults.decorations = std::move(s.decorations);
  defaults.unlockedDecorations = std::move(s.unlockedDecorations);
  defaults.language = s.language;
  s = std::move(defaults);
  app.applySettings(true);
}
} // namespace
namespace dnx {
void SettingsStage::apply(App &app) {
  for (const auto &action : page_.takeActions()) {
    if (auto choice = std::get_if<ui::ChooseSetting>(&action))
      choose(app, *choice);
    else if (auto level = std::get_if<ui::EditLevel>(&action))
      editLevel(app, *level);
    else
      switch (std::get<ui::SettingsCommand>(action)) {
      case ui::SettingsCommand::Close:
        app.closeSettings();
        return;
      case ui::SettingsCommand::Tutorial:
        app.startTutorial();
        return;
      case ui::SettingsCommand::Reset:
        reset(app);
        break;
      }
  }
}
bool SettingsStage::prepare(App &app, Interface &interface) {
  auto &state = app.state();
  auto &s = state.settings;
  const auto viewport = state.render.viewport();
  const float scale = viewport.bounds.w / viewport.logical.width;
  if (theme_ != s.gameplayTheme || scale_ != scale ||
      !context_.style().font(ui::TextSize::Body).valid()) {
    context_.setStyle(interface.menuStyle());
    page_.setIcons(
        interface.menuIcon(ui::Icon::Close, int(std::ceil(48 * scale))),
        interface.menuIcon(ui::Icon::ChevronDown, int(std::ceil(24 * scale))));
    theme_ = s.gameplayTheme;
    scale_ = scale;
  }
  if (language_ != s.language) {
    page_.setLabels(labelsFor(state));
    language_ = s.language;
    fpsValue_ = -1;
  }
  const auto fps = int(std::round(app.fps()));
  if (fpsValue_ != fps) {
    fps_ = s.texts().format(TextId::FrameRateValue, app.fps());
    fpsValue_ = fps;
  }
  page_.update(viewOf(s, fps_));
  context_.layout(state.render.canvas());
  return context_.needsRedraw();
}
void SettingsStage::enter(App &app, Interface &interface) {
  context_.mount(page_);
  theme_.clear();
  language_.reset();
  prepare(app, interface);
}
void SettingsStage::cancel(App &app) {
  pointer_.reset();
  context_.cancel();
  context_.closePopup();
  context_.hover({-1, -1});
  apply(app);
}
void SettingsStage::leave(App &app) {
  cancel(app);
  context_.unmount();
}
void SettingsStage::processEvent(App &app, const SDL_Event &event,
                                 const PointerFrame::Event *input) {
  auto &r = app.state().render;
  if (!r.viewport().valid())
    return;
  context_.layout(r.canvas());
  if (input) {
    using Phase = PointerFrame::Phase;
    const ui::Point point{input->x, input->y};
    const double time = input->timestamp * 1.e-9;
    if (input->phase == Phase::Down && !pointer_) {
      pointer_ = input->id;
      if (input->id.source == PointerFrame::Source::Touch)
        context_.hover({-1, -1});
      context_.press(point, time);
    } else if (pointer_ == input->id) {
      if (input->phase == Phase::Move)
        context_.move(point, time);
      else if (input->phase == Phase::Up) {
        pointer_.reset();
        context_.release(point, time);
      } else if (input->phase == Phase::Cancel)
        cancel(app);
    }
    return;
  }
  const auto window = SDL_GetWindowID(r.window());
  const auto logical = [&](float x, float y) {
    const auto size = platform::windowMetrics(r.window());
    if (!size)
      return ui::Point{-1, -1};
    const auto pixel = size->toPixels(x, y);
    return r.viewport().toLogical({pixel.x, pixel.y});
  };
  if (event.type == SDL_EVENT_MOUSE_MOTION && event.motion.windowID == window &&
      event.motion.which != SDL_TOUCH_MOUSEID && !pointer_)
    context_.hover(logical(event.motion.x, event.motion.y));
  if (event.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED)
    scale_ = 0;
  if (event.type == SDL_EVENT_WINDOW_MOUSE_LEAVE)
    context_.hover({-1, -1});
  if (event.type == SDL_EVENT_MOUSE_WHEEL && event.wheel.windowID == window &&
      !pointer_) {
    const auto &wheel = event.wheel;
    context_.scroll(
        logical(wheel.mouse_x, wheel.mouse_y),
        wheel.y * (wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? 96.f : -96.f));
  }
}
} // namespace dnx
