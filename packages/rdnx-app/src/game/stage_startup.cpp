#include "dnx/stage_startup.h"
#include "dnx/music_package.h"
#include "dnx/platform.h"
#include "dnx/ui_widgets.h"
#include <chrono>
#include <cmath>
#include <imgui.h>

namespace dnx {

StartupContent loadStartupContent(const ResourceId &index,
                                  const std::filesystem::path &packages) {
  StartupContent content;
  content.library = loadLibrary(index);
  loadMusicPackages(content.library, platform::discoverMusicPackages(packages));
  content.layout.load(gameAssets / "data/hud/layout.json");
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
  constexpr float width = 560;
  const float height = width * logo_.h / logo_.w;
  renderer.drawTexture(
      logo_, (1280 - width) / 2, 320 - height / 2, width, height,
      Color::white().withAlpha(static_cast<Uint8>(opacity * 255)));
  auto *draw = ImGui::GetForegroundDrawList();
  const char *label = !loaded      ? tr(TextId::Loading)
                      : activated_ ? ""
                                   : tr(TextId::TapToStart);
  const float pulse = loaded ? .7f + .2f * std::sin(elapsed_ * 2.5) : .65f;
  const ImVec2 size = ImGui::CalcTextSize(label);
  const auto center = ui::position(640, 535);
  draw->AddText({center.x - size.x / 2, center.y - size.y / 2},
                ImGui::GetColorU32(ImVec4{.15f, .20f, .24f, opacity * pulse}),
                label);
}

} // namespace dnx
