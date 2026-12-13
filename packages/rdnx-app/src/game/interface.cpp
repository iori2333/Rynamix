#include "dnx/interface.h"
#include "dnx/platform.h"
#include "dnx/render/sdl3.h"
#include "dnx/resources.h"
#include "dnx/ui/screen_host.h"
#include "dnx/ui_widgets.h"
#include <algorithm>
#include <format>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <imgui_internal.h>

namespace dnx {
void Interface::useTheme(Renderer &renderer, const Theme &theme) {
  // Keep borrowed font buffers alive until the atlas drops its references.
  const auto text = assets_.text(), title = assets_.title();
  const bool changed = assets_.load(renderer, theme);
  if (changed) {
    titleFonts_ = {};
    menuFonts_ = {};
  }
  if (!context_)
    return;
  ImGui::GetIO().UserData = &assets_.icons();
  if (changed)
    installLegacyFonts();
}
void Interface::installLegacyFonts() {
  auto &io = ImGui::GetIO();
  io.FontDefault = nullptr;
  io.Fonts->ClearFonts();
  auto &bodyData = *assets_.text();
  auto &titleData = *assets_.title();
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
}

void Interface::init(Renderer &renderer) {
  window_ = renderer.window();
  renderer_ = &renderer;
}
void Interface::ensureLegacy() {
  if (context_)
    return;
  auto &renderer = *renderer_;
  IMGUI_CHECKVERSION();
  context_ = ImGui::CreateContext();
  auto &io = ImGui::GetIO();
  io.IniFilename = nullptr;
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
  style.Colors[ImGuiCol_CheckMark] = ui::controlAccent;
  style.Colors[ImGuiCol_Separator] = {.15f, .22f, .27f, 1};
  style.Colors[ImGuiCol_Border] = {.13f, .21f, .26f, 1};
  baseStyle_ = style;
  auto *native = render::sdl3::renderer(renderer.device());
  ImGui_ImplSDL3_InitForSDLRenderer(renderer.window(), native);
  ImGui_ImplSDLRenderer3_Init(native);
  io.UserData = &assets_.icons();
  installLegacyFonts();
}
void Interface::shutdown() {
  if (context_) {
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext(context_);
    ui::titleFont = nullptr;
    context_ = nullptr;
  }
  titleFonts_ = {};
  menuFonts_ = {};
  assets_.clear();
  renderer_ = nullptr;
}
void Interface::processEvent(const SDL_Event &event) {
  if (!touch_.processEvent(event, window_)) {
    ImGui_ImplSDL3_ProcessEvent(&event);
  }
}
void Interface::beginFrame() {
  ensureLegacy();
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
ui::Style Interface::selectionStyle() {
  auto style = menuStyle();
  for (const auto role :
       {ui::TextSize::Small, ui::TextSize::Body, ui::TextSize::Title}) {
    const auto i = static_cast<std::size_t>(role);
    if (!titleFonts_[i].view().valid()) {
      // Match the title face's cap height to the menu's text presets.
      const auto size = style.size(role) * 5 / 6;
      titleFonts_[i] =
          render::Font::load(assets_.title(), size, style.font(role));
    }
    style.titleFonts[i] = titleFonts_[i].view();
  }
  return style;
}

ui::Style Interface::menuStyle() {
  ui::Style style;
  for (std::size_t i = 0; i < menuFonts_.size(); ++i) {
    if (!menuFonts_[i].view().valid())
      menuFonts_[i] = render::Font::load(assets_.text(), style.sizes[i]);
    style.fonts[i] = menuFonts_[i].view();
  }
  style.minTouch = UiAssets::minimumTouch(window_);
  return style;
}
render::TextureView Interface::menuIcon(ui::Icon icon, int pixels) {
  return assets_.icons().get(icon, pixels).view();
}
void Interface::endFrame(Renderer &renderer, ui::PopupLayer &popup,
                         float seconds) {
  touch_.endFrame();
  ImGui::Render();
  auto &device = renderer.device();
  auto *native = render::sdl3::renderer(device);
  auto renderLists = [&](ImDrawData &data) {
    SDL_SetRenderLogicalPresentation(native, 0, 0,
                                     SDL_LOGICAL_PRESENTATION_DISABLED);
    ImGui_ImplSDLRenderer3_RenderDrawData(&data, native);
    SDL_SetRenderLogicalPresentation(native, canvas::width, canvas::height,
                                     SDL_LOGICAL_PRESENTATION_LETTERBOX);
  };
  auto &data = *ImGui::GetDrawData();
  // Legacy menus live in separate ImGui windows. Submit just their lists
  // to the same overlay used by component pages, including the closing frame.
  auto &windows = ImGui::GetCurrentContext()->Windows;
  auto popupWindow = [&](ImDrawList *list) {
    return std::ranges::find_if(windows, [list](const ImGuiWindow *window) {
      return window->DrawList == list &&
             (window->RootWindow->Flags & ImGuiWindowFlags_Popup);
    });
  };
  const auto first =
      std::ranges::find_if(windows, [](const ImGuiWindow *window) {
        return window->Active && !window->Hidden &&
               (window->Flags & ImGuiWindowFlags_Popup);
      });
  if (first == windows.end()) {
    renderLists(data);
    popup.draw(device, seconds, 0, false, [] {});
    return;
  }
  ImDrawData base, menu;
  for (auto *part : {&base, &menu}) {
    part->DisplayPos = data.DisplayPos;
    part->DisplaySize = data.DisplaySize;
    part->FramebufferScale = data.FramebufferScale;
    part->Textures = data.Textures;
  }
  for (auto *list : data.CmdLists)
    (popupWindow(list) == windows.end() ? base : menu).AddDrawList(list);
  renderLists(base);
  popup.draw(device, seconds, (*first)->PopupId, true,
             [&] { renderLists(menu); });
}
} // namespace dnx
