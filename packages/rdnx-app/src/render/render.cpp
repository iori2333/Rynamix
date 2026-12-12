#include "dnx/render.h"
#include "dnx/print.h"
#include "dnx/render/sdl3.h"
#include <stdexcept>

namespace dnx {
namespace {
render::Color tint(Color c) {
  return {c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f};
}
} // namespace
bool Renderer::init(SDL_Window *win, const std::string &requestedDriver) {
  win_ = win;
  if (win)
    device_ = render::sdl3::open(*win, requestedDriver,
                                 {canvas::width, canvas::height});
  if (!device_) {
    dnx::println(stderr, "SDL_CreateRenderer: {}", SDL_GetError());
    return false;
  }
  return true;
}
std::vector<std::string> Renderer::availableDrivers() {
  return render::Device::drivers();
}
std::string Renderer::driverName() const {
  return device_ ? device_->driverName() : std::string{};
}
SDL_Renderer *Renderer::handle() const {
  return device_ ? render::sdl3::renderer(*device_) : nullptr;
}
void Renderer::shutdown() {
  cache_.clear();
  device_.reset();
  if (win_) {
    SDL_DestroyWindow(win_);
    win_ = nullptr;
  }
}
void Renderer::beginFrame(Color c) { device_->beginFrame(tint(c)); }
void Renderer::endFrame() { device_->present(); }
void Renderer::drawTexture(const Texture &t, float x, float y, float w, float h,
                           Color color) {
  canvas().image(t.view(), {0, 0, float(t.w), float(t.h)}, {x, y, w, h},
                 tint(color));
}
void Renderer::fillRect(float x, float y, float w, float h, Color c) {
  canvas().fillRect({x, y, w, h}, tint(c));
}
Texture Renderer::loadImage(const ResourceId &file) {
  const std::string key = file.uri();
  if (auto it = cache_.find(key); it != cache_.end())
    return it->second;
  return cache_.emplace(key, createImage(file)).first->second;
}

Texture Renderer::createImage(const ResourceId &file) {
  try {
    return device_->upload(render::Image::decode(resources().read(file)));
  } catch (const std::exception &error) {
    throw std::runtime_error(file.uri() + ": " + error.what());
  }
}
} // namespace dnx
