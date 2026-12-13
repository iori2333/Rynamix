// Application window and rendering device.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include <dnx/game/canvas.h>
#include <dnx/render/device.h>
#include <dnx/render/image.h>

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

constexpr render::Color tint(Color c) {
  return {c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f};
}

using render::Texture;

class Renderer {
public:
  static std::vector<std::string> availableDrivers();

  bool init(SDL_Window *win, const std::string &requestedDriver = "auto");
  void shutdown();

  void beginFrame(Color clear);
  void endFrame();

  SDL_Window *window() const { return win_; }
  render::Viewport viewport() const { return device_->canvas().viewport(); }
  const render::Device &device() const { return *device_; }
  render::Device &device() { return *device_; }
  render::Canvas &canvas() { return device_->canvas(); }
  std::string driverName() const;

private:
  std::unique_ptr<render::Device> device_;
  SDL_Window *win_ = nullptr;
};

} // namespace dnx
