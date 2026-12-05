#include "dnx/interface.h"
#include "dnx/app.h"
#include "dnx/platform.h"
#include "dnx/resources.h"
#include "dnx/ui_widgets.h"
#include <algorithm>
#include <format>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

namespace dnx {
void Interface::init(Renderer &renderer) {
  window_ = SDL_GetRenderWindow(renderer.handle());
  IMGUI_CHECKVERSION();
  context_ = ImGui::CreateContext();
  auto &io = ImGui::GetIO();
  io.IniFilename = nullptr;
  fontData_[0] =
      resources().read(gameAssets / "fonts" / "NotoSansCJKtc-Medium.ttf");
  fontData_[1] = resources().read(gameAssets / "fonts" /
                                  "DynamixFeatureStandard_Dynamic.ttf");
  ImFontConfig config;
  config.FontDataOwnedByAtlas = false;
  io.FontDefault = io.Fonts->AddFontFromMemoryTTF(
      fontData_[0].data(), static_cast<int>(fontData_[0].size()), 20, &config);
  ui::titleFont = io.Fonts->AddFontFromMemoryTTF(
      fontData_[1].data(), static_cast<int>(fontData_[1].size()), 20, &config);
  ImFontConfig fallback;
  fallback.MergeMode = true;
  fallback.FontDataOwnedByAtlas = false;
  io.Fonts->AddFontFromMemoryTTF(fontData_[0].data(),
                                 static_cast<int>(fontData_[0].size()), 20,
                                 &fallback);
  ImGui::StyleColorsDark();
  auto &style = ImGui::GetStyle();
  style.WindowRounding = 0;
  style.ChildRounding = 0;
  style.FrameRounding = 2;
  style.GrabRounding = 0;
  style.WindowBorderSize = 0;
  style.ChildBorderSize = 0;
  style.WindowPadding = {0, 0};
  style.FramePadding = {16, 12};
  style.ItemSpacing = {16, 14};
  style.TouchExtraPadding = {3, 3};
  style.ScrollbarSize = 8;
  style.GrabMinSize = 24;
  style.Colors[ImGuiCol_ScrollbarBg] = {0, 0, 0, 0};
  style.Colors[ImGuiCol_ScrollbarGrab] = {.68f, .79f, .85f, .45f};
  style.Colors[ImGuiCol_ScrollbarGrabHovered] = {.75f, .87f, .92f, .7f};
  style.Colors[ImGuiCol_ScrollbarGrabActive] = {.82f, .94f, .98f, .9f};
  style.Colors[ImGuiCol_WindowBg] = {0, 0, 0, 0};
  style.Colors[ImGuiCol_ChildBg] = {0, 0, 0, 0};
  style.Colors[ImGuiCol_Text] = {.89f, .93f, .95f, 1};
  style.Colors[ImGuiCol_TextDisabled] = {.44f, .54f, .61f, 1};
  style.Colors[ImGuiCol_FrameBg] = {.065f, .10f, .14f, 1};
  style.Colors[ImGuiCol_FrameBgHovered] = {.10f, .17f, .21f, 1};
  style.Colors[ImGuiCol_FrameBgActive] = {.12f, .23f, .27f, 1};
  style.Colors[ImGuiCol_Button] = {.09f, .14f, .18f, 1};
  style.Colors[ImGuiCol_ButtonHovered] = {.16f, .29f, .32f, 1};
  style.Colors[ImGuiCol_ButtonActive] = {.20f, .39f, .42f, 1};
  style.Colors[ImGuiCol_Header] = {.08f, .20f, .24f, 1};
  style.Colors[ImGuiCol_HeaderHovered] = {.08f, .16f, .20f, 1};
  style.Colors[ImGuiCol_HeaderActive] = {.09f, .24f, .28f, 1};
  style.Colors[ImGuiCol_SliderGrab] = ui::accent;
  style.Colors[ImGuiCol_SliderGrabActive] = {.75f, 1, 1, 1};
  style.Colors[ImGuiCol_CheckMark] = ui::accent;
  style.Colors[ImGuiCol_Separator] = {.15f, .22f, .27f, 1};
  style.Colors[ImGuiCol_Border] = {.13f, .21f, .26f, 1};
  baseStyle_ = style;
  ImGui_ImplSDL3_InitForSDLRenderer(SDL_GetRenderWindow(renderer.handle()),
                                    renderer.handle());
  ImGui_ImplSDLRenderer3_Init(renderer.handle());
  ui::loadIcons(renderer);
}
void Interface::shutdown() {
  if (!context_) {
    return;
  }
  ui::unloadIcons();
  ImGui_ImplSDLRenderer3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext(context_);
  fontData_ = {};
  context_ = nullptr;
}
void Interface::processEvent(const SDL_Event &event) {
  if (!touch_.processEvent(event, window_)) {
    ImGui_ImplSDL3_ProcessEvent(&event);
  }
}
void Interface::beginFrame() {
  ImGui_ImplSDLRenderer3_NewFrame();
  ImGui_ImplSDL3_NewFrame();
  const float density = SDL_GetWindowPixelDensity(window_);
  const float dpi = SDL_GetWindowDisplayScale(window_) / density;
  int width = 0, height = 0;
  SDL_GetWindowSize(window_, &width, &height);
  const float scale = std::min(width / 1280.f, height / 720.f);
  ui::canvasSize = {1280.f * scale, 720.f * scale};
  ui::canvasOrigin = {(width - ui::canvasSize.x) / 2,
                      (height - ui::canvasSize.y) / 2};
  const float layoutScale = scale / dpi;
  auto &style = ImGui::GetStyle();
  if (scale != scale_) {
    style = baseStyle_;
    style.ScaleAllSizes(scale);
    scale_ = scale;
  }
  style.FontScaleDpi = dpi;
  style.FontScaleMain = layoutScale;
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_OPENHARMONY)
  ui::touchScale = dpi;
#endif
  touch_.beginFrame(ImGui::GetIO().DeltaTime);
  ImGui::NewFrame();
}
void Interface::drawNavigation(App &app) {
  const Stage stage = app.stage();
  if (stage == Stage::Gameplay || stage == Stage::Results) {
    navigationBounds_ = {};
    return;
  }
  const bool settings = stage == Stage::Settings;
  const bool decorations = stage == Stage::Decorations;
  const bool library = stage == Stage::SongSelect;
  const bool ranks = stage == Stage::RankSelect;
  const float target = ui::target(72);
  const float gap = library ? ui::unit(8) : 0;
  const float width = library ? 3 * target + 2 * gap : target;
  const float scale = ui::unit(1);
  navigationBounds_ = {1256 - width / scale, 8, width / scale, target / scale};
  const auto edge = ui::position(1256, 8);
  ImGui::SetNextWindowPos({edge.x - width, edge.y});
  ImGui::SetNextWindowScroll({0, 0});
  ImGui::SetNextWindowSize({width, target});
  ImGui::Begin("##navigation", nullptr,
               ui::pageFlags | ImGuiWindowFlags_NoScrollbar);
  ImGui::SetCursorPos({0, 0});
  if (library || ranks) {
    if (ui::iconButton("##rankNavigation", ranks ? ui::Icon::Back : ui::Icon::Rank,
                       {target, target})) {
      app.toggleRankSelect();
    }
    if (ranks) {
      ImGui::End();
      return;
    }
    ImGui::SameLine(0, gap);
  }
  if (library) {
    if (ui::iconButton("##decorations", ui::Icon::Background,
                       {target, target})) {
      app.openDecorations();
    }
    ImGui::SameLine(0, gap);
  }
  if (ui::iconButton("##settings",
                     settings || decorations ? ui::Icon::Close
                                             : ui::Icon::Settings,
                     {target, target})) {
    if (settings) {
      app.closeSettings();
    } else if (decorations) {
      app.closeDecorations();
    } else {
      app.openSettings();
    }
  }
  ImGui::End();
}

bool Interface::navigationContains(float x, float y) const {
  const SDL_FPoint point{x, y};
  return SDL_PointInRectFloat(&point, &navigationBounds_);
}

void Interface::endFrame(Renderer &renderer) {
  touch_.endFrame();
  ImGui::Render();
  SDL_SetRenderLogicalPresentation(renderer.handle(), 0, 0,
                                   SDL_LOGICAL_PRESENTATION_DISABLED);
  ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(),
                                        renderer.handle());
  SDL_SetRenderLogicalPresentation(renderer.handle(), renderer.logicalW(),
                                   renderer.logicalH(),
                                   SDL_LOGICAL_PRESENTATION_LETTERBOX);
}
} // namespace dnx
