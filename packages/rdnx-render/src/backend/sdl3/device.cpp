#include <algorithm>
#include <limits>
#include <stdexcept>

#include "backend.h"

namespace dnx::render {
using detail::Backend;
Device::Device() : backend_(std::make_unique<Backend>()), canvas_(*backend_) {}
Device::~Device() = default;

Backend::~Backend() {
  // SDL destroys the native textures with the renderer. Invalidate any
  // surviving cache entries before their backend address can be reused.
  for (auto *image : images) {
    image->owner = nullptr;
    image->texture = nullptr;
  }
  if (renderer) {
    SDL_DestroyRenderer(renderer);
  }
  if (surface) {
    SDL_DestroySurface(surface);
  }
}

detail::Image::~Image() {
  if (!owner) {
    return;
  }
  auto &images = owner->images;
  images[slot] = images.back();
  images[slot]->slot = slot;
  images.pop_back();
  SDL_DestroyTexture(texture);
}

std::unique_ptr<Device> Backend::create(SDL_Renderer *renderer, Size logical,
                                        SDL_Surface *surface) {
  auto device = std::unique_ptr<Device>(new Device);
  auto &state = get(*device);
  state.renderer = renderer;
  state.surface = surface;
  if (!renderer ||
      !SDL_SetRenderLogicalPresentation(renderer, logical.width, logical.height,
                                        SDL_LOGICAL_PRESENTATION_LETTERBOX) ||
      !SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND)) {
    return {};
  }
  state.logical = logical;
  state.software = device->driverName() == "software";
  state.output = device->outputSize();
  return device;
}

Texture Backend::adopt(Device &device, SDL_Texture *texture) {
  if (!texture) {
    return {};
  }
  std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> pending(
      texture, SDL_DestroyTexture);
  Texture result;
  result.image_ = std::make_shared<detail::Image>();
  auto &state = get(device);
  result.image_->slot = state.images.size();
  state.images.push_back(result.image_.get());
  result.image_->owner = &state;
  result.image_->texture = pending.release();
  result.w = texture->w;
  result.h = texture->h;
  return result;
}

SDL_Texture *Backend::native(const TextureView &view, const Backend *owner) {
  const auto image = view.image_.lock();
  if (!image || (owner && image->owner != owner)) {
    return nullptr;
  }
  return image->texture;
}

bool TextureView::valid() const {
  return w > 0 && h > 0 && Backend::native(*this);
}

void *Device::nativeRenderer() const { return backend_->renderer; }

void *Device::nativeTexture(const TextureView &view) const {
  return Backend::native(view, backend_.get());
}

std::unique_ptr<Device> Device::offscreen(Size output, Size logical) {
  auto *surface =
      SDL_CreateSurface(output.width, output.height, SDL_PIXELFORMAT_RGBA32);
  if (!surface) {
    return {};
  }
  return Backend::create(SDL_CreateSoftwareRenderer(surface), logical, surface);
}

std::unique_ptr<Device> Device::open(std::uint32_t windowId,
                                     const std::string &requestedDriver,
                                     Size logical) {
  auto *win = SDL_GetWindowFromID(windowId);

  if (!win) {
    return {};
  }

  SDL_Renderer *renderer = nullptr;

  if (requestedDriver != "auto") {
    renderer = SDL_CreateRenderer(win, requestedDriver.c_str());
  } else if (!SDL_GetHint(SDL_HINT_RENDER_DRIVER)) {
    // Share the GPU device with 3D backgrounds when SDL has no driver
    // override. The fallback below keeps the original auto-selection path.
    const auto props = SDL_CreateProperties();
    SDL_SetStringProperty(props, SDL_PROP_RENDERER_CREATE_NAME_STRING, "gpu");
    SDL_SetPointerProperty(props, SDL_PROP_RENDERER_CREATE_WINDOW_POINTER, win);
    SDL_SetBooleanProperty(
        props, SDL_PROP_RENDERER_CREATE_GPU_SHADERS_DXIL_BOOLEAN, true);
    SDL_SetBooleanProperty(
        props, SDL_PROP_RENDERER_CREATE_GPU_SHADERS_SPIRV_BOOLEAN, true);
    renderer = SDL_CreateRendererWithProperties(props);
    SDL_DestroyProperties(props);
  } else {
    renderer = SDL_CreateRenderer(win, nullptr);
  }

  if (!renderer) {
    if (SDL_GetHint(SDL_HINT_RENDER_DRIVER)) {
      SDL_ResetHint(SDL_HINT_RENDER_DRIVER);
    }
    renderer = SDL_CreateRenderer(win, nullptr);
  }

  return Backend::create(renderer, logical);
}

