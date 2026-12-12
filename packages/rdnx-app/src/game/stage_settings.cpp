#include "dnx/stage_settings.h"
#include "dnx/app.h"
#include "dnx/render.h"
#include "dnx/ui.h"
#include <array>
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

bool slider(dnx::App &app, const char *id, float &value, float min, float max,
            const char *format) {
  using namespace dnx;
  auto padding = ImGui::GetStyle().FramePadding;
  padding.y +=
      (ui::target(0) - std::min(ui::target(0), ImGui::GetFrameHeight())) / 2;
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, padding);
  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
  const bool changed = ImGui::SliderFloat(id, &value, min, max, format,
                                          ImGuiSliderFlags_NoInput);
  app.touchUi().horizontalItem();
  ImGui::PopStyleVar();
  return changed;
}

void toggle(dnx::App &app, const char *id, bool &value) {
  using namespace dnx;
  const auto tr = app.state().settings.texts();
  const float width = (ImGui::GetContentRegionAvail().x - ui::unit(24)) / 2;
  ImGui::PushID(id);
  for (bool enabled : {true, false}) {
    if (!enabled) {
      ImGui::SameLine();
    }
    if (ui::choice(enabled ? "##on" : "##off",
                   tr(enabled ? TextId::Enabled : TextId::Disabled),
                   value == enabled, {width, ui::target(72)})) {
      value = enabled;
      app.saveSettings();
    }
  }
  ImGui::PopID();
}

} // namespace

