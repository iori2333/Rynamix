#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include <dnx/render/image.h>
#include <dnx/render/texture.h>

namespace dnx::render {
class Device;
}
namespace dnx::ui {
class ImageCache {
public:
  // The loader runs on worker threads. All cache calls run on the UI thread.
  using Loader = std::function<render::Image(const std::string &)>;
  ImageCache();
  ~ImageCache();
  void setLoader(Loader);
  void clear();
  // Retry on the next draw while pending. Failed images return an empty
  // texture.
  std::optional<render::Texture> request(std::string_view id, int maxSide = 0);
  // A thumbnail can reuse a full-size background already requested by the
  // scene.
  render::TextureView preview(std::string_view id, int maxSide);
  bool upload(render::Device &);

private:
  struct State;
  std::unique_ptr<State> state_;
};
} // namespace dnx::ui