Texture Device::upload(Size size, std::span<const std::uint8_t> rgba) {
  if (size.width <= 0 || size.height <= 0 ||
      size.width > std::numeric_limits<int>::max() / 4 ||
      rgba.size() / 4 / static_cast<std::size_t>(size.width) <
          static_cast<std::size_t>(size.height)) {
    throw std::invalid_argument("Invalid RGBA image size");
  }
  auto *texture =
      SDL_CreateTexture(backend_->renderer, SDL_PIXELFORMAT_RGBA32,
                        SDL_TEXTUREACCESS_STATIC, size.width, size.height);
  auto result = Backend::adopt(*this, texture);
  if (!texture ||
      !SDL_UpdateTexture(texture, nullptr, rgba.data(), size.width * 4)) {
    throw std::runtime_error(SDL_GetError());
  }
  SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
  SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
  return result;
}

std::vector<std::string> Device::drivers() {
  std::vector<std::string> drivers;
  const int count = SDL_GetNumRenderDrivers();
  drivers.reserve(static_cast<std::size_t>(std::max(0, count)));
  for (int i = 0; i < count; ++i) {
    if (const char *driver = SDL_GetRenderDriver(i)) {
      drivers.emplace_back(driver);
    }
  }
  return drivers;
}

std::string Device::driverName() const {
  const char *name = SDL_GetRendererName(backend_->renderer);
  return name ? name : std::string{};
}

Size Device::outputSize() const {
  Size size{};
  SDL_GetRenderOutputSize(backend_->renderer, &size.width, &size.height);
  return size;
}

void Device::beginFrame(Color clear) {
  int width, height;
  if (SDL_GetRenderOutputSize(backend_->renderer, &width, &height) &&
      width > 0 && height > 0 &&
      (width != backend_->output.width || height != backend_->output.height)) {
    // SDL's GPU renderer recreates its backbuffer during present. Do that
    // before recording a frame with the new viewport dimensions.
    if (SDL_GetGPURendererDevice(backend_->renderer)) {
      SDL_RenderPresent(backend_->renderer);
    }
    backend_->output.width = width;
    backend_->output.height = height;
  }

  canvas_.clear(clear);
}

void Device::setFrameMode(FrameMode mode) {
  const int vsync = (mode == FrameMode::VSync && !backend_->vsyncWait) ? 1 : 0;
  if (!SDL_SetRenderVSync(backend_->renderer, vsync)) {
    throw std::runtime_error(SDL_GetError());
  }
  backend_->pacer.reset(mode, SDL_GetTicksNS());
}

void Device::setVSyncWait(std::function<bool()> wait) {
  backend_->vsyncWait = std::move(wait);
  if (backend_->pacer.mode() == FrameMode::VSync) {
    const int vsync = backend_->vsyncWait ? 0 : 1;
    if (!SDL_SetRenderVSync(backend_->renderer, vsync)) {
      throw std::runtime_error(SDL_GetError());
    }
  }
}

void Device::setFrameMetricsEnabled(bool enabled) {
  backend_->pacer.setTrackP99(enabled);
}

FrameMode Device::frameMode() const { return backend_->pacer.mode(); }
double Device::fps() const { return backend_->pacer.fps(); }
double Device::p99Fps() const { return backend_->pacer.p99Fps(); }

void Device::present() {
  SDL_RenderPresent(backend_->renderer);
  auto now = SDL_GetTicksNS();
  if (backend_->pacer.mode() == FrameMode::VSync && backend_->vsyncWait) {
    if (backend_->vsyncWait()) {
      now = SDL_GetTicksNS();
    }
  } else if (const auto wait = backend_->pacer.delay(now)) {
    SDL_DelayPrecise(wait);
    now = SDL_GetTicksNS();
  }
  backend_->pacer.finish(now);
}

