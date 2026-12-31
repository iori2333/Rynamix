#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>

#include <dnx/game/model.h>

namespace dnx::editor {

struct GuiScreenRect {
  float x0 = 0.f;
  float y0 = 0.f;
  float x1 = 0.f;
  float y1 = 0.f;

  float cx() const { return (x0 + x1) * 0.5f; }
  float cy() const { return (y0 + y1) * 0.5f; }
  float width() const { return x1 - x0; }
  float height() const { return y1 - y0; }
};

struct GuiFrameSnapshot {
  int frame = 0;
  std::uint32_t windowId = 0;
  std::uint16_t ipcPort = 0;
  float dpiScale = 1.f;
  bool playing = false;
  double playheadBar = 0.0;
  double playbackRate = 1.0;
  float scrollSpeed = 1.0f;
  int gridDiv = 16;
  std::size_t undoDepth = 0;
  std::size_t redoDepth = 0;
  std::size_t selectedCount = 0;
  const Chart *chart = nullptr;
  GuiScreenRect playButton{};
  GuiScreenRect stopButton{};
  GuiScreenRect playfield{};
  GuiScreenRect waveform{};
  GuiScreenRect overviewBar{};
};

struct GuiOptions {
  std::optional<std::filesystem::path> chartPath;
  std::optional<std::filesystem::path> audioPath;
  std::optional<std::filesystem::path> coverPath;
  std::optional<std::string> assetSource;
  std::optional<std::filesystem::path> themesDir;
  std::string themeId = "default";
  bool enableIpc = false;
  std::uint16_t ipcPort = 47820;
  std::optional<int> maxFrames;
  bool hiddenWindow = false;
  std::optional<std::filesystem::path> captureWindowPng;
  std::function<void(const GuiFrameSnapshot &)> onFrame;
};

int runEditorGui(const GuiOptions &options);

} // namespace dnx::editor
