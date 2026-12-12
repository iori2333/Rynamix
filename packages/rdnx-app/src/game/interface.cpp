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
void Interface::useFonts(const GameplayTheme &theme) {
  if (fontTheme_ == theme.id)
    return;
  const std::array paths{theme.file("fonts.text"), theme.file("fonts.title")};
  if (paths == fontPaths_) {
    fontTheme_ = theme.id;
    return;
  }
  auto &io = ImGui::GetIO();
  const auto load = [](const ResourceId &file, render::FontView fallback = {}) {
    auto stream = resources().open(file);
    const auto size = SDL_GetIOSize(stream.get());
    if (size < 1 || size > 64 * 1024 * 1024)
      throw std::invalid_argument("invalid font size");
    auto data = std::make_shared<ResourceBytes>(static_cast<std::size_t>(size));
    if (SDL_ReadIO(stream.get(), data->data(), data->size()) != data->size())
      throw std::runtime_error(SDL_GetError());
    return LoadedFont{data, render::Font::load(data, ui::type::body, fallback)};
  };
  auto text = theme.load("fonts.text",
                         [&](const ResourceId &file) { return load(file); });
  auto title = theme.load("fonts.title", [&](const ResourceId &file) {
    return load(file, text.face.view());
  });
  if (!fontTheme_.empty()) {
    io.FontDefault = nullptr;
    io.Fonts->ClearFonts();
  }
  fonts_ = {std::move(text), std::move(title)};
  // The remaining ImGui pages borrow the same bytes until their migration.
  auto &bodyData = *fonts_[0].data;
  auto &titleData = *fonts_[1].data;
  ImFontConfig config;
  config.FontDataOwnedByAtlas = false;
  io.FontDefault = io.Fonts->AddFontFromMemoryTTF(
      bodyData.data(), static_cast<int>(bodyData.size()), ui::type::body,
      &config);
  ui::titleFont = io.Fonts->AddFontFromMemoryTTF(
      titleData.data(), static_cast<int>(titleData.size()), ui::type::body,
      &config);
  ImFontConfig fallback;
  fallback.MergeMode = true;
  fallback.FontDataOwnedByAtlas = false;
  io.Fonts->AddFontFromMemoryTTF(bodyData.data(),
                                 static_cast<int>(bodyData.size()),
                                 ui::type::body, &fallback);
  fontPaths_ = paths;
  fontTheme_ = theme.id;
}

void Interface::init(Renderer &renderer, const GameplayTheme &theme) {
  window_ = SDL_GetRenderWindow(renderer.handle());
  IMGUI_CHECKVERSION();
  context_ = ImGui::CreateContext();
  auto &io = ImGui::GetIO();
  io.IniFilename = nullptr;
  useFonts(theme);
  ImGui::StyleColorsDark();
  auto &style = ImGui::GetStyle();
  style.WindowRounding = 0;
  style.ChildRounding = 0;
  style.FrameRounding = 3;
  style.GrabRounding = 0;
  style.WindowBorderSize = 0;
  style.ChildBorderSize = 0;
  style.WindowPadding = {0, 0};
  style.FramePadding = {24, 18};
  style.ItemSpacing = {24, 21};
  style.TouchExtraPadding = {4.5f, 4.5f};
  style.ScrollbarSize = 12;
  style.GrabMinSize = 36;
  style.Colors[ImGuiCol_ScrollbarBg] = {0, 0, 0, 0};
  style.Colors[ImGuiCol_ScrollbarGrab] = {.68f, .79f, .85f, .45f};
  style.Colors[ImGuiCol_ScrollbarGrabHovered] = {.75f, .87f, .92f, .7f};
  style.Colors[ImGuiCol_ScrollbarGrabActive] = {.82f, .94f, .98f, .9f};
  style.Colors[ImGuiCol_WindowBg] = {0, 0, 0, 0};
  style.Colors[ImGuiCol_ChildBg] = {0, 0, 0, 0};
  style.Colors[ImGuiCol_PopupBg] = {.025f, .055f, .085f, .98f};
  style.Colors[ImGuiCol_Text] =
      ImGui::ColorConvertU32ToFloat4(ui::ink::primary);
  style.Colors[ImGuiCol_TextDisabled] =
      ImGui::ColorConvertU32ToFloat4(ui::ink::disabled);
  style.Colors[ImGuiCol_FrameBg] = {.065f, .10f, .14f, 1};
  style.Colors[ImGuiCol_FrameBgHovered] = {.10f, .17f, .21f, 1};
  style.Colors[ImGuiCol_FrameBgActive] = {.12f, .23f, .27f, 1};
  style.Colors[ImGuiCol_Button] = {.09f, .14f, .18f, 1};
  style.Colors[ImGuiCol_ButtonHovered] = {.16f, .29f, .32f, 1};
  style.Colors[ImGuiCol_ButtonActive] = {.20f, .39f, .42f, 1};
  style.Colors[ImGuiCol_Header] = {.08f, .20f, .24f, 1};
  style.Colors[ImGuiCol_HeaderHovered] = {.08f, .16f, .20f, 1};
  style.Colors[ImGuiCol_HeaderActive] = {.09f, .24f, .28f, 1};
  style.Colors[ImGuiCol_SliderGrab] = ui::controlAccent;
  style.Colors[ImGuiCol_SliderGrabActive] = {.75f, 1, 1, 1};
  style.Colors[ImGuiCol_CheckMark] = ui::controlAccent;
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
  fonts_ = {};
  fontTheme_.clear();
  fontPaths_ = {};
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
  const float scale =
      std::min(float(width) / canvas::width, float(height) / canvas::height);
  ui::canvasSize = {canvas::width * scale, canvas::height * scale};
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
  const float target = ui::target(108);
  const float gap = library ? ui::unit(12) : 0;
  const float width = library ? 3 * target + 2 * gap : target;
  const float scale = ui::unit(1);
  // Center the larger touch target on the title-aligned icon.
  constexpr float halfTitle = ui::type::title / 2;
  const float right = ui::page::right - halfTitle + target / (2 * scale);
  const float top = ui::page::top + halfTitle - target / (2 * scale);
  navigationBounds_ = {right - width / scale, top, width / scale,
                       target / scale};
  const auto edge = ui::position(right, top);
  ImGui::SetNextWindowPos({edge.x - width, edge.y});
  ImGui::SetNextWindowScroll({0, 0});
  ImGui::SetNextWindowSize({width, target});
  ImGui::Begin("##navigation", nullptr,
               ui::pageFlags | ImGuiWindowFlags_NoScrollbar);
  ImGui::SetCursorPos({0, 0});
  if (library || ranks) {
    if (ui::iconButton("##rankNavigation",
                       ranks ? ui::Icon::Back : ui::Icon::Rank,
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
  SDL_SetRenderLogicalPresentation(renderer.handle(), canvas::width,
                                   canvas::height,
                                   SDL_LOGICAL_PRESENTATION_LETTERBOX);
}
} // namespace dnx