namespace dnx {
void SettingsStage::draw(App &app) {
  auto &st = app.state();
  const auto tr = st.settings.texts();
  const auto screen = ui::canvasSize;
  ImGui::SetNextWindowPos(ui::position(48, 36));
  ImGui::SetNextWindowSize({screen.x - ui::unit(117), screen.y - ui::unit(72)});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ui::size(27, 27));
  ImGui::Begin("##settings", nullptr,
               ui::pageFlags | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoScrollbar |
                   ImGuiWindowFlags_NoScrollWithMouse);
  const float footerHeight = ui::target(72);
  const float footerY =
      ImGui::GetCursorPosY() + ImGui::GetContentRegionAvail().y - footerHeight;
  const float left = ImGui::GetCursorPosX();
  const float right = left + ImGui::GetContentRegionAvail().x;
  ImGui::PushFont(nullptr, ui::type::title);
  ImGui::TextUnformatted(tr(TextId::Settings));
  ImGui::PopFont();
  ImGui::Dummy(ui::size(0, 15));
  ImGui::BeginChild("##settingsOptions",
                    {0, footerY - ImGui::GetCursorPosY() - ui::unit(36)});
  drawDisplaySettings(app);
  drawAudioAndChartSettings(app);
  ImGui::EndChild();
  ImGui::SetCursorPos({left, footerY});
  if (ui::choice("##tutorial", tr(TextId::Tutorial), false,
                 {ui::unit(270), footerHeight})) {
    app.startTutorial();
  }
  ImGui::SetCursorPos({right - ui::unit(240), footerY});
  if (ui::choice("##reset", tr(TextId::ResetSettings), false,
                 {ui::unit(240), footerHeight})) {
    const auto selection = st.settings.librarySelection;
    auto decorations = std::move(st.settings.decorations);
    auto unlocked = std::move(st.settings.unlockedDecorations);
    const auto language = st.settings.language;
    st.settings = {};
    st.settings.language = language;
    st.settings.librarySelection = selection;
    st.settings.decorations = std::move(decorations);
    st.settings.unlockedDecorations = std::move(unlocked);
    app.applySettings(true);
  }
  ImGui::End();
  ImGui::PopStyleVar();
}
void SettingsStage::drawDisplaySettings(App &app) {
  auto &st = app.state();
  const auto tr = st.settings.texts();
  ImGui::TextDisabled("%s", tr(TextId::Display));
  const float tileWidth = (ImGui::GetContentRegionAvail().x - ui::unit(72)) / 4;
  const ImVec2 tileSize{tileWidth, ui::target(78)};
  ImGui::TextUnformatted(tr(TextId::LanguageLabel));
  ImGui::PushID("language");
  for (std::size_t i = 0; i < languages.size(); ++i) {
    if (i) {
      ImGui::SameLine();
    }
    const auto language = languages[i];
    const bool selected = language == st.settings.language;
    if (ui::choice(languageTag(language).data(), languageName(language),
                   selected, tileSize) && !selected) {
      st.settings.language = language;
      app.saveSettings();
    }
  }
  ImGui::PopID();
  ImGui::TextUnformatted(tr(TextId::FrameRate));
  constexpr std::array labels{TextId::Unlimited, TextId::FrameRate120,
                              TextId::FrameRate60, TextId::VSync};
  for (std::size_t i = 0; i < frameModes.size(); ++i) {
    if (i) {
      ImGui::SameLine();
    }
    ImGui::PushID(static_cast<int>(i));
    if (ui::choice("##frameRate", tr(labels[i]),
                   st.settings.frameMode == frameModes[i], tileSize)) {
      st.settings.frameMode = frameModes[i];
      app.applySettings(true);
    }
    ImGui::PopID();
  }
  const auto performance = tr.format(TextId::FrameRateValue, app.fps());
  ImGui::TextDisabled("%s", performance.c_str());
  ImGui::TextUnformatted(tr(TextId::BackgroundOpacity));
  float backgroundPercent = st.settings.gameplayBackgroundTransparency * 100;
  if (slider(app, "##backgroundTransparency", backgroundPercent, 0, 100,
             "%.0f%%")) {
    st.settings.gameplayBackgroundTransparency = backgroundPercent / 100;
  }
  if (ImGui::IsItemDeactivatedAfterEdit()) {
    app.saveSettings();
  }
  ImGui::TextUnformatted(tr(TextId::ApFcIndicator));
  toggle(app, "apFcIndicator", st.settings.apFcIndicator);
  ImGui::TextUnformatted(tr(TextId::ColorfulEffects));
  const float effectWidth =
      (ImGui::GetContentRegionAvail().x - ui::unit(48)) / 3;
  const std::array details{ParticleDetail::More, ParticleDetail::Less,
                           ParticleDetail::Off};
  constexpr std::array effectLabels{TextId::EffectsMore, TextId::EffectsLess,
                                    TextId::Disabled};
  for (std::size_t i = 0; i < details.size(); ++i) {
    if (i) {
      ImGui::SameLine();
    }
    ImGui::PushID(static_cast<int>(i));
    if (ui::choice("##particleDetail", tr(effectLabels[i]),
                   st.settings.particleDetail == details[i],
                   {effectWidth, ui::target(72)})) {
      st.settings.particleDetail = details[i];
      app.saveSettings();
    }
    ImGui::PopID();
  }
  ImGui::TextUnformatted(tr(TextId::ChordHighlight));
  toggle(app, "chordHighlight", st.settings.chordHighlight);
  ImGui::TextUnformatted(tr(TextId::ChainPattern));
  toggle(app, "chainCenterPattern", st.settings.chainCenterPattern);
  ImGui::TextUnformatted(tr(TextId::MeasureGuides));
  toggle(app, "showMeasureGuides", st.settings.showMeasureGuides);
  ImGui::TextUnformatted(tr(TextId::GameplayTheme));
  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
  const auto labelForTheme = [&](const GameplayTheme &theme) {
    return theme.id == defaultThemeId ? tr(TextId::DefaultTheme)
                                      : theme.name.c_str();
  };
  const auto &current = st.themes.selected(st.settings.gameplayTheme);
  if (ImGui::BeginCombo("##gameplayTheme", labelForTheme(current))) {
    for (const auto &theme : st.themes.entries) {
      ImGui::PushID(&theme);
      if (ImGui::Selectable(labelForTheme(theme), &theme == &current, 0,
                            {0, ui::target(0)})) {
        st.settings.gameplayTheme = theme.id;
        app.saveSettings();
      }
      ImGui::PopID();
    }
    ImGui::EndCombo();
  }
  ImGui::TextUnformatted(tr(TextId::RendererBackend));
  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
  const bool automaticBackend = st.settings.rendererBackend == "auto";
  const auto preview =
      automaticBackend ? tr.format(TextId::AutomaticBackend,
                                   rendererLabel(st.render.driverName(), tr))
                       : rendererLabel(st.settings.rendererBackend, tr);
  if (ImGui::BeginCombo("##rendererBackend", preview.c_str())) {
    const ImVec2 optionSize{0, ui::target(0)};
    const auto automatic = std::format("{}###auto", tr(TextId::Automatic));
    if (ImGui::Selectable(automatic.c_str(), automaticBackend, 0, optionSize)) {
      st.settings.rendererBackend = "auto";
      app.saveSettings();
    }
    for (const auto &driver : st.render.availableDrivers()) {
      const auto label =
          std::format("{}###{}", rendererLabel(driver, tr), driver);
      const bool selected =
          !automaticBackend && st.settings.rendererBackend == driver;
      if (ImGui::Selectable(label.c_str(), selected, 0, optionSize)) {
        st.settings.rendererBackend = driver;
        app.saveSettings();
      }
    }
    ImGui::EndCombo();
  }
  const auto hint = tr.format(TextId::BackendRestartHint,
                              rendererLabel(st.render.driverName(), tr));
  ImGui::TextDisabled("%s", hint.c_str());
}

void SettingsStage::drawAudioAndChartSettings(App &app) {
  auto &st = app.state();
  const auto tr = st.settings.texts();
  ImGui::Separator();
  ImGui::TextDisabled("%s", tr(TextId::AudioAndChart));
  const auto volume = [&](TextId label, const char *id, float &value) {
    ImGui::TextUnformatted(tr(label));
    float percent = value * 100;
    if (slider(app, id, percent, 0, 100, "%.0f%%")) {
      value = percent / 100;
      app.applySettings(false);
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
      app.saveSettings();
    }
  };
  volume(TextId::MasterVolume, "##volume", st.settings.volume);
  volume(TextId::BgmVolume, "##bgmVolume", st.settings.bgmVolume);
  volume(TextId::EffectsVolume, "##hitSoundVolume", st.settings.hitSoundVolume);
  ImGui::TextUnformatted(tr(TextId::ScrollSpeed));
  if (slider(app, "##scrollSpeed", st.settings.scrollSpeed, .2f, 3.f, "%.2f")) {
    app.applySettings(false);
  }
  if (ImGui::IsItemDeactivatedAfterEdit()) {
    app.saveSettings();
  }
}

} // namespace dnx
