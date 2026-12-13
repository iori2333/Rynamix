#include <dnx/print.h>
#include <dnx/render.h>

namespace dnx {
bool Renderer::init(SDL_Window *win, const std::string &requestedDriver) {
  win_ = win;
  if (win) {
    device_ = render::Device::open(SDL_GetWindowID(win), requestedDriver,
                                   {canvas::width, canvas::height});
  }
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

void Renderer::shutdown() {
  device_.reset();
  if (win_) {
    SDL_DestroyWindow(win_);
    win_ = nullptr;
  }
}

void Renderer::beginFrame(Color c) { device_->beginFrame(tint(c)); }
void Renderer::endFrame() { device_->present(); }
} // namespace dnx