namespace {
// SDL clips readback to the logical viewport. Output-space operations also
// need the letterbox pixels, including any fractional last row or column.
class OutputSpace {
public:
  explicit OutputSpace(SDL_Renderer *renderer) : renderer_(renderer) {
    if (!SDL_GetRenderLogicalPresentation(renderer, &width_, &height_,
                                          &mode_) ||
        !SDL_SetRenderLogicalPresentation(renderer, 0, 0,
                                          SDL_LOGICAL_PRESENTATION_DISABLED)) {
      throw std::runtime_error(SDL_GetError());
    }
  }

  ~OutputSpace() {
    SDL_SetRenderLogicalPresentation(renderer_, width_, height_, mode_);
  }

  OutputSpace(const OutputSpace &) = delete;

private:
  SDL_Renderer *renderer_;
  int width_, height_;
  SDL_RendererLogicalPresentation mode_;
};
} // namespace

Color Device::readPixel(int x, int y) const {
  OutputSpace output(backend_->renderer);
  const SDL_Rect pixel{x, y, 1, 1};
  const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> data(
      SDL_RenderReadPixels(backend_->renderer, &pixel), SDL_DestroySurface);
  Color value;
  if (!data || !SDL_ReadSurfacePixelFloat(data.get(), 0, 0, &value.r, &value.g,
                                          &value.b, &value.a)) {
    throw std::runtime_error(SDL_GetError());
  }
  return value;
}

std::vector<std::uint8_t> Device::readPixels(int x, int y, Size size) const {
  const auto [width, height] = size;

  if (x < 0 || y < 0 || width <= 0 || height <= 0 ||
      width > std::numeric_limits<int>::max() / 4) {
    throw std::invalid_argument("Invalid readback region");
  }

  OutputSpace output(backend_->renderer);
  const SDL_Rect region{x, y, width, height};
  const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> data(
      SDL_RenderReadPixels(backend_->renderer, &region), SDL_DestroySurface);

  if (!data) {
    throw std::runtime_error(SDL_GetError());
  }

  if (data->w != width || data->h != height) {
    throw std::out_of_range("Clipped readback region");
  }

  const int pitch = width * 4;
  std::vector<std::uint8_t> rgba(std::size_t(pitch) * height);

  if (!SDL_ConvertPixels(width, height, data->format, data->pixels, data->pitch,
                         SDL_PIXELFORMAT_RGBA32, rgba.data(), pitch)) {
    throw std::runtime_error(SDL_GetError());
  }

  return rgba;
}

Texture Device::createTarget(Size size) {
  auto *texture =
      SDL_CreateTexture(backend_->renderer, SDL_PIXELFORMAT_RGBA8888,
                        SDL_TEXTUREACCESS_TARGET, size.width, size.height);
  if (!texture) {
    throw std::runtime_error(SDL_GetError());
  }
  SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
  return Backend::adopt(*this, texture);
}

Device::Target::Target(Device &device, const Texture &target)
    : Target(device, target, device.backend_->logical) {}

Device::Target::Target(Device &device, const Texture &target, Size logical)
    : device_(device), target_(target), previous_(device.backend_->logical) {
  auto &state = *device_.backend_;
  auto *texture = Backend::native(target.view(), &state);
  if (!texture || logical.width <= 0 || logical.height <= 0) {
    throw std::invalid_argument("Invalid target");
  }
  state.targets.push_back(SDL_GetRenderTarget(state.renderer));
  if (!SDL_SetRenderTarget(state.renderer, texture) ||
      !SDL_SetRenderLogicalPresentation(state.renderer, logical.width,
                                        logical.height,
                                        SDL_LOGICAL_PRESENTATION_LETTERBOX)) {
    SDL_SetRenderTarget(state.renderer, state.targets.back());
    state.targets.pop_back();
    throw std::runtime_error(SDL_GetError());
  }
  state.logical = logical;
}

Device::Target::~Target() {
  device_.backend_->logical = previous_;
  auto &state = *device_.backend_;
  SDL_SetRenderTarget(state.renderer, state.targets.back());
  state.targets.pop_back();
}

void Device::composite(const TextureView &target, float opacity) {
  auto *image = Backend::native(target, backend_.get());
  if (!image) {
    return;
  }
  OutputSpace output(backend_->renderer);
  // Render-target RGB is premultiplied. Scale both RGB and alpha once.
  canvas_.image(target, {0, 0, float(target.w), float(target.h)},
                {0, 0, float(target.w), float(target.h)},
                {opacity, opacity, opacity, opacity});
}
} // namespace dnx::render
