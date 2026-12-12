#include "dnx/render.h"
#include "dnx/print.h"
#include "dnx/render/sdl3.h"
#include <SDL3_image/SDL_image.h>
#include <array>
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
void Renderer::drawSprite(const Texture &texture, Point origin, Point size,
                          Point pivot, float rotation, render::Color color,
                          render::BlendMode blend) {
  canvas().sprite(texture.view(),
                  {{origin.x, origin.y},
                   {size.x, size.y},
                   {pivot.x, pivot.y},
                   rotation,
                   color},
                  blend);
}

void Renderer::drawStripPart(const Texture &texture, NoteSide side,
                             Point origin, Point topLeft, Point bottomRight,
                             render::Color color, render::Rect uv,
                             render::AddressMode address) {
  const auto screen = [&](float x, float y) {
    if (side == NoteSide::Center)
      return render::Point{origin.x + x, origin.y + y};
    // Side strips run from bottom to top. Mirror only the horizontal axis.
    return render::Point{origin.x + (side == NoteSide::Left ? -y : y),
                         origin.y - x};
  };
  const auto [x0, y0] = topLeft;
  const auto [x1, y1] = bottomRight;
  const std::array<render::Vertex, 4> vertices{{
      {screen(x0, y0), color, {uv.x, uv.y}},
      {screen(x1, y0), color, {uv.x + uv.w, uv.y}},
      {screen(x1, y1), color, {uv.x + uv.w, uv.y + uv.h}},
      {screen(x0, y1), color, {uv.x, uv.y + uv.h}},
  }};

  canvas().quad(texture.view(), vertices, render::BlendMode::Alpha, address);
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

ImageSurface decodeImage(const ResourceId &file) {
  auto stream = resources().open(file);
  ImageSurface surface(IMG_Load_IO(stream.get(), false));
  if (!surface) {
    throw std::runtime_error(file.uri() + ": " + SDL_GetError());
  }
  return surface;
}

Texture Renderer::createImage(const ResourceId &file) {
  const auto surface = decodeImage(file);
  return createTexture(*surface);
}

Texture Renderer::createTexture(SDL_Surface &surface) {
  return render::sdl3::upload(*device_, surface);
}
} // namespace dnx
