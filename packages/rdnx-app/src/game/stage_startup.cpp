#include "dnx/stage_startup.h"
#include "dnx/music_package.h"
#include "dnx/platform.h"
#include "dnx/ui_widgets.h"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <imgui.h>

namespace dnx {

StartupContent loadStartupContent(const ResourceId &index,
                                  const std::filesystem::path &packages) {
  StartupContent content;
  content.library = loadLibrary(index);
  loadMusicPackages(content.library, platform::discoverMusicPackages(packages));
  return content;
}

void StartupStage::begin(Renderer &renderer, const ResourceId &index,
                         const std::filesystem::path &packages) {
  logo_ = renderer.loadImage(gameAssets / "images" / "startup" / "dynamix.png");
  loading_ =
      std::async(std::launch::async, loadStartupContent, index, packages);
}

bool StartupStage::ready() const {
  return loading_.valid() && loading_.wait_for(std::chrono::seconds(0)) ==
                                 std::future_status::ready;
}

StartupContent StartupStage::takeContent() { return loading_.get(); }

void StartupStage::draw(Renderer &renderer, bool loaded, float opacity,
                        Texts tr) const {
  constexpr float width = 840;
  const float height = width * logo_.h / logo_.w;
  renderer.drawTexture(
      logo_, (canvas::width - width) / 2, 480 - height / 2, width, height,
      Color::white().withAlpha(static_cast<std::uint8_t>(opacity * 255)));
  auto *draw = ImGui::GetForegroundDrawList();
  const char *label = !loaded      ? tr(TextId::Loading)
                      : activated_ ? ""
                                   : tr(TextId::TapToStart);
  const float pulse = loaded ? .7f + .2f * std::sin(elapsed_ * 2.5) : .65f;
  const ImVec2 size = ImGui::CalcTextSize(label);
  const auto center = ui::position(canvas::centerX, 802.5f);
  draw->AddText({center.x - size.x / 2, center.y - size.y / 2},
                ImGui::GetColorU32(ui::ink::onLight, opacity * pulse), label);
}

} // namespace dnx
