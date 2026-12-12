// Application resource cache and adapters for the remaining legacy screens.
#pragma once

#include "dnx/render/device.h"
#include "dnx/render/image.h"
#include "dnx/resources.h"
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include <SDL3/SDL.h>

#include "dnx/game/note_geometry.h"

namespace dnx {

struct Color {
  uint8_t r = 255, g = 255, b = 255, a = 255;
  static constexpr Color white() { return {255, 255, 255, 255}; }
  static constexpr Color rgb(int r_, int g_, int b_) {
    return {static_cast<uint8_t>(r_), static_cast<uint8_t>(g_),
            static_cast<uint8_t>(b_), 255};
  }
  Color withAlpha(uint8_t a_) const { return {r, g, b, a_}; }
};

using render::Texture;

class Renderer {
public:
  static std::vector<std::string> availableDrivers();

  bool init(SDL_Window *win, const std::string &requestedDriver = "auto");
  void shutdown();

  void beginFrame(Color clear);
  void endFrame();

  // Draw a whole texture in canvas units.
  void drawTexture(const Texture &t, float x, float y, float w, float h,
                   Color tint = Color::white());

  // Axis-aligned solid rect.
  void fillRect(float x, float y, float w, float h, Color c);

  // Load an image into a texture. Repeated calls for the same path share the
  // underlying GPU texture. Takes a filesystem path so non-ASCII song names
  // resolve; image bytes come from the shared platform resource interface.
  Texture loadImage(const ResourceId &file);
  Texture createImage(const ResourceId &file);

  SDL_Window *window() const { return win_; }
  render::Viewport viewport() const { return device_->canvas().viewport(); }
  const render::Device &device() const { return *device_; }
  render::Device &device() { return *device_; }
  render::Canvas &canvas() { return device_->canvas(); }
  std::string driverName() const;

private:
  std::unique_ptr<render::Device> device_;
  SDL_Window *win_ = nullptr;
  std::unordered_map<std::string, Texture> cache_;
};

} // namespace dnx
