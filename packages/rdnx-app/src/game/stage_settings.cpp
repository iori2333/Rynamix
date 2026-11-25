#include "dnx/stage_settings.h"
#include "dnx/app.h"
#include "dnx/render.h"
#include "dnx/ui.h"
#include <array>
#include <format>
#include <string>

namespace {
std::string rendererLabel(const std::string &driver) {
  if (driver == "auto") {
    return "自动";
  }
  if (driver == "direct3d") {
    return "Direct3D";
  }
  if (driver == "direct3d11") {
    return "Direct3D 11";
  }
  if (driver == "direct3d12") {
    return "Direct3D 12";
  }
  if (driver == "gpu") {
    return "SDL GPU";
  }
  if (driver == "metal") {
    return "Metal";
  }
  if (driver == "opengl") {
    return "OpenGL";
  }
  if (driver == "opengles2") {
    return "OpenGL ES 2";
  }
  if (driver == "software") {
    return "软件渲染";
  }
  if (driver == "vulkan") {
    return "Vulkan";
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
  const float width = (ImGui::GetContentRegionAvail().x - ui::unit(16)) / 2;
  ImGui::PushID(id);
  for (bool enabled : {true, false}) {
    if (!enabled) {
      ImGui::SameLine();
    }
    if (ui::choice(enabled ? "开启" : "关闭", value == enabled,
                   {width, ui::target(48)})) {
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
  const auto screen = ui::canvasSize;
  ImGui::SetNextWindowPos(ui::position(32, 24));
  ImGui::SetNextWindowSize({screen.x - ui::unit(78), screen.y - ui::unit(48)});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ui::size(18, 18));
  ImGui::Begin("##settings", nullptr,
               ui::pageFlags | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoScrollbar |
                   ImGuiWindowFlags_NoScrollWithMouse);
  const float footerHeight = ui::target(48);
  const float footerY =
      ImGui::GetCursorPosY() + ImGui::GetContentRegionAvail().y - footerHeight;
  const float left = ImGui::GetCursorPosX();
  const float right = left + ImGui::GetContentRegionAvail().x;
  ImGui::PushFont(nullptr, 32);
  ImGui::TextUnformatted("设置");
  ImGui::PopFont();
  ImGui::Dummy(ui::size(0, 10));
  ImGui::BeginChild("##settingsOptions",
                    {0, footerY - ImGui::GetCursorPosY() - ui::unit(24)});
  drawDisplaySettings(app);
  drawAudioAndChartSettings(app);
  ImGui::EndChild();
  ImGui::SetCursorPos({left, footerY});
  if (ui::choice("基础教程", false, {ui::unit(180), footerHeight})) {
    app.startTutorial();
  }
  ImGui::SetCursorPos({right - ui::unit(160), footerY});
  if (ui::choice("恢复默认", false, {ui::unit(160), footerHeight})) {
    const auto selection = st.settings.librarySelection;
    auto decorations = std::move(st.settings.decorations);
    st.settings = {};
    st.settings.librarySelection = selection;
    st.settings.decorations = std::move(decorations);
    app.applySettings(true);
  }
  ImGui::End();
  ImGui::PopStyleVar();
}
void SettingsStage::drawDisplaySettings(App &app) {
  auto &st = app.state();
  ImGui::TextDisabled("显示");
  ImGui::TextUnformatted("帧率");
  const char *labels[] = {"无限制", "120 FPS", "60 FPS", "垂直同步"};
  const float tileWidth = (ImGui::GetContentRegionAvail().x - ui::unit(48)) / 4;
  for (std::size_t i = 0; i < frameModes.size(); ++i) {
    if (i) {
      ImGui::SameLine();
    }
    if (ui::choice(labels[i], st.settings.frameMode == frameModes[i],
                   {tileWidth, ui::target(52)})) {
      st.settings.frameMode = frameModes[i];
      app.applySettings(true);
    }
  }
  const auto performance = std::format("{:.0f} FPS", app.fps());
  ImGui::TextDisabled("%s", performance.c_str());
  ImGui::TextUnformatted("游戏内背景不透明度");
  float backgroundPercent = st.settings.gameplayBackgroundTransparency * 100;
  if (slider(app, "##backgroundTransparency", backgroundPercent, 0, 100,
             "%.0f%%")) {
    st.settings.gameplayBackgroundTransparency = backgroundPercent / 100;
  }
  if (ImGui::IsItemDeactivatedAfterEdit()) {
    app.saveSettings();
  }
  ImGui::TextUnformatted("AP/FC 提示");
  toggle(app, "apFcIndicator", st.settings.apFcIndicator);
  ImGui::TextUnformatted("彩色特效");
  const float effectWidth =
      (ImGui::GetContentRegionAvail().x - ui::unit(32)) / 3;
  const std::array details{ParticleDetail::More, ParticleDetail::Less,
                           ParticleDetail::Off};
  const std::array effectLabels{"较多", "较少", "关闭"};
  for (std::size_t i = 0; i < details.size(); ++i) {
    if (i) {
      ImGui::SameLine();
    }
    ImGui::PushID("particleDetail");
    if (ui::choice(effectLabels[i], st.settings.particleDetail == details[i],
                   {effectWidth, ui::target(48)})) {
      st.settings.particleDetail = details[i];
      app.saveSettings();
    }
    ImGui::PopID();
  }
  ImGui::TextUnformatted("异侧多押提示");
  toggle(app, "chordHighlight", st.settings.chordHighlight);
  ImGui::TextUnformatted("CHAIN 中间图案");
  toggle(app, "chainCenterPattern", st.settings.chainCenterPattern);
  ImGui::TextUnformatted("渲染后端");
  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
  const bool automaticBackend = st.settings.rendererBackend == "auto";
  const auto preview = automaticBackend
                           ? std::format("自动（当前 {}）",
                                         rendererLabel(st.render.driverName()))
                           : rendererLabel(st.settings.rendererBackend);
  if (ImGui::BeginCombo("##rendererBackend", preview.c_str())) {
    const ImVec2 optionSize{0, ui::target(0)};
    if (ImGui::Selectable("自动", automaticBackend, 0, optionSize)) {
      st.settings.rendererBackend = "auto";
      app.saveSettings();
    }
    for (const auto &driver : st.render.availableDrivers()) {
      const auto label = rendererLabel(driver);
      const bool selected =
          !automaticBackend && st.settings.rendererBackend == driver;
      if (ImGui::Selectable(label.c_str(), selected, 0, optionSize)) {
        st.settings.rendererBackend = driver;
        app.saveSettings();
      }
    }
    ImGui::EndCombo();
  }
  const auto currentBackend = rendererLabel(st.render.driverName());
  ImGui::TextDisabled("当前 %s，更改后重启应用生效", currentBackend.c_str());
}

void SettingsStage::drawAudioAndChartSettings(App &app) {
  auto &st = app.state();
  ImGui::Separator();
  ImGui::TextDisabled("判定");
  ImGui::TextUnformatted("原版帧判定");
  ImGui::TextWrapped("同一游戏帧使用同一个判定时刻，并共用提前命中的限制。");
  toggle(app, "originalFrameJudgment",
         st.settings.gameOptions.originalFrameJudgment);
  ImGui::TextUnformatted("重叠区底部优先");
  ImGui::TextWrapped(
      "开启时先检查底轨，关闭时优先判时间更近的音符。同刻可双判。");
  toggle(app, "preferBottomInOverlap",
         st.settings.gameOptions.preferBottomInOverlap);
  ImGui::Separator();
  ImGui::TextDisabled("音频与谱面");
  ImGui::TextUnformatted("主音量");
  float percent = st.settings.volume * 100;
  if (slider(app, "##volume", percent, 0, 100, "%.0f%%")) {
    st.settings.volume = percent / 100;
    app.applySettings(false);
  }
  if (ImGui::IsItemDeactivatedAfterEdit()) {
    app.saveSettings();
  }
  ImGui::TextUnformatted("音效音量");
  float effectPercent = st.settings.hitSoundVolume * 100;
  if (slider(app, "##hitSoundVolume", effectPercent, 0, 100, "%.0f%%")) {
    st.settings.hitSoundVolume = effectPercent / 100;
    app.applySettings(false);
  }
  if (ImGui::IsItemDeactivatedAfterEdit()) {
    app.saveSettings();
  }
  ImGui::TextUnformatted("音符流速");
  if (slider(app, "##scrollSpeed", st.settings.scrollSpeed, .2f, 3.f, "%.2f")) {
    app.applySettings(false);
  }
  if (ImGui::IsItemDeactivatedAfterEdit()) {
    app.saveSettings();
  }
}

} // namespace dnx
